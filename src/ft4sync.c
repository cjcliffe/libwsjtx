/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/fft.h>
#include <wsjtx/ft4sync.h>
#include <wsjtx/window.h>

#define FT4_NFFT1 2304
#define FT4_NSPS 576
#define FT4_NSTEP 576

struct wsjtx_ft4sync {
    wsjtx_fft_t *plan;
    float *x;
    float *mag2;
    float *dd;
    float *spec;
    float *savg;
    float *savsm;
    float *sbase;
    float *window;
    wsjtx_ft4sync_cand_t *cands;
    int nfa;
    int nfb;
    float syncmin;
    int nfqso;
    int maxcand;
    int ncand;
};

wsjtx_ft4sync_t *wsjtx_ft4sync_alloc(void)
{
    wsjtx_ft4sync_t *s =
        (wsjtx_ft4sync_t *)calloc(1, sizeof(*s));

    if (s == NULL)
        return NULL;
    s->plan = wsjtx_fft_alloc(FT4_NFFT1);
    s->x = (float *)calloc(FT4_NFFT1, sizeof(float));
    s->mag2 = (float *)calloc(FT4_NFFT1 / 2 + 1, sizeof(float));
    s->dd = (float *)calloc(WSJTX_FT4SYNC_NMAX, sizeof(float));
    s->spec = (float *)calloc(
        (size_t)WSJTX_FT4SYNC_NH1 * WSJTX_FT4SYNC_NHSYM,
        sizeof(float));
    s->savg = (float *)calloc(WSJTX_FT4SYNC_NH1, sizeof(float));
    s->savsm = (float *)calloc(WSJTX_FT4SYNC_NH1, sizeof(float));
    s->sbase = (float *)calloc(WSJTX_FT4SYNC_NH1, sizeof(float));
    s->window = (float *)calloc(FT4_NFFT1, sizeof(float));
    s->cands = (wsjtx_ft4sync_cand_t *)calloc(
        WSJTX_FT4SYNC_MAXCAND, sizeof(*s->cands));
    if (s->plan == NULL || s->x == NULL || s->mag2 == NULL ||
        s->dd == NULL || s->spec == NULL || s->savg == NULL ||
        s->savsm == NULL || s->sbase == NULL ||
        s->window == NULL || s->cands == NULL) {
        wsjtx_ft4sync_free(s);
        return NULL;
    }
    wsjtx_window_nuttal(s->window, FT4_NFFT1);
    return s;
}

void wsjtx_ft4sync_free(wsjtx_ft4sync_t *s)
{
    if (s == NULL)
        return;
    wsjtx_fft_free(s->plan);
    free(s->x);
    free(s->mag2);
    free(s->dd);
    free(s->spec);
    free(s->savg);
    free(s->savsm);
    free(s->sbase);
    free(s->window);
    free(s->cands);
    free(s);
}

int wsjtx_ft4sync_setup(wsjtx_ft4sync_t *s, int fa, int fb,
    float syncmin, int nfqso, int maxcand)
{
    float df = 12000.0f / (float)FT4_NFFT1;
    int nfa, nfb;

    if (s == NULL || fa >= fb || maxcand < 0 ||
        maxcand > WSJTX_FT4SYNC_MAXCAND)
        return -1;
    nfa = (int)((float)fa / df);
    if (nfa < (int)roundf(200.0f / df))
        nfa = (int)roundf(200.0f / df);
    nfb = (int)((float)fb / df);
    if (nfb > (int)roundf(4910.0f / df))
        nfb = (int)roundf(4910.0f / df);
    if (nfb - nfa + 1 < 10)
        return -1;
    s->nfa = nfa;
    s->nfb = nfb;
    s->syncmin = syncmin;
    s->nfqso = nfqso;
    s->maxcand = maxcand;
    s->ncand = 0;
    return 0;
}

static void ft4_shell(int n, float *a)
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

static float ft4_pctile(const float *x, int npts, int npct)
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
    ft4_shell(npts, tmp);
    j = (int)roundf((float)npts * 0.01f * (float)npct);
    if (j < 1)
        j = 1;
    if (j > npts)
        j = npts;
    xpct = tmp[j - 1];
    free(tmp);
    return xpct;
}

static double ft4_determ(double array[10][10], int norder)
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

static void ft4_polyfit(const double *x, const double *y,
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
    delta = ft4_determ(array, nterms);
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
        a[l] = ft4_determ(array, nterms) / delta;
    }
}

static void ft4_baseline(float *s, int nfa, int nfb,
    float *sbase)
{
    double x[1000];
    double y[1000];
    double a[5];
    float df = 12000.0f / (float)FT4_NFFT1;
    int ia, ib, nlen, i0, k = 0, n, i;

    ia = (int)roundf(200.0f / df);
    if (ia < nfa)
        ia = nfa;
    ib = WSJTX_FT4SYNC_NH1;
    if (ib > nfb)
        ib = nfb;
    for (i = ia; i <= ib; i++)
        s[i - 1] = 10.0f * log10f(s[i - 1]);
    nlen = (ib - ia + 1) / 10;
    i0 = (ib - ia + 1) / 2;
    for (n = 0; n < 10; n++) {
        int ja = ia + n * nlen;
        int jb = ja + nlen - 1;
        float base = ft4_pctile(s + ja - 1, nlen, 10);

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
    ft4_polyfit(x, y, k, 5, a);
    for (i = 0; i < WSJTX_FT4SYNC_NH1; i++)
        sbase[i] = 0.0f;
    for (i = ia; i <= ib; i++) {
        double t = (double)(i - i0);

        sbase[i - 1] = powf(10.0f, (float)(a[0] + t * (a[1] +
            t * (a[2] + t * (a[3] + t * a[4]))) +
            (double)0.65f) / 10.0f);
    }
}

static void ft4_symspec_run(wsjtx_ft4sync_t *s)
{
    static const float fac = 1.0f / 300.0f;
    int j, i;

    for (i = 0; i < WSJTX_FT4SYNC_NH1; i++)
        s->savg[i] = 0.0f;
    for (j = 0; j < WSJTX_FT4SYNC_NHSYM; j++) {
        int ia = j * FT4_NSTEP;

        if (ia + FT4_NFFT1 > WSJTX_FT4SYNC_NMAX)
            break;
        for (i = 0; i < FT4_NFFT1; i++)
            s->x[i] = fac * s->dd[ia + i] * s->window[i];
        wsjtx_fft_forward_mag2(s->plan, s->x, s->mag2);
        for (i = 0; i < WSJTX_FT4SYNC_NH1; i++) {
            float v = s->mag2[i + 1];

            s->spec[(size_t)j * WSJTX_FT4SYNC_NH1 + (size_t)i] =
                v;
            s->savg[i] += v;
        }
    }
    for (i = 0; i < WSJTX_FT4SYNC_NH1; i++)
        s->savg[i] /= (float)WSJTX_FT4SYNC_NHSYM;
    for (i = 0; i < WSJTX_FT4SYNC_NH1; i++)
        s->savsm[i] = 0.0f;
    for (i = 7; i <= WSJTX_FT4SYNC_NH1 - 8; i++) {
        float sum = 0.0f;
        int m;

        for (m = -7; m <= 7; m++)
            sum += s->savg[i + m];
        s->savsm[i] = sum / 15.0f;
    }
    ft4_baseline(s->savg, s->nfa, s->nfb, s->sbase);
}

void wsjtx_ft4sync_symspec(wsjtx_ft4sync_t *s,
    const int16_t *iwave)
{
    int n;

    for (n = 0; n < WSJTX_FT4SYNC_NMAX; n++)
        s->dd[n] = (float)iwave[n];
    ft4_symspec_run(s);
}

void wsjtx_ft4sync_symspec_f(wsjtx_ft4sync_t *s,
    const float *dd)
{
    memcpy(s->dd, dd,
        (size_t)WSJTX_FT4SYNC_NMAX * sizeof(float));
    ft4_symspec_run(s);
}

void wsjtx_ft4sync_search(wsjtx_ft4sync_t *s)
{
    float df = 12000.0f / (float)FT4_NFFT1;
    float f_offset = -1.5f * 12000.0f / (float)FT4_NSPS;
    int ia = s->nfa - 1;
    int ib = s->nfb - 1;
    int ncand = 0;
    int i, n1, n2;

    memset(s->cands, 0,
        (size_t)WSJTX_FT4SYNC_MAXCAND * sizeof(*s->cands));
    for (i = ia; i <= ib; i++) {
        if (s->sbase[i] <= 0.0f) {
            s->ncand = 0;
            return;
        }
    }
    for (i = ia; i <= ib; i++)
        s->savsm[i] /= s->sbase[i];
    for (i = ia + 1; i <= ib - 1; i++) {
        float den, del = 0.0f, fpeak, speak;

        /* Positive comparisons like upstream: NaN bins
         * fail every .ge. test and are never picked. */
        if (!(s->savsm[i] >= s->savsm[i - 1] &&
            s->savsm[i] >= s->savsm[i + 1] &&
            s->savsm[i] >= s->syncmin))
            continue;
        den = s->savsm[i - 1] - 2.0f * s->savsm[i] +
            s->savsm[i + 1];
        if (den != 0.0f) {
            del = 0.5f * (s->savsm[i - 1] - s->savsm[i + 1]) /
                den;
        }
        fpeak = ((float)(i + 1) + del) * df + f_offset;
        if (fpeak < 200.0f || fpeak > 4910.0f)
            continue;
        speak = s->savsm[i] - 0.25f *
            (s->savsm[i - 1] - s->savsm[i + 1]) * del;
        s->cands[ncand].freq = fpeak;
        s->cands[ncand].speak = speak;
        ncand++;
        if (ncand == s->maxcand)
            break;
    }
    {
        wsjtx_ft4sync_cand_t tmp[WSJTX_FT4SYNC_MAXCAND];

        n1 = 0;
        for (i = 0; i < ncand; i++) {
            if (fabsf(s->cands[i].freq - (float)s->nfqso) <=
                20.0f)
                n1++;
        }
        n2 = n1;
        n1 = 0;
        for (i = 0; i < ncand; i++) {
            if (fabsf(s->cands[i].freq - (float)s->nfqso) <=
                20.0f)
                tmp[n1++] = s->cands[i];
            else
                tmp[n2++] = s->cands[i];
        }
        for (i = 0; i < ncand; i++)
            s->cands[i] = tmp[i];
    }
    s->ncand = ncand;
}

int wsjtx_ft4sync_ncand(const wsjtx_ft4sync_t *s)
{
    return s->ncand;
}

const wsjtx_ft4sync_cand_t *wsjtx_ft4sync_cands(
    const wsjtx_ft4sync_t *s)
{
    return s->cands;
}

int wsjtx_ft4sync_ia(const wsjtx_ft4sync_t *s)
{
    return s->nfa - 1;
}

int wsjtx_ft4sync_ib(const wsjtx_ft4sync_t *s)
{
    return s->nfb - 1;
}

const float *wsjtx_ft4sync_spec(const wsjtx_ft4sync_t *s)
{
    return s->spec;
}

const float *wsjtx_ft4sync_savsm(const wsjtx_ft4sync_t *s)
{
    return s->savsm;
}

const float *wsjtx_ft4sync_sbase(const wsjtx_ft4sync_t *s)
{
    return s->sbase;
}
