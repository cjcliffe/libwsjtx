/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/fft.h>
#include <wsjtx/ft8sync.h>
#include <wsjtx/q65sync.h>
#include <wsjtx/window.h>

#define FT8_NFFT1 3840
#define FT8_NSPS 1920
#define FT8_NSTEP 480
#define FT8_NF 93
#define FT8_NST 1920
#define FT8_NLAG (2 * WSJTX_FT8SYNC_JZ + 1)
#define FT8_GUARD 12

static const int ft8_icos7[7] = { 3, 1, 4, 0, 6, 5, 2 };

struct wsjtx_ft8sync {
    wsjtx_fft_t *plan;
    float *x;
    float *mag2;
    float *dd;
    float *spec;
    float *sync2d;
    float *sbase;
    float *window;
    float *red;
    float *red2;
    int *jpeak;
    int *jpeak2;
    int *indx;
    int *indx2;
    float *c0;
    wsjtx_ft8sync_cand_t *cands;
    int nfa;
    int nfb;
    float syncmin;
    int nfqso;
    int maxcand;
    int ia;
    int ib;
    int ncand;
};

static void *ft8_calloc(size_t n, size_t size)
{
    return calloc(n, size);
}

wsjtx_ft8sync_t *wsjtx_ft8sync_alloc(void)
{
    wsjtx_ft8sync_t *s =
        (wsjtx_ft8sync_t *)calloc(1, sizeof(*s));
    float wsum = 0.0f;
    int i;

    if (s == NULL)
        return NULL;
    s->plan = wsjtx_fft_alloc(FT8_NFFT1);
    s->x = (float *)ft8_calloc(FT8_NFFT1, sizeof(float));
    s->mag2 = (float *)ft8_calloc(FT8_NFFT1 / 2 + 1,
        sizeof(float));
    s->dd = (float *)ft8_calloc(WSJTX_FT8SYNC_NMAX,
        sizeof(float));
    s->spec = (float *)ft8_calloc(
        (size_t)WSJTX_FT8SYNC_NH1 * WSJTX_FT8SYNC_NHSYM +
            FT8_GUARD,
        sizeof(float));
    s->sync2d = (float *)ft8_calloc(
        (size_t)WSJTX_FT8SYNC_NH1 * FT8_NLAG, sizeof(float));
    s->sbase = (float *)ft8_calloc(WSJTX_FT8SYNC_NH1,
        sizeof(float));
    s->window = (float *)ft8_calloc(FT8_NFFT1, sizeof(float));
    s->red = (float *)ft8_calloc(WSJTX_FT8SYNC_NH1,
        sizeof(float));
    s->red2 = (float *)ft8_calloc(WSJTX_FT8SYNC_NH1,
        sizeof(float));
    s->jpeak = (int *)ft8_calloc(WSJTX_FT8SYNC_NH1,
        sizeof(int));
    s->jpeak2 = (int *)ft8_calloc(WSJTX_FT8SYNC_NH1,
        sizeof(int));
    s->indx = (int *)ft8_calloc(WSJTX_FT8SYNC_NH1,
        sizeof(int));
    s->indx2 = (int *)ft8_calloc(WSJTX_FT8SYNC_NH1,
        sizeof(int));
    s->c0 = (float *)ft8_calloc(
        (size_t)WSJTX_FT8SYNC_MAXPRECAND * 3, sizeof(float));
    s->cands = (wsjtx_ft8sync_cand_t *)ft8_calloc(
        WSJTX_FT8SYNC_MAXPRECAND, sizeof(*s->cands));
    if (s->plan == NULL || s->x == NULL || s->mag2 == NULL ||
        s->dd == NULL || s->spec == NULL ||
        s->sync2d == NULL || s->sbase == NULL ||
        s->window == NULL || s->red == NULL ||
        s->red2 == NULL || s->jpeak == NULL ||
        s->jpeak2 == NULL || s->indx == NULL ||
        s->indx2 == NULL || s->c0 == NULL ||
        s->cands == NULL) {
        wsjtx_ft8sync_free(s);
        return NULL;
    }
    wsjtx_window_nuttal(s->window, FT8_NFFT1);
    for (i = 0; i < FT8_NFFT1; i++)
        wsum += s->window[i];
    for (i = 0; i < FT8_NFFT1; i++)
        s->window[i] = s->window[i] / wsum * (float)FT8_NSPS *
            2.0f / 300.0f;
    return s;
}

void wsjtx_ft8sync_free(wsjtx_ft8sync_t *s)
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
    free(s->red2);
    free(s->jpeak);
    free(s->jpeak2);
    free(s->indx);
    free(s->indx2);
    free(s->c0);
    free(s->cands);
    free(s);
}

int wsjtx_ft8sync_setup(wsjtx_ft8sync_t *s, int nfa, int nfb,
    float syncmin, int nfqso, int maxcand)
{
    float df = 12000.0f / (float)FT8_NFFT1;
    int nwin, ia, ib;

    if (s == NULL || nfa >= nfb || maxcand < 0 ||
        maxcand > WSJTX_FT8SYNC_MAXCAND)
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
    ia = (int)roundf((float)nfa / df);
    if (ia < 1)
        ia = 1;
    ib = (int)roundf((float)nfb / df);
    if (ib - ia + 1 < 10)
        return -1;
    s->nfa = nfa;
    s->nfb = nfb;
    s->syncmin = syncmin;
    s->nfqso = nfqso;
    s->maxcand = maxcand;
    s->ia = ia - 1;
    s->ib = ib - 1;
    s->ncand = 0;
    return 0;
}

static void ft8_shell(int n, float *a)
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

static float ft8_pctile(const float *x, int npts, int npct)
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
    ft8_shell(npts, tmp);
    j = (int)roundf((float)npts * 0.01f * (float)npct);
    if (j < 1)
        j = 1;
    if (j > npts)
        j = npts;
    xpct = tmp[j - 1];
    free(tmp);
    return xpct;
}

static double ft8_determ(double array[10][10], int norder)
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

static void ft8_polyfit(const double *x, const double *y,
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
    delta = ft8_determ(array, nterms);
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
        a[l] = ft8_determ(array, nterms) / delta;
    }
}

static void ft8_baseline(float *s, int nfa, int nfb,
    float *sbase)
{
    double x[1000];
    double y[1000];
    double a[5];
    float df = 12000.0f / 3840.0f;
    int ia, ib, nlen, i0, k = 0, n, i;

    ia = (int)roundf((float)nfa / df);
    if (ia < 1)
        ia = 1;
    ib = (int)roundf((float)nfb / df);
    for (i = ia; i <= ib; i++)
        s[i - 1] = 10.0f * log10f(s[i - 1]);
    nlen = (ib - ia + 1) / 10;
    i0 = (ib - ia + 1) / 2;
    for (n = 0; n < 10; n++) {
        int ja = ia + n * nlen;
        int jb = ja + nlen - 1;
        float base = ft8_pctile(s + ja - 1, nlen, 10);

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
    ft8_polyfit(x, y, k, 5, a);
    for (i = 0; i < WSJTX_FT8SYNC_NH1; i++)
        sbase[i] = 0.0f;
    for (i = ia; i <= ib; i++) {
        double t = (double)(i - i0);

        /* The 0.65 offset is a single-precision literal
         * promoted into the double sum, then rounded once. */
        sbase[i - 1] = (float)(a[0] + t * (a[1] + t * (a[2] +
            t * (a[3] + t * a[4]))) + (double)0.65f);
    }
}

static void ft8_symspec_run(wsjtx_ft8sync_t *s)
{
    static const float fac = 1.0f / 300.0f;
    float savg[WSJTX_FT8SYNC_NH1];
    int j, i;

    for (j = 0; j < WSJTX_FT8SYNC_NHSYM; j++) {
        int ia2 = j * FT8_NSTEP;

        for (i = 0; i < FT8_NSPS; i++)
            s->x[i] = fac * s->dd[ia2 + i];
        for (i = FT8_NSPS; i < FT8_NFFT1; i++)
            s->x[i] = 0.0f;
        wsjtx_fft_forward_mag2(s->plan, s->x, s->mag2);
        for (i = 0; i < WSJTX_FT8SYNC_NH1; i++)
            s->spec[(size_t)j * WSJTX_FT8SYNC_NH1 + (size_t)i] =
                s->mag2[i + 1];
    }
    for (i = 0; i < WSJTX_FT8SYNC_NH1; i++)
        savg[i] = 0.0f;
    for (j = 0; j < FT8_NF; j++) {
        int ia = j * FT8_NST;

        if (ia + FT8_NFFT1 > WSJTX_FT8SYNC_NMAX)
            break;
        for (i = 0; i < FT8_NFFT1; i++)
            s->x[i] = s->dd[ia + i] * s->window[i];
        wsjtx_fft_forward_mag2(s->plan, s->x, s->mag2);
        for (i = 0; i < WSJTX_FT8SYNC_NH1; i++)
            savg[i] += s->mag2[i + 1];
    }
    ft8_baseline(savg, s->nfa, s->nfb, s->sbase);
}

void wsjtx_ft8sync_symspec(wsjtx_ft8sync_t *s,
    const int16_t *iwave)
{
    int n;

    for (n = 0; n < WSJTX_FT8SYNC_NMAX; n++)
        s->dd[n] = (float)iwave[n];
    ft8_symspec_run(s);
}

void wsjtx_ft8sync_symspec_f(wsjtx_ft8sync_t *s,
    const float *dd)
{
    memcpy(s->dd, dd,
        (size_t)WSJTX_FT8SYNC_NMAX * sizeof(float));
    ft8_symspec_run(s);
}

void wsjtx_ft8sync_search(wsjtx_ft8sync_t *s)
{
    float df = 12000.0f / (float)FT8_NFFT1;
    float tstep = (float)FT8_NSTEP / 12000.0f;
    int nssy = FT8_NSPS / FT8_NSTEP;
    int nfos = FT8_NFFT1 / FT8_NSPS;
    int jstrt = (int)(0.5f / tstep);
    int ia = s->ia;
    int ib = s->ib;
    int iz = ib - ia + 1;
    int npctile, ibase, ibase2, k, i, j, n;
    float base, base2;
    float syncs[WSJTX_FT8SYNC_MAXPRECAND];

    memset(s->sync2d, 0, (size_t)WSJTX_FT8SYNC_NH1 *
        FT8_NLAG * sizeof(float));
    for (i = ia; i <= ib; i++) {
        for (j = -WSJTX_FT8SYNC_JZ; j <= WSJTX_FT8SYNC_JZ;
            j++) {
            float ta = 0.0f, tb = 0.0f, tc = 0.0f;
            float t0a = 0.0f, t0b = 0.0f, t0c = 0.0f;
            float t, t0, sync_abc, sync_bc;

            for (n = 0; n < 7; n++) {
                int m = j + jstrt + nssy * n;

                if (m >= 1 && m <= WSJTX_FT8SYNC_NHSYM) {
                    size_t col = (size_t)(m - 1) *
                        WSJTX_FT8SYNC_NH1;

                    ta += s->spec[col + (size_t)i +
                        (size_t)nfos *
                        (size_t)ft8_icos7[n]];
                    for (k = 0; k < 7; k++)
                        t0a += s->spec[col + (size_t)i +
                            (size_t)nfos * (size_t)k];
                }
                {
                    size_t colb = (size_t)(m - 1 + nssy * 36) *
                        WSJTX_FT8SYNC_NH1;

                    tb += s->spec[colb + (size_t)i +
                        (size_t)nfos *
                        (size_t)ft8_icos7[n]];
                    for (k = 0; k < 7; k++)
                        t0b += s->spec[colb + (size_t)i +
                            (size_t)nfos * (size_t)k];
                }
                if (m + nssy * 72 <= WSJTX_FT8SYNC_NHSYM) {
                    size_t colc = (size_t)(m - 1 + nssy * 72) *
                        WSJTX_FT8SYNC_NH1;

                    tc += s->spec[colc + (size_t)i +
                        (size_t)nfos *
                        (size_t)ft8_icos7[n]];
                    for (k = 0; k < 7; k++)
                        t0c += s->spec[colc + (size_t)i +
                            (size_t)nfos * (size_t)k];
                }
            }
            t = ta + tb + tc;
            t0 = t0a + t0b + t0c;
            t0 = (t0 - t) / 6.0f;
            sync_abc = t / t0;
            t = tb + tc;
            t0 = t0b + t0c;
            t0 = (t0 - t) / 6.0f;
            sync_bc = t / t0;
            s->sync2d[(size_t)(j + WSJTX_FT8SYNC_JZ) *
                WSJTX_FT8SYNC_NH1 + (size_t)i] =
                sync_abc > sync_bc ? sync_abc : sync_bc;
        }
    }
    memset(s->red, 0,
        (size_t)WSJTX_FT8SYNC_NH1 * sizeof(float));
    memset(s->red2, 0,
        (size_t)WSJTX_FT8SYNC_NH1 * sizeof(float));
    for (i = ia; i <= ib; i++) {
        int lag;

        s->jpeak[i] = -10;
        s->red[i] = s->sync2d[(size_t)(-10 +
            WSJTX_FT8SYNC_JZ) * WSJTX_FT8SYNC_NH1 +
            (size_t)i];
        for (lag = -9; lag <= 10; lag++) {
            float v = s->sync2d[(size_t)(lag +
                WSJTX_FT8SYNC_JZ) * WSJTX_FT8SYNC_NH1 +
                (size_t)i];

            if (v > s->red[i]) {
                s->red[i] = v;
                s->jpeak[i] = lag;
            }
        }
        s->jpeak2[i] = -WSJTX_FT8SYNC_JZ;
        s->red2[i] = s->sync2d[(size_t)i];
        for (lag = -WSJTX_FT8SYNC_JZ + 1;
            lag <= WSJTX_FT8SYNC_JZ; lag++) {
            float v = s->sync2d[(size_t)(lag +
                WSJTX_FT8SYNC_JZ) * WSJTX_FT8SYNC_NH1 +
                (size_t)i];

            if (v > s->red2[i]) {
                s->red2[i] = v;
                s->jpeak2[i] = lag;
            }
        }
    }
    wsjtx_q65sync_indexx(s->red + ia, iz, s->indx);
    npctile = (int)roundf(0.40f * (float)iz);
    if (npctile < 1) {
        s->ncand = 0;
        return;
    }
    ibase = ia + s->indx[npctile - 1];
    if (ibase < 0)
        ibase = 0;
    if (ibase > WSJTX_FT8SYNC_NH1 - 1)
        ibase = WSJTX_FT8SYNC_NH1 - 1;
    base = s->red[ibase];
    for (i = 0; i < WSJTX_FT8SYNC_NH1; i++)
        s->red[i] /= base;
    wsjtx_q65sync_indexx(s->red2 + ia, iz, s->indx2);
    ibase2 = ia + s->indx2[npctile - 1];
    if (ibase2 < 0)
        ibase2 = 0;
    if (ibase2 > WSJTX_FT8SYNC_NH1 - 1)
        ibase2 = WSJTX_FT8SYNC_NH1 - 1;
    base2 = s->red2[ibase2];
    for (i = 0; i < WSJTX_FT8SYNC_NH1; i++)
        s->red2[i] /= base2;
    k = 0;
    for (i = 0; i < WSJTX_FT8SYNC_MAXPRECAND && i < iz; i++) {
        int nn = ia + s->indx[iz - 1 - i];

        if (k >= WSJTX_FT8SYNC_MAXPRECAND)
            break;
        if (s->red[nn] >= s->syncmin && !isnan(s->red[nn])) {
            s->c0[(size_t)k * 3] = (float)(nn + 1) * df;
            s->c0[(size_t)k * 3 + 1] =
                ((float)s->jpeak[nn] - 0.5f) * tstep;
            s->c0[(size_t)k * 3 + 2] = s->red[nn];
            k++;
        }
        if (s->jpeak2[nn] == s->jpeak[nn])
            continue;
        if (k >= WSJTX_FT8SYNC_MAXPRECAND)
            break;
        if (s->red2[nn] >= s->syncmin &&
            !isnan(s->red2[nn])) {
            s->c0[(size_t)k * 3] = (float)(nn + 1) * df;
            s->c0[(size_t)k * 3 + 1] =
                ((float)s->jpeak2[nn] - 0.5f) * tstep;
            s->c0[(size_t)k * 3 + 2] = s->red2[nn];
            k++;
        }
    }
    for (i = 0; i < k; i++) {
        int p;

        for (p = 0; p < i; p++) {
            float fdiff = fabsf(s->c0[(size_t)i * 3]) -
                fabsf(s->c0[(size_t)p * 3]);
            float tdiff = fabsf(s->c0[(size_t)i * 3 + 1] -
                s->c0[(size_t)p * 3 + 1]);

            if (fabsf(fdiff) < 4.0f && tdiff < 0.04f) {
                if (s->c0[(size_t)i * 3 + 2] >=
                    s->c0[(size_t)p * 3 + 2])
                    s->c0[(size_t)p * 3 + 2] = 0.0f;
                if (s->c0[(size_t)i * 3 + 2] <
                    s->c0[(size_t)p * 3 + 2])
                    s->c0[(size_t)i * 3 + 2] = 0.0f;
            }
        }
    }
    for (i = 0; i < k; i++)
        syncs[i] = s->c0[(size_t)i * 3 + 2];
    wsjtx_q65sync_indexx(syncs, k, s->indx);
    n = 0;
    for (i = 0; i < k; i++) {
        if (fabsf(s->c0[(size_t)i * 3] - (float)s->nfqso) <=
            10.0f && s->c0[(size_t)i * 3 + 2] >= s->syncmin) {
            s->cands[n].freq = s->c0[(size_t)i * 3];
            s->cands[n].xdt = s->c0[(size_t)i * 3 + 1];
            s->cands[n].sync = s->c0[(size_t)i * 3 + 2];
            s->c0[(size_t)i * 3 + 2] = 0.0f;
            n++;
        }
    }
    for (i = k - 1; i >= 0; i--) {
        j = s->indx[i];
        /* Upstream writes past its candidate array when the
         * priority pass already filled it; staying inside is
         * defined where upstream is not. */
        if (n >= WSJTX_FT8SYNC_MAXPRECAND)
            break;
        if (s->c0[(size_t)j * 3 + 2] >= s->syncmin) {
            s->cands[n].xdt = s->c0[(size_t)j * 3 + 1];
            s->cands[n].sync = s->c0[(size_t)j * 3 + 2];
            s->cands[n].freq =
                fabsf(s->c0[(size_t)j * 3]);
            n++;
            if (n >= s->maxcand)
                break;
        }
    }
    s->ncand = n;
}

int wsjtx_ft8sync_ncand(const wsjtx_ft8sync_t *s)
{
    return s->ncand;
}

const wsjtx_ft8sync_cand_t *wsjtx_ft8sync_cands(
    const wsjtx_ft8sync_t *s)
{
    return s->cands;
}

int wsjtx_ft8sync_ia(const wsjtx_ft8sync_t *s)
{
    return s->ia;
}

int wsjtx_ft8sync_ib(const wsjtx_ft8sync_t *s)
{
    return s->ib;
}

const float *wsjtx_ft8sync_spec(const wsjtx_ft8sync_t *s)
{
    return s->spec;
}

const float *wsjtx_ft8sync_sync2d(const wsjtx_ft8sync_t *s)
{
    return s->sync2d;
}

const float *wsjtx_ft8sync_sbase(const wsjtx_ft8sync_t *s)
{
    return s->sbase;
}
