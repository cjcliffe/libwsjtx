/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/fft.h>
#include <wsjtx/js8code.h>
#include <wsjtx/js8sync.h>
#include <wsjtx/q65sync.h>
#include <wsjtx/window.h>

/* Sync search ported from js8call v2.3.1 lib/js8/syncjs8.f90
 * and lib/js8/baselinejs8.f90, with file-static copies of
 * the shell, pctile, polyfit, and determ helpers. */

static const int js8_icos7a[2][7] = {
    { 4, 2, 5, 6, 1, 3, 0 },
    { 0, 6, 2, 3, 5, 4, 1 },
};
static const int js8_icos7b[2][7] = {
    { 4, 2, 5, 6, 1, 3, 0 },
    { 1, 5, 0, 2, 3, 6, 4 },
};
static const int js8_icos7c[2][7] = {
    { 4, 2, 5, 6, 1, 3, 0 },
    { 2, 5, 0, 6, 4, 1, 3 },
};

struct wsjtx_js8sync {
    wsjtx_fft_t *plan;
    float *x;
    float *mag2;
    float *dd;
    float *spec;
    float *sync2d;
    float *sbase;
    float *window;
    float *red;
    int *jpeak;
    int *indx;
    float *c0;
    wsjtx_js8sync_cand_t *cands;
    int nsubmode;
    int nfa;
    int nfb;
    float syncmin;
    int nfqso;
    int ia;
    int ib;
    int ncand;
    int nmax;
    int nh1;
    int nhsym;
    int nfft1;
    int nstep;
    int nsps;
    int jz;
    int nssy;
    int nfos;
    int jstrt;
    int icoset;
    double az;
};

wsjtx_js8sync_t *wsjtx_js8sync_alloc(void)
{
    return (wsjtx_js8sync_t *)calloc(1, sizeof(wsjtx_js8sync_t));
}

void wsjtx_js8sync_free(wsjtx_js8sync_t *s)
{
    if (s == NULL)
        return;
    wsjtx_fft_free(s->plan);
    free(s->x);
    free(s->mag2);
    free(s->dd);
    free(s->spec);
    free(s->sync2d);
    free(s->sbase);
    free(s->window);
    free(s->red);
    free(s->jpeak);
    free(s->indx);
    free(s->c0);
    free(s->cands);
    free(s);
}

static void js8_free_buffers(wsjtx_js8sync_t *s)
{
    wsjtx_fft_free(s->plan);
    s->plan = NULL;
    free(s->x);
    s->x = NULL;
    free(s->mag2);
    s->mag2 = NULL;
    free(s->dd);
    s->dd = NULL;
    free(s->spec);
    s->spec = NULL;
    free(s->sync2d);
    s->sync2d = NULL;
    free(s->sbase);
    s->sbase = NULL;
    free(s->window);
    s->window = NULL;
    free(s->red);
    s->red = NULL;
    free(s->jpeak);
    s->jpeak = NULL;
    free(s->indx);
    s->indx = NULL;
    free(s->c0);
    s->c0 = NULL;
    free(s->cands);
    s->cands = NULL;
}

int wsjtx_js8sync_setup(wsjtx_js8sync_t *s, int nsubmode,
    int nfa, int nfb, float syncmin, int nfqso)
{
    wsjtx_js8sub_t sub;
    float df;
    float wsum = 0.0f;
    int nwin, ia, ib, i;

    if (s == NULL || !wsjtx_js8_submode(nsubmode, &sub))
        return -1;
    if (nfa >= nfb)
        return -1;
    nwin = nfb - nfa;
    if (nfa < 100) {
        nfa = 100;
        if (nwin < 100)
            nfb = nfa + nwin;
    }
    if (nfb > 4910) {
        nfb = 4910;
        if (nwin < 100)
            nfa = nfb - nwin;
    }
    df = 12000.0f / (float)(2 * sub.nsps);
    ia = (int)roundf((float)nfa / df);
    if (ia < 1)
        ia = 1;
    ib = (int)roundf((float)nfb / df);
    /* Tone reads reach six spacings (twelve bins) past ib;
     * upstream reads out of bounds past the spectra there. */
    if (ib > sub.nsps - 12)
        ib = sub.nsps - 12;
    /* Bands past the sampled range read out of bounds
     * upstream; the port searches nothing there. */
    if (ia > sub.nsps)
        ia = sub.nsps + 1;
    js8_free_buffers(s);
    s->nmax = sub.ntxdur * 12000;
    s->nh1 = sub.nsps;
    s->nfft1 = 2 * sub.nsps;
    s->nstep = sub.nsps / 4;
    s->nsps = sub.nsps;
    s->nhsym = s->nmax / s->nstep - 3;
    s->jz = sub.jz;
    s->nssy = sub.nsps / s->nstep;
    s->nfos = s->nfft1 / sub.nsps;
    s->jstrt = (int)((float)sub.astart /
        ((float)s->nstep / 12000.0f));
    s->icoset = sub.costas == 1 ? 0 : 1;
    s->az = sub.az;
    s->plan = wsjtx_fft_alloc(s->nfft1);
    s->x = (float *)calloc((size_t)s->nfft1, sizeof(float));
    s->mag2 = (float *)calloc((size_t)(s->nfft1 / 2 + 1),
        sizeof(float));
    s->dd = (float *)calloc((size_t)s->nmax, sizeof(float));
    s->spec = (float *)calloc(
        (size_t)s->nh1 * (size_t)s->nhsym, sizeof(float));
    s->sync2d = (float *)calloc(
        (size_t)s->nh1 * (size_t)(2 * s->jz + 1),
        sizeof(float));
    s->sbase = (float *)calloc((size_t)s->nh1, sizeof(float));
    s->window = (float *)calloc((size_t)s->nfft1,
        sizeof(float));
    s->red = (float *)calloc((size_t)s->nh1, sizeof(float));
    s->jpeak = (int *)calloc((size_t)s->nh1, sizeof(int));
    /* The candidate sort needs MAXCAND entries, beyond NH1
     * on the narrow submodes where upstream overruns. */
    s->indx = (int *)calloc(
        (size_t)(s->nh1 > WSJTX_JS8SYNC_MAXCAND ? s->nh1 :
            WSJTX_JS8SYNC_MAXCAND),
        sizeof(int));
    s->c0 = (float *)calloc(
        (size_t)WSJTX_JS8SYNC_MAXCAND * 3, sizeof(float));
    s->cands = (wsjtx_js8sync_cand_t *)calloc(
        WSJTX_JS8SYNC_MAXCAND, sizeof(*s->cands));
    if (s->plan == NULL || s->x == NULL || s->mag2 == NULL ||
        s->dd == NULL || s->spec == NULL ||
        s->sync2d == NULL || s->sbase == NULL ||
        s->window == NULL || s->red == NULL ||
        s->jpeak == NULL || s->indx == NULL || s->c0 == NULL ||
        s->cands == NULL) {
        js8_free_buffers(s);
        return -1;
    }
    wsjtx_window_nuttal(s->window, s->nfft1);
    for (i = 0; i < s->nfft1; i++)
        wsum += s->window[i];
    for (i = 0; i < s->nfft1; i++)
        s->window[i] = s->window[i] / wsum *
            (float)s->nsps * 2.0f / 300.0f;
    s->nsubmode = nsubmode;
    s->nfa = nfa;
    s->nfb = nfb;
    s->syncmin = syncmin;
    s->nfqso = nfqso;
    s->ia = ia - 1;
    s->ib = ib - 1;
    s->ncand = 0;
    return 0;
}

static void js8_shell(int n, float *a)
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

static float js8_pctile(const float *x, int npts, int npct)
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
    js8_shell(npts, tmp);
    j = (int)roundf((float)npts * 0.01f * (float)npct);
    if (j < 1)
        j = 1;
    if (j > npts)
        j = npts;
    xpct = tmp[j - 1];
    free(tmp);
    return xpct;
}

static double js8_determ(double array[10][10], int norder)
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

static void js8_polyfit(const double *x, const double *y,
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
    delta = js8_determ(array, nterms);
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
        a[l] = js8_determ(array, nterms) / delta;
    }
}

static void js8_baseline(float *s, int ia, int ib,
    float *sbase, int nh1)
{
    double x[1000];
    double y[1000];
    double a[5];
    int nlen, i0, k = 0, n, i;

    for (i = 0; i < nh1; i++)
        sbase[i] = 0.0f;
    if (ia > nh1)
        return;
    for (i = ia; i <= ib; i++)
        s[i - 1] = 10.0f * log10f(s[i - 1]);
    nlen = (ib - ia + 1) / 10;
    i0 = (ib - ia + 1) / 2;
    for (n = 0; n < 10; n++) {
        int ja = ia + n * nlen;
        int jb = ja + nlen - 1;
        float base;

        /* Empty segments contribute no points; upstream
         * reads out of bounds for the unused threshold. */
        if (nlen < 1)
            continue;
        base = js8_pctile(s + ja - 1, nlen, 10);
        for (i = ja; i <= jb; i++) {
            if (s[i - 1] <= base) {
                if (k < 1000)
                    k++;
                x[k - 1] = (double)(i - i0);
                y[k - 1] = (double)s[i - 1];
            }
        }
    }
    for (n = 0; n < 5; n++)
        a[n] = 0.0;
    js8_polyfit(x, y, k, 5, a);
    for (i = ia; i <= ib; i++) {
        double t = (double)(i - i0);

        /* The 0.65 offset is a single-precision literal
         * promoted into the double sum, then rounded once. */
        sbase[i - 1] = (float)(a[0] + t * (a[1] + t * (a[2] +
            t * (a[3] + t * a[4]))) + (double)0.65f);
    }
}

static void js8_symspec_run(wsjtx_js8sync_t *s)
{
    float *savg;
    int j, i;

    savg = (float *)calloc((size_t)s->nh1, sizeof(float));
    if (savg == NULL)
        return;
    memset(s->spec, 0,
        (size_t)s->nh1 * (size_t)s->nhsym * sizeof(float));
    for (j = 0; j < s->nhsym; j++) {
        int ia2 = j * s->nstep;

        if (ia2 + s->nfft1 > s->nmax)
            break;
        for (i = 0; i < s->nfft1; i++)
            s->x[i] = s->dd[ia2 + i] * s->window[i];
        wsjtx_fft_forward_mag2(s->plan, s->x, s->mag2);
        for (i = 0; i < s->nh1; i++) {
            float e = s->mag2[i + 1];

            s->spec[(size_t)j * (size_t)s->nh1 + (size_t)i] =
                e;
            savg[i] += e;
        }
    }
    js8_baseline(savg, s->ia + 1, s->ib + 1, s->sbase,
        s->nh1);
    free(savg);
}

void wsjtx_js8sync_symspec(wsjtx_js8sync_t *s,
    const int16_t *iwave)
{
    int n;

    for (n = 0; n < s->nmax; n++)
        s->dd[n] = (float)iwave[n];
    js8_symspec_run(s);
}

void wsjtx_js8sync_symspec_f(wsjtx_js8sync_t *s,
    const float *dd)
{
    memcpy(s->dd, dd, (size_t)s->nmax * sizeof(float));
    js8_symspec_run(s);
}

void wsjtx_js8sync_search(wsjtx_js8sync_t *s)
{
    float df = 12000.0f / (float)s->nfft1;
    float tstep = (float)s->nstep / 12000.0f;
    int ia = s->ia;
    int ib = s->ib;
    int iz = ib - ia + 1;
    int npctile, ibase, k, i, j, n;
    float base;
    float smax = 0.0f;

    if (ia > ib || ia >= s->nh1) {
        s->ncand = 0;
        return;
    }
    memset(s->sync2d, 0,
        (size_t)s->nh1 * (size_t)(2 * s->jz + 1) *
            sizeof(float));
    for (i = ia; i <= ib; i++) {
        for (j = -s->jz; j <= s->jz; j++) {
            float ta = 0.0f, tb = 0.0f, tc = 0.0f;
            float t0a = 0.0f, t0b = 0.0f, t0c = 0.0f;
            float t, t0, sabc, sab, sbc, best;

            for (n = 0; n < 7; n++) {
                int m = j + s->jstrt + s->nssy * n;
                int sy;

                sy = m;
                if (sy >= 1 && sy <= s->nhsym) {
                    size_t col = (size_t)(sy - 1) *
                        (size_t)s->nh1;

                    ta += s->spec[col + (size_t)i +
                        (size_t)s->nfos *
                        (size_t)js8_icos7a[s->icoset][n]];
                    for (k = 0; k < 7; k++)
                        t0a += s->spec[col + (size_t)i +
                            (size_t)s->nfos * (size_t)k];
                }
                sy = m + s->nssy * 36;
                if (sy >= 1 && sy <= s->nhsym) {
                    size_t col = (size_t)(sy - 1) *
                        (size_t)s->nh1;

                    tb += s->spec[col + (size_t)i +
                        (size_t)s->nfos *
                        (size_t)js8_icos7b[s->icoset][n]];
                    for (k = 0; k < 7; k++)
                        t0b += s->spec[col + (size_t)i +
                            (size_t)s->nfos * (size_t)k];
                }
                sy = m + s->nssy * 72;
                if (sy >= 1 && sy <= s->nhsym) {
                    size_t col = (size_t)(sy - 1) *
                        (size_t)s->nh1;

                    tc += s->spec[col + (size_t)i +
                        (size_t)s->nfos *
                        (size_t)js8_icos7c[s->icoset][n]];
                    for (k = 0; k < 7; k++)
                        t0c += s->spec[col + (size_t)i +
                            (size_t)s->nfos * (size_t)k];
                }
            }
            t = ta + tb + tc;
            t0 = t0a + t0b + t0c;
            t0 = (t0 - t) / 6.0f;
            sabc = t / t0;
            t = ta + tb;
            t0 = t0a + t0b;
            t0 = (t0 - t) / 6.0f;
            sab = t / t0;
            t = tb + tc;
            t0 = t0b + t0c;
            t0 = (t0 - t) / 6.0f;
            sbc = t / t0;
            /* Upstream max() is a left-fold cascade; NaN
             * in the last arm poisons, elsewhere drops. */
            best = sabc >= sab ? sabc : sab;
            best = best >= sbc ? best : sbc;
            s->sync2d[(size_t)(j + s->jz) * (size_t)s->nh1 +
                (size_t)i] = best;
        }
    }
    memset(s->red, 0, (size_t)s->nh1 * sizeof(float));
    for (i = ia; i <= ib; i++) {
        int j0 = -s->jz;
        float peak = (float)NAN;
        int have = 0;

        /* Upstream maxloc skips NaN; all-NaN takes the
         * first lag. */
        for (j = -s->jz; j <= s->jz; j++) {
            float e = s->sync2d[(size_t)(j + s->jz) *
                (size_t)s->nh1 + (size_t)i];

            if (isnan(e))
                continue;
            if (!have || e > peak) {
                peak = e;
                j0 = j;
                have = 1;
            }
        }
        s->jpeak[i] = j0;
        s->red[i] = peak;
    }
    wsjtx_q65sync_indexx(s->red + ia, iz, s->indx);
    npctile = (int)roundf(0.40f * (float)iz);
    if (npctile < 1) {
        s->ncand = 0;
        return;
    }
    ibase = s->indx[npctile - 1] + ia;
    if (ibase < 0)
        ibase = 0;
    if (ibase >= s->nh1)
        ibase = s->nh1 - 1;
    base = s->red[ibase];
    for (i = 0; i < s->nh1; i++)
        s->red[i] /= base;
    k = 0;
    for (i = 1; i <= iz && i <= WSJTX_JS8SYNC_MAXCAND; i++) {
        int bin = ia + s->indx[iz - i];

        if (k >= WSJTX_JS8SYNC_MAXCAND)
            break;
        if (!(s->red[bin] >= s->syncmin))
            break;
        s->c0[(size_t)k * 3] = (float)(bin + 1) * df;
        s->c0[(size_t)k * 3 + 1] =
            ((float)s->jpeak[bin] - 0.5f) * tstep;
        s->c0[(size_t)k * 3 + 2] = s->red[bin];
        k++;
    }
    s->ncand = k;
    for (i = 0; i < s->ncand; i++) {
        if (i < 1)
            continue;
        for (j = 0; j < i; j++) {
            float fdiff = fabsf(s->c0[(size_t)i * 3]) -
                fabsf(s->c0[(size_t)j * 3]);

            if ((double)fabsf(fdiff) < s->az) {
                if (s->c0[(size_t)i * 3 + 2] >=
                    s->c0[(size_t)j * 3 + 2])
                    s->c0[(size_t)j * 3 + 2] = 0.0f;
                if (s->c0[(size_t)i * 3 + 2] <
                    s->c0[(size_t)j * 3 + 2])
                    s->c0[(size_t)i * 3 + 2] = 0.0f;
            }
        }
    }
    for (i = 0; i < s->ncand; i++) {
        if (fabsf(s->c0[(size_t)i * 3] - (float)s->nfqso) <
            10.0f)
            s->c0[(size_t)i * 3] = -s->c0[(size_t)i * 3];
    }
    for (i = 0; i < s->nh1 * s->nhsym; i++) {
        if (s->spec[i] > smax)
            smax = s->spec[i];
    }
    {
        float fac = 20.0f / smax;

        for (i = 0; i < s->nh1 * s->nhsym; i++)
            s->spec[i] = fac * s->spec[i];
    }
    {
        float *freqs =
            (float *)malloc((size_t)s->ncand * sizeof(float));

        if (freqs == NULL) {
            s->ncand = 0;
            return;
        }
        for (i = 0; i < s->ncand; i++)
            freqs[i] = s->c0[(size_t)i * 3];
        wsjtx_q65sync_indexx(freqs, s->ncand, s->indx);
        k = 0;
        for (i = 0; i < s->ncand; i++) {
            int src = s->indx[i];

            if (s->c0[(size_t)src * 3 + 2] >= s->syncmin) {
                s->cands[k].freq =
                    fabsf(s->c0[(size_t)src * 3]);
                s->cands[k].xdt = s->c0[(size_t)src * 3 + 1];
                s->cands[k].sync = s->c0[(size_t)src * 3 + 2];
                k++;
            }
        }
        free(freqs);
    }
    s->ncand = k;
}

int wsjtx_js8sync_nmax(const wsjtx_js8sync_t *s)
{
    return s->nmax;
}

int wsjtx_js8sync_nh1(const wsjtx_js8sync_t *s)
{
    return s->nh1;
}

int wsjtx_js8sync_nhsym(const wsjtx_js8sync_t *s)
{
    return s->nhsym;
}

int wsjtx_js8sync_jz(const wsjtx_js8sync_t *s)
{
    return s->jz;
}

int wsjtx_js8sync_ncand(const wsjtx_js8sync_t *s)
{
    return s->ncand;
}

const wsjtx_js8sync_cand_t *wsjtx_js8sync_cands(
    const wsjtx_js8sync_t *s)
{
    return s->cands;
}

int wsjtx_js8sync_ia(const wsjtx_js8sync_t *s)
{
    return s->ia;
}

int wsjtx_js8sync_ib(const wsjtx_js8sync_t *s)
{
    return s->ib;
}

const float *wsjtx_js8sync_spec(const wsjtx_js8sync_t *s)
{
    return s->spec;
}

const float *wsjtx_js8sync_sync2d(const wsjtx_js8sync_t *s)
{
    return s->sync2d;
}

const float *wsjtx_js8sync_sbase(const wsjtx_js8sync_t *s)
{
    return s->sbase;
}

