/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/fft.h>
#include <wsjtx/fst4sync.h>

/* Sync search ported from WSJT-X lib/fst4_decode.f90,
 * lib/fst4/fst4_baseline.f90, lib/blanker.f90,
 * lib/pctile.f90, lib/polyfit.f90, lib/determ.f90, and
 * lib/shell.f90. */

struct wsjtx_fst4sync {
    int ntrperiod;
    int nsps;
    int nmax;
    int ndown;
    int nfft1;
    int nfft2;
    int nss;
    int nspsec;
    float fs;
    float fs2;
    float dt2;
    float baud;
    float sigbw;
    float fa;
    float fb;
    int nfa;
    int nfb;
    int nfqso;
    int single_decode;
    float emedelay;
    float minsync;
    float *x;
    wsjtx_fft_t *plan;
    wsjtx_complex_f *big;
    float *s;
    float *s2;
    float *sbase;
    int nnw;
    wsjtx_fft_cc_t *plan_c2;
    wsjtx_complex_f *c1work;
    wsjtx_complex_f *c2;
    wsjtx_complex_f *csync1;
    wsjtx_complex_f *csync2;
    wsjtx_complex_f *csynct1;
    wsjtx_complex_f *csynct2;
    float f0save;
    int nss0;
    int ntr0;
    wsjtx_fst4sync_cand_t cands[WSJTX_FST4SYNC_MAXCAND];
    int ncand;
};

wsjtx_fst4sync_t *wsjtx_fst4sync_alloc(void)
{
    wsjtx_fst4sync_t *s;

    s = (wsjtx_fst4sync_t *)calloc(1, sizeof(*s));
    if (s == NULL)
        return NULL;
    s->ntrperiod = -1;
    s->nss0 = -1;
    s->ntr0 = -1;
    return s;
}

void wsjtx_fst4sync_free(wsjtx_fst4sync_t *s)
{
    if (s == NULL)
        return;
    wsjtx_fft_free(s->plan);
    wsjtx_fft_cc_free(s->plan_c2);
    free(s->x);
    free(s->big);
    free(s->s);
    free(s->s2);
    free(s->sbase);
    free(s->c1work);
    free(s->c2);
    free(s->csync1);
    free(s->csync2);
    free(s->csynct1);
    free(s->csynct2);
    free(s);
}

static int fst4_period(int ntrperiod, int *nsps, int *nmax,
    int *ndown, int *nfft1)
{
    switch (ntrperiod) {
    case 15:
        *nsps = 720;
        *nmax = 15 * 12000;
        *ndown = 18;
        *nfft1 = (*nmax / *ndown) * *ndown;
        break;
    case 30:
        *nsps = 1680;
        *nmax = 30 * 12000;
        *ndown = 42;
        *nfft1 = 359856;
        break;
    case 60:
        *nsps = 3888;
        *nmax = 60 * 12000;
        *ndown = 108;
        *nfft1 = 7500 * 96;
        break;
    case 120:
        *nsps = 8200;
        *nmax = 120 * 12000;
        *ndown = 205;
        *nfft1 = 7200 * 200;
        break;
    case 300:
        *nsps = 21504;
        *nmax = 300 * 12000;
        *ndown = 512;
        *nfft1 = 7020 * 512;
        break;
    case 900:
        *nsps = 66560;
        *nmax = 900 * 12000;
        *ndown = 1664;
        *nfft1 = 6480 * 1664;
        break;
    case 1800:
        *nsps = 134400;
        *nmax = 1800 * 12000;
        *ndown = 3360;
        *nfft1 = 6426 * 3360;
        break;
    default:
        return -1;
    }
    return 0;
}

int wsjtx_fst4sync_setup(wsjtx_fst4sync_t *s, int ntrperiod,
    int nfa, int nfb, int nfqso, int single_decode,
    float emedelay)
{
    int nsps, nmax, ndown, nfft1;
    int nfft2, nss, nnw;

    if (fst4_period(ntrperiod, &nsps, &nmax, &ndown, &nfft1) != 0)
        return -1;
    nfft2 = nfft1 / ndown;
    nfft1 = nfft2 * ndown;
    nss = nsps / ndown;
    nnw = (int)roundf(48000.0f * (float)nsps * 2.0f / 12000.0f);
    wsjtx_fft_free(s->plan);
    wsjtx_fft_cc_free(s->plan_c2);
    free(s->x);
    free(s->big);
    free(s->s);
    free(s->s2);
    free(s->sbase);
    free(s->c1work);
    free(s->c2);
    free(s->csync1);
    free(s->csync2);
    free(s->csynct1);
    free(s->csynct2);
    s->plan = NULL;
    s->plan_c2 = NULL;
    s->x = NULL;
    s->big = NULL;
    s->s = NULL;
    s->s2 = NULL;
    s->sbase = NULL;
    s->c1work = NULL;
    s->c2 = NULL;
    s->csync1 = NULL;
    s->csync2 = NULL;
    s->csynct1 = NULL;
    s->csynct2 = NULL;
    s->x = (float *)malloc((size_t)nfft1 * sizeof(float));
    s->big = (wsjtx_complex_f *)malloc(
        ((size_t)nfft1 / 2 + 1) * sizeof(wsjtx_complex_f));
    s->s = (float *)malloc((size_t)nnw * sizeof(float));
    s->s2 = (float *)malloc((size_t)nnw * sizeof(float));
    s->sbase = (float *)malloc((size_t)nnw * sizeof(float));
    s->c1work =
        (wsjtx_complex_f *)malloc((size_t)nfft2 * sizeof(wsjtx_complex_f));
    s->c2 =
        (wsjtx_complex_f *)malloc((size_t)nfft2 * sizeof(wsjtx_complex_f));
    s->csync1 = (wsjtx_complex_f *)malloc(
        (size_t)(8 * nss) * sizeof(wsjtx_complex_f));
    s->csync2 = (wsjtx_complex_f *)malloc(
        (size_t)(8 * nss) * sizeof(wsjtx_complex_f));
    s->csynct1 = (wsjtx_complex_f *)malloc(
        (size_t)(8 * nss) * sizeof(wsjtx_complex_f));
    s->csynct2 = (wsjtx_complex_f *)malloc(
        (size_t)(8 * nss) * sizeof(wsjtx_complex_f));
    s->plan = wsjtx_fft_alloc(nfft1);
    s->plan_c2 = wsjtx_fft_cc_alloc(nfft2);
    if (s->x == NULL || s->big == NULL || s->s == NULL ||
        s->s2 == NULL || s->sbase == NULL || s->c1work == NULL ||
        s->c2 == NULL || s->csync1 == NULL || s->csync2 == NULL ||
        s->csynct1 == NULL || s->csynct2 == NULL ||
        s->plan == NULL || s->plan_c2 == NULL) {
        wsjtx_fft_free(s->plan);
        wsjtx_fft_cc_free(s->plan_c2);
        free(s->x);
        free(s->big);
        free(s->s);
        free(s->s2);
        free(s->sbase);
        free(s->c1work);
        free(s->c2);
        free(s->csync1);
        free(s->csync2);
        free(s->csynct1);
        free(s->csynct2);
        s->plan = NULL;
        s->plan_c2 = NULL;
        s->x = NULL;
        s->big = NULL;
        s->s = NULL;
        s->s2 = NULL;
        s->sbase = NULL;
        s->c1work = NULL;
        s->c2 = NULL;
        s->csync1 = NULL;
        s->csync2 = NULL;
        s->csynct1 = NULL;
        s->csynct2 = NULL;
        s->ntrperiod = -1;
        return -1;
    }
    s->ntrperiod = ntrperiod;
    s->nsps = nsps;
    s->nmax = nmax;
    s->ndown = ndown;
    s->nfft1 = nfft1;
    s->nfft2 = nfft2;
    s->nss = nss;
    s->nnw = nnw;
    s->fs = 12000.0f;
    s->fs2 = s->fs / (float)ndown;
    s->nspsec = (int)roundf(s->fs2);
    s->dt2 = 1.0f / s->fs2;
    s->baud = s->fs / (float)nsps;
    s->sigbw = 4.0f * s->baud;
    s->fa = (float)((nfa + 1.5f * s->baud < 100.0f) ? 100 :
        (int)roundf((float)nfa + 1.5f * s->baud));
    s->fb = (float)((nfb + 1.5f * s->baud > 4800.0f) ? 4800 :
        (int)roundf((float)nfb + 1.5f * s->baud));
    s->nfa = (nfa - 100 < 100) ? 100 : nfa - 100;
    s->nfb = (nfb + 100 > 4800) ? 4800 : nfb + 100;
    s->nfqso = nfqso;
    s->single_decode = single_decode;
    s->emedelay = emedelay;
    s->minsync = (ntrperiod == 15) ? 1.15f : 1.20f;
    s->f0save = -1.0e30f;
    s->nss0 = -1;
    s->ntr0 = -1;
    s->ncand = 0;
    return 0;
}

static void fst4_shell(int n, float *a)
{
    int inc = 1;
    int i, j;
    float v;

    while (inc <= n)
        inc = 3 * inc + 1;
    for (;;) {
        inc /= 3;
        for (i = inc; i < n; i++) {
            v = a[i];
            j = i;
            while (j >= inc && a[j - inc] > v) {
                a[j] = a[j - inc];
                j -= inc;
                if (j < inc)
                    break;
            }
            a[j] = v;
        }
        if (inc <= 1)
            break;
    }
}

static float fst4_pctile(const float *x, int npts, int npct)
{
    float *tmp;
    float xpct;
    int j;

    if (npts < 0 || npct < 0 || npct > 100)
        return 1.0f;
    tmp = (float *)malloc(
        (size_t)(npts > 0 ? npts : 1) * sizeof(float));
    if (tmp == NULL)
        return 1.0f;
    memcpy(tmp, x, (size_t)npts * sizeof(float));
    fst4_shell(npts, tmp);
    j = (int)roundf((float)npts * 0.01f * (float)npct);
    if (j < 1)
        j = 1;
    if (j > npts)
        j = npts;
    xpct = tmp[j - 1];
    free(tmp);
    return xpct;
}

static double fst4_determ(double array[10][10], int norder)
{
    double determ = 1.0;
    int k, i, j;

    for (k = 0; k < norder; k++) {
        if (array[k][k] == 0.0) {
            int piv = -1;

            for (j = k; j < norder; j++) {
                if (array[k][j] != 0.0) {
                    piv = j;
                    break;
                }
            }
            if (piv < 0)
                return 0.0;
            for (i = k; i < norder; i++) {
                double s8 = array[i][piv];

                array[i][piv] = array[i][k];
                array[i][k] = s8;
            }
            determ = -determ;
        }
        determ *= array[k][k];
        if (k < norder - 1) {
            for (i = k + 1; i < norder; i++) {
                for (j = k + 1; j < norder; j++) {
                    array[i][j] -= array[i][k] *
                        array[k][j] / array[k][k];
                }
            }
        }
    }
    return determ;
}

static void fst4_polyfit(const double *x, const double *y,
    int npts, int nterms, double *a)
{
    double sumx[10];
    double sumy[10];
    double array[10][10];
    double delta;
    int nmax = 2 * nterms - 1;
    int i, j, k, l, n;

    for (n = 0; n < 10; n++) {
        sumx[n] = 0.0;
        sumy[n] = 0.0;
    }
    for (i = 0; i < npts; i++) {
        double xi = x[i];
        double yi = y[i];
        double xterm = 1.0;
        double yterm = yi;

        for (n = 0; n < nmax; n++) {
            sumx[n] += xterm;
            xterm *= xi;
        }
        for (n = 0; n < nterms; n++) {
            sumy[n] += yterm;
            yterm *= xi;
        }
    }
    for (j = 0; j < nterms; j++) {
        for (k = 0; k < nterms; k++)
            array[j][k] = sumx[j + k];
    }
    delta = fst4_determ(array, nterms);
    if (delta == 0.0) {
        for (l = 0; l < nterms; l++)
            a[l] = 0.0;
        return;
    }
    for (l = 0; l < nterms; l++) {
        for (j = 0; j < nterms; j++) {
            for (k = 0; k < nterms; k++)
                array[j][k] = sumx[j + k];
            array[j][l] = sumy[j];
        }
        a[l] = fst4_determ(array, nterms) / delta;
    }
}

/* Baseline fit over the 0-based inclusive range [ia0, ib0];
 * sbase spans the whole spectrum. */
static void fst4_baseline(const float *s, int np, int ia0,
    int ib0, float *sbase)
{
    double x[1000];
    double y[1000];
    double a[5];
    float *sw;
    float base;
    int nlen, i0, k = 0, n, i, ja, jb;

    sw = (float *)malloc((size_t)np * sizeof(float));
    if (sw == NULL)
        return;
    for (i = ia0; i <= ib0; i++)
        sw[i] = 10.0f * log10f(s[i]);
    nlen = (ib0 - ia0 + 1) / 8;
    i0 = (ib0 - ia0 + 1) / 2;
    for (n = 0; n < 8; n++) {
        ja = ia0 + 1 + n * nlen;
        jb = ja + nlen - 1;
        base = fst4_pctile(sw + ja - 1, nlen, 30);
        for (i = ja; i <= jb; i++) {
            if (sw[i - 1] <= base) {
                if (k < 1000)
                    k++;
                x[k - 1] = (double)(i - i0);
                y[k - 1] = (double)sw[i - 1];
            }
        }
    }
    for (n = 0; n < 5; n++)
        a[n] = 0.0;
    fst4_polyfit(x, y, k, 3, a);
    for (i = 0; i < np; i++)
        sbase[i] = 0.0f;
    for (i = ia0; i <= ib0; i++) {
        double t = (double)(i + 1 - i0);

        /* The 0.2 offset is a single-precision literal
         * promoted into the double sum, then rounded once. */
        sbase[i] = (float)(a[0] + t * (a[1] + t * a[2]) +
            (double)0.2f);
    }
    for (i = 0; i < np; i++)
        sbase[i] = powf(10.0f, sbase[i] / 10.0f);
    free(sw);
}

/* Blanking mirror: the input stays untouched, and -32768
 * counts as 32767, which is what the in-place rewrite
 * amounts to. */
static void fst4_blanker(const int16_t *iwave, int nz, int npct,
    float *x)
{
    int hist[32769];
    float fblank;
    int target, n, nthresh, ndrop, i, i0, mag;

    fblank = 0.01f * (float)npct;
    for (i = 0; i < 32769; i++)
        hist[i] = 0;
    for (i = 0; i < nz; i++) {
        mag = iwave[i];
        if (mag == -32768)
            mag = 32767;
        else if (mag < 0)
            mag = -mag;
        hist[mag]++;
    }
    target = (int)roundf((float)nz * fblank);
    n = 0;
    nthresh = 0;
    for (i = 32768; i >= 0; i--) {
        n += hist[i];
        if (n >= target) {
            nthresh = i;
            break;
        }
    }
    ndrop = 0;
    for (i = 0; i < nz; i++) {
        i0 = iwave[i];
        if (i0 == -32768)
            i0 = -32767;
        if (ndrop > 0) {
            i0 = 0;
            ndrop--;
        }
        mag = (i0 < 0) ? -i0 : i0;
        if (mag > nthresh) {
            i0 = 0;
            ndrop = 1;
        }
        x[i] = (float)i0;
    }
}

static void fst4_candidates(wsjtx_fst4sync_t *s)
{
    static const float xdb[7] =
        { 0.25f, 0.50f, 0.75f, 1.0f, 0.75f, 0.50f, 0.25f };
    float df1, df2;
    int nd, ndh, ia, ib, ina, inb;
    int i, j, j0, ncand;

    df1 = s->fs / (float)s->nfft1;
    df2 = s->baud / 2.0f;
    nd = (int)(df2 / df1);
    ndh = nd / 2;
    ia = (int)roundf((s->fa < 100.0f ? 100.0f : s->fa) / df2);
    ib = (int)roundf((s->fb > 4800.0f ? 4800.0f : s->fb) / df2);
    ina = (int)roundf(((float)s->nfa < 100.0f ? 100.0f :
        (float)s->nfa) / df2);
    inb = (int)roundf(((float)s->nfb > 4800.0f ? 4800.0f :
        (float)s->nfb) / df2);
    if (ia < ina)
        ia = ina;
    if (ib > inb)
        ib = inb;
    for (i = 0; i < s->nnw; i++)
        s->s[i] = 0.0f;
    for (i = ina; i <= inb; i++) {
        float acc = 0.0f;

        j0 = (int)roundf((float)i * df2 / df1);
        for (j = j0 - ndh; j <= j0 + ndh; j++)
            acc += wsjtx_cabs2(s->big[j]);
        s->s[i - 1] = acc;
    }
    if (ina < 4)
        ina = 4;
    if (inb > s->nnw - 3)
        inb = s->nnw - 3;
    for (i = 0; i < s->nnw; i++)
        s->s2[i] = 0.0f;
    for (i = ina; i <= inb; i++)
        s->s2[i - 1] = s->s[i - 4] + s->s[i - 2] +
            s->s[i] + s->s[i + 2];
    fst4_baseline(s->s2, s->nnw, ina + 2, inb - 4, s->sbase);
    for (i = ina; i <= inb; i++) {
        if (s->sbase[i - 1] <= 0.0f) {
            s->ncand = 0;
            return;
        }
    }
    for (i = ina; i <= inb; i++)
        s->s2[i - 1] /= s->sbase[i - 1];
    ncand = 0;
    if (ia < 3)
        ia = 3;
    if (ib > s->nnw - 2)
        ib = s->nnw - 2;
    for (;;) {
        float pval;
        int iploc, di, k, best;

        if (ncand >= WSJTX_FST4SYNC_MAXCAND)
            break;
        best = ia;
        for (i = ia + 1; i <= ib; i++) {
            if (s->s2[i - 1] > s->s2[best - 1])
                best = i;
        }
        iploc = best;
        pval = s->s2[iploc - 1];
        if (pval < s->minsync)
            break;
        for (di = -3; di <= 3; di++) {
            k = iploc + 2 * di;
            if (k >= ia && k <= ib) {
                float v = s->s2[k - 1] - 0.9f * pval * xdb[di + 3];

                s->s2[k - 1] = (v > 0.0f) ? v : 0.0f;
            }
        }
        s->cands[ncand].freq = df2 * (float)iploc;
        s->cands[ncand].detmet = pval;
        s->cands[ncand].fc_sync = 0.0f;
        s->cands[ncand].isbest = 0;
        s->cands[ncand].sbest = 0.0f;
        s->cands[ncand].sbase = s->sbase[iploc - 1];
        ncand++;
    }
    s->ncand = ncand;
}

static void fst4_downsample_run(wsjtx_fst4sync_t *s, float f0,
    wsjtx_complex_f *c2)
{
    float df;
    int i0, ih, nbw, nfft2, i;
    wsjtx_complex_f *c1 = s->c1work;

    df = 12000.0f / (float)s->nfft1;
    i0 = (int)roundf(f0 / df);
    ih = (int)roundf((f0 + 1.3f * s->sigbw / 2.0f) / df);
    nbw = ih - i0 + 1;
    nfft2 = s->nfft2;
    for (i = 0; i < nfft2; i++) {
        c1[i].re = 0.0f;
        c1[i].im = 0.0f;
    }
    c1[0] = s->big[i0];
    for (i = 1; i <= nbw; i++) {
        if (i0 + i <= s->nfft1 / 2)
            c1[i] = s->big[i0 + i];
        if (i0 - i >= 0)
            c1[nfft2 - i] = s->big[i0 - i];
    }
    for (i = 0; i < nfft2; i++) {
        c1[i].re /= (float)nfft2;
        c1[i].im /= (float)nfft2;
    }
    wsjtx_fft_cc_backward(s->plan_c2, c1, c2);
}

void wsjtx_fst4sync_downsample(wsjtx_fst4sync_t *s, float fc,
    wsjtx_complex_f *c2)
{
    fst4_downsample_run(s, fc, c2);
}

static float fst4_sync_power(wsjtx_fst4sync_t *s,
    const wsjtx_complex_f *cd0, int i0, float f0, int ncoh,
    int np, int nss, int ntr, float fs)
{
    static const int sync1[8] = { 0, 1, 3, 2, 1, 0, 2, 3 };
    static const int sync2[8] = { 2, 3, 1, 0, 3, 2, 0, 1 };
    int nz = 8 * nss;
    int i1 = i0;
    int i2 = i0 + 38 * nss;
    int i3 = i0 + 76 * nss;
    int i4 = i0 + 114 * nss;
    int i5 = i0 + 152 * nss;
    float s1 = 0.0f, s2 = 0.0f, s3 = 0.0f, s4 = 0.0f, s5 = 0.0f;
    int i, j, is;

    if (nss != s->nss0 || ntr != s->ntr0) {
        float twopi = 8.0f * atanf(1.0f);
        float phi1 = 0.0f;
        float phi2 = 0.0f;
        int k = 0;

        for (i = 0; i < 8; i++) {
            float dphi1 = twopi * (float)((sync1[i] - 1.5f)) /
                (float)nss;
            float dphi2 = twopi * (float)((sync2[i] - 1.5f)) /
                (float)nss;

            for (j = 0; j < nss; j++) {
                s->csync1[k].re = cosf(phi1);
                s->csync1[k].im = sinf(phi1);
                s->csync2[k].re = cosf(phi2);
                s->csync2[k].im = sinf(phi2);
                phi1 = fmodf(phi1 + dphi1, twopi);
                phi2 = fmodf(phi2 + dphi2, twopi);
                k++;
            }
        }
        s->nss0 = nss;
        s->ntr0 = ntr;
        s->f0save = -1.0e30f;
    }
    if (f0 != s->f0save) {
        float twopi = 8.0f * atanf(1.0f);
        float dt = 1.0f / fs;
        float dphi = twopi * f0 * dt;
        float phi = 0.0f;

        for (i = 0; i < nz; i++) {
            wsjtx_complex_f twk;

            twk.re = cosf(phi);
            twk.im = sinf(phi);
            phi = fmodf(phi + dphi, twopi);
            s->csynct1[i] = wsjtx_cmul(twk, s->csync1[i]);
            s->csynct2[i] = wsjtx_cmul(twk, s->csync2[i]);
        }
        s->f0save = f0;
        s->nss0 = nss;
    }
    if (ncoh > 0) {
        int nsec = 8 / ncoh;
        int len = ncoh * nss;

        for (i = 0; i < nsec; i++) {
            float z1re = 0.0f, z1im = 0.0f;
            float z2re = 0.0f, z2im = 0.0f;
            float z3re = 0.0f, z3im = 0.0f;
            float z4re = 0.0f, z4im = 0.0f;
            float z5re = 0.0f, z5im = 0.0f;

            is = i * len;
            if (i1 + is >= 1) {
                for (j = 0; j < len; j++) {
                    const wsjtx_complex_f *a = &cd0[i1 + is + j];
                    const wsjtx_complex_f *b =
                        &s->csynct1[is + j];

                    z1re += a->re * b->re + a->im * b->im;
                    z1im += a->im * b->re - a->re * b->im;
                }
            }
            for (j = 0; j < len; j++) {
                const wsjtx_complex_f *a = &cd0[i2 + is + j];
                const wsjtx_complex_f *b = &s->csynct2[is + j];

                z2re += a->re * b->re + a->im * b->im;
                z2im += a->im * b->re - a->re * b->im;
            }
            for (j = 0; j < len; j++) {
                const wsjtx_complex_f *a = &cd0[i3 + is + j];
                const wsjtx_complex_f *b = &s->csynct1[is + j];

                z3re += a->re * b->re + a->im * b->im;
                z3im += a->im * b->re - a->re * b->im;
            }
            for (j = 0; j < len; j++) {
                const wsjtx_complex_f *a = &cd0[i4 + is + j];
                const wsjtx_complex_f *b = &s->csynct2[is + j];

                z4re += a->re * b->re + a->im * b->im;
                z4im += a->im * b->re - a->re * b->im;
            }
            if (i5 + is + len - 1 <= np) {
                for (j = 0; j < len; j++) {
                    const wsjtx_complex_f *a = &cd0[i5 + is + j];
                    const wsjtx_complex_f *b = &s->csynct1[is + j];

                    z5re += a->re * b->re + a->im * b->im;
                    z5im += a->im * b->re - a->re * b->im;
                }
            }
            s1 += sqrtf(z1re * z1re + z1im * z1im) / (float)nz;
            s2 += sqrtf(z2re * z2re + z2im * z2im) / (float)nz;
            s3 += sqrtf(z3re * z3re + z3im * z3im) / (float)nz;
            s4 += sqrtf(z4re * z4re + z4im * z4im) / (float)nz;
            s5 += sqrtf(z5re * z5re + z5im * z5im) / (float)nz;
        }
    } else {
        int nsub = -ncoh;
        int nps = nss / nsub;

        for (i = 0; i < 8; i++) {
            int isub;

            for (isub = 0; isub < nsub; isub++) {
                float z1re = 0.0f, z1im = 0.0f;
                float z2re = 0.0f, z2im = 0.0f;
                float z3re = 0.0f, z3im = 0.0f;
                float z4re = 0.0f, z4im = 0.0f;
                float z5re = 0.0f, z5im = 0.0f;

                is = i * nss + isub * nps;
                if (i1 + is >= 1) {
                    for (j = 0; j < nps; j++) {
                        const wsjtx_complex_f *a =
                            &cd0[i1 + is + j];
                        const wsjtx_complex_f *b =
                            &s->csynct1[is + j];

                        z1re += a->re * b->re + a->im * b->im;
                        z1im += a->im * b->re - a->re * b->im;
                    }
                }
                for (j = 0; j < nps; j++) {
                    const wsjtx_complex_f *a = &cd0[i2 + is + j];
                    const wsjtx_complex_f *b = &s->csynct2[is + j];

                    z2re += a->re * b->re + a->im * b->im;
                    z2im += a->im * b->re - a->re * b->im;
                }
                for (j = 0; j < nps; j++) {
                    const wsjtx_complex_f *a = &cd0[i3 + is + j];
                    const wsjtx_complex_f *b = &s->csynct1[is + j];

                    z3re += a->re * b->re + a->im * b->im;
                    z3im += a->im * b->re - a->re * b->im;
                }
                for (j = 0; j < nps; j++) {
                    const wsjtx_complex_f *a = &cd0[i4 + is + j];
                    const wsjtx_complex_f *b = &s->csynct2[is + j];

                    z4re += a->re * b->re + a->im * b->im;
                    z4im += a->im * b->re - a->re * b->im;
                }
                if (i5 + is + ncoh * nss - 1 <= np) {
                    for (j = 0; j < nps; j++) {
                        const wsjtx_complex_f *a =
                            &cd0[i5 + is + j];
                        const wsjtx_complex_f *b =
                            &s->csynct1[is + j];

                        z5re += a->re * b->re + a->im * b->im;
                        z5im += a->im * b->re - a->re * b->im;
                    }
                }
                s1 += sqrtf(z1re * z1re + z1im * z1im) /
                    (float)(8 * nss);
                s2 += sqrtf(z2re * z2re + z2im * z2im) /
                    (float)(8 * nss);
                s3 += sqrtf(z3re * z3re + z3im * z3im) /
                    (float)(8 * nss);
                s4 += sqrtf(z4re * z4re + z4im * z4im) /
                    (float)(8 * nss);
                s5 += sqrtf(z5re * z5re + z5im * z5im) /
                    (float)(8 * nss);
            }
        }
    }
    return s1 + s2 + s3 + s4 + s5;
}

static void fst4_sync_search(wsjtx_fst4sync_t *s, float *sbest,
    float *fcbest, int *isbest)
{
    float is0, ishw;
    float fc1 = 0.0f;
    float start, end;
    int m, jf, ist;
    float fc, sync;

    if (s->emedelay < 0.1f) {
        is0 = 1.5f * (float)s->nspsec;
        ishw = 1.5f * (float)s->nspsec;
    } else {
        is0 = (float)((int)roundf((s->emedelay + 1.0f) *
            (float)s->nspsec));
        ishw = 1.5f * (float)s->nspsec;
    }
    *sbest = -1.0e30f;
    start = is0 - ishw;
    if (start < 1.0f)
        start = 1.0f;
    end = is0 + ishw;
    for (jf = -12; jf <= 12; jf++) {
        fc = fc1 + 0.1f * s->baud * (float)jf;
        for (m = 0;; m++) {
            if (start + (float)(m * 4) > end)
                break;
            ist = (int)(start + (float)(m * 4));
            sync = fst4_sync_power(s, s->c2, ist, fc, 8,
                s->nfft2, s->nss, s->ntrperiod, s->fs2);
            if (sync > *sbest) {
                *fcbest = fc;
                *isbest = ist;
                *sbest = sync;
            }
        }
    }
    fc1 = *fcbest;
    is0 = (float)*isbest;
    ishw = 4.0f;
    *sbest = 0.0f;
    start = is0 - ishw;
    if (start < 1.0f)
        start = 1.0f;
    end = is0 + ishw;
    for (jf = -7; jf <= 7; jf++) {
        fc = fc1 + 0.02f * s->baud * (float)jf;
        for (m = 0;; m++) {
            if (start + (float)m > end)
                break;
            ist = (int)(start + (float)m);
            sync = fst4_sync_power(s, s->c2, ist, fc, 8,
                s->nfft2, s->nss, s->ntrperiod, s->fs2);
            if (sync > *sbest) {
                *fcbest = fc;
                *isbest = ist;
                *sbest = sync;
            }
        }
    }
}

static void fst4_search_run(wsjtx_fst4sync_t *s,
    const int16_t *iwave, int npct, int gate, int ntol)
{
    float qso;
    int i, j, ic;

    fst4_blanker(iwave, s->nfft1, npct, s->x);
    wsjtx_fft_forward(s->plan, s->x, s->big);
    fst4_candidates(s);
    for (i = 0; i < s->ncand; i++) {
        float sbest, fcbest;
        int isbest = 0;

        if (gate && npct != 0 &&
            fabsf(s->cands[i].freq -
                ((float)s->nfqso + 1.5f * s->baud)) >
            (float)ntol)
            continue;
        fcbest = 0.0f;
        fst4_downsample_run(s, s->cands[i].freq, s->c2);
        fst4_sync_search(s, &sbest, &fcbest, &isbest);
        s->cands[i].fc_sync = s->cands[i].freq + fcbest;
        s->cands[i].isbest = isbest;
        s->cands[i].sbest = sbest;
    }
    for (i = 0; i < s->ncand; i++) {
        for (j = i + 1; j < s->ncand; j++) {
            if (s->cands[j].fc_sync > 0.0f &&
                fabsf(s->cands[j].fc_sync - s->cands[i].fc_sync) <
                0.10f * s->baud &&
                abs(s->cands[j].isbest - s->cands[i].isbest) <= 2)
                s->cands[j].fc_sync = -1.0f;
        }
    }
    ic = 0;
    for (i = 0; i < s->ncand; i++) {
        if (s->cands[i].fc_sync > 0.0f) {
            s->cands[ic] = s->cands[i];
            ic++;
        }
    }
    s->ncand = ic;
    if (s->single_decode == 0) {
        wsjtx_fst4sync_cand_t tmp[WSJTX_FST4SYNC_MAXCAND];
        int k = 0;

        qso = (float)s->nfqso + 1.5f * s->baud;
        for (i = 0; i < s->ncand; i++) {
            if (fabsf(s->cands[i].fc_sync - qso) <= 20.0f)
                tmp[k++] = s->cands[i];
        }
        for (i = 0; i < s->ncand; i++) {
            if (fabsf(s->cands[i].fc_sync - qso) > 20.0f)
                tmp[k++] = s->cands[i];
        }
        for (i = 0; i < s->ncand; i++)
            s->cands[i] = tmp[i];
    }
}

void wsjtx_fst4sync_search(wsjtx_fst4sync_t *s,
    const int16_t *iwave, int npct)
{
    fst4_search_run(s, iwave, npct, 0, 0);
}

void wsjtx_fst4sync_search_loop(wsjtx_fst4sync_t *s,
    const int16_t *iwave, int npct, int ntol)
{
    fst4_search_run(s, iwave, npct, 1, ntol);
}

int wsjtx_fst4sync_ncand(const wsjtx_fst4sync_t *s)
{
    return s->ncand;
}

const wsjtx_fst4sync_cand_t *wsjtx_fst4sync_cands(
    const wsjtx_fst4sync_t *s)
{
    return s->cands;
}

int wsjtx_fst4sync_nfft1(const wsjtx_fst4sync_t *s)
{
    return s->nfft1;
}

int wsjtx_fst4sync_nfft2(const wsjtx_fst4sync_t *s)
{
    return s->nfft2;
}

int wsjtx_fst4sync_nsps(const wsjtx_fst4sync_t *s)
{
    return s->nsps;
}

int wsjtx_fst4sync_nss(const wsjtx_fst4sync_t *s)
{
    return s->nss;
}

int wsjtx_fst4sync_ndown(const wsjtx_fst4sync_t *s)
{
    return s->ndown;
}

int wsjtx_fst4sync_nspsec(const wsjtx_fst4sync_t *s)
{
    return s->nspsec;
}

float wsjtx_fst4sync_baud(const wsjtx_fst4sync_t *s)
{
    return s->baud;
}

float wsjtx_fst4sync_fs2(const wsjtx_fst4sync_t *s)
{
    return s->fs2;
}

float wsjtx_fst4sync_sigbw(const wsjtx_fst4sync_t *s)
{
    return s->sigbw;
}
