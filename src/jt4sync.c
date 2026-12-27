/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/fft.h>
#include <wsjtx/jt4code.h>
#include <wsjtx/jt4sync.h>

/* Sync search ported from WSJT-X lib/wav11.f90, lpf1.f90,
 * ps4.f90, sync4.f90, xcor4.f90, pctile.f90, shell.f90,
 * slope.f90, peakup.f90, and db.f90. */

#define JT4_NZ11 (60 * 11025)
#define JT4_NZ12 (60 * 12000)
#define JT4_NQ (WSJTX_JT4SYNC_NFFT / 4)

struct wsjtx_jt4sync {
    wsjtx_fft_t *w11f;
    wsjtx_fft_t *w11i;
    wsjtx_fft_t *lp1f;
    wsjtx_fft_t *lp1i;
    wsjtx_fft_t *ps4;
    float *x11;
    wsjtx_complex_f *c11;
    float *x12;
    wsjtx_complex_f *c12;
    float *d2;
    wsjtx_complex_f *cps;
};

static void jt4_free_plans(wsjtx_jt4sync_t *s)
{
    wsjtx_fft_free(s->ps4);
    wsjtx_fft_free(s->lp1i);
    wsjtx_fft_free(s->lp1f);
    wsjtx_fft_free(s->w11i);
    wsjtx_fft_free(s->w11f);
}

wsjtx_jt4sync_t *wsjtx_jt4sync_alloc(void)
{
    wsjtx_jt4sync_t *s =
        (wsjtx_jt4sync_t *)calloc(1, sizeof(*s));

    if (s == NULL)
        return NULL;
    s->w11f = wsjtx_fft_alloc(WSJTX_JT4SYNC_NFFT1);
    s->w11i = wsjtx_fft_alloc(WSJTX_JT4SYNC_NFFT2);
    s->lp1f = wsjtx_fft_alloc(WSJTX_JT4SYNC_NFFT2);
    s->lp1i = wsjtx_fft_alloc(WSJTX_JT4SYNC_NFFT3);
    s->ps4 = wsjtx_fft_alloc(WSJTX_JT4SYNC_NFFT);
    s->x11 = (float *)malloc(
        (size_t)WSJTX_JT4SYNC_NFFT1 * sizeof(float));
    s->c11 = (wsjtx_complex_f *)malloc(
        (size_t)(WSJTX_JT4SYNC_NFFT1 / 2 + 1) * sizeof(*s->c11));
    s->x12 = (float *)malloc(
        (size_t)WSJTX_JT4SYNC_NFFT2 * sizeof(float));
    s->c12 = (wsjtx_complex_f *)malloc(
        (size_t)(WSJTX_JT4SYNC_NFFT2 / 2 + 1) * sizeof(*s->c12));
    s->d2 = (float *)malloc(
        (size_t)(WSJTX_JT4SYNC_NFFT + 2) * sizeof(float));
    s->cps = (wsjtx_complex_f *)malloc(
        (size_t)(WSJTX_JT4SYNC_NFFT / 2 + 1) * sizeof(*s->cps));
    if (s->w11f == NULL || s->w11i == NULL || s->lp1f == NULL ||
        s->lp1i == NULL || s->ps4 == NULL || s->x11 == NULL ||
        s->c11 == NULL || s->x12 == NULL || s->c12 == NULL ||
        s->d2 == NULL || s->cps == NULL) {
        jt4_free_plans(s);
        free(s->cps);
        free(s->d2);
        free(s->c12);
        free(s->x12);
        free(s->c11);
        free(s->x11);
        free(s);
        return NULL;
    }
    return s;
}

void wsjtx_jt4sync_free(wsjtx_jt4sync_t *s)
{
    if (s == NULL)
        return;
    jt4_free_plans(s);
    free(s->cps);
    free(s->d2);
    free(s->c12);
    free(s->x12);
    free(s->c11);
    free(s->x11);
    free(s);
}

int wsjtx_jt4sync_resample(wsjtx_jt4sync_t *s, const int16_t *d2,
    int npts, float *dd)
{
    int jz, out, i, ia;

    if (npts > JT4_NZ12)
        npts = JT4_NZ12;
    if (npts < 0)
        npts = 0;
    jz = npts;
    for (i = 0; i < jz; i++)
        s->x11[i] = (float)d2[i];
    memset(s->x11 + jz, 0,
        (size_t)(WSJTX_JT4SYNC_NFFT1 - jz) * sizeof(float));
    wsjtx_fft_forward(s->w11f, s->x11, s->c11);
    ia = (int)(5000.0f / (12000.0f / WSJTX_JT4SYNC_NFFT1));
    memset(s->c11 + ia, 0,
        (size_t)(WSJTX_JT4SYNC_NFFT1 / 2 + 1 - ia) *
        sizeof(*s->c11));
    wsjtx_fft_backward(s->w11i, s->c11, s->x12);
    out = (int)((float)jz * 11025.0f / 12000.0f);
    for (i = 0; i < out; i++)
        dd[i] = 1.0e-6f * s->x12[i];
    return out;
}

int wsjtx_jt4sync_lowpass(wsjtx_jt4sync_t *s, const float *dd,
    int jz, float *dat)
{
    float fac = 1.0f / (float)WSJTX_JT4SYNC_NFFT2;
    int jz2, i;

    if (jz > WSJTX_JT4SYNC_NFFT2)
        jz = WSJTX_JT4SYNC_NFFT2;
    if (jz < 0)
        jz = 0;
    for (i = 0; i < jz; i++)
        s->x12[i] = fac * dd[i];
    memset(s->x12 + jz, 0,
        (size_t)(WSJTX_JT4SYNC_NFFT2 - jz) * sizeof(float));
    wsjtx_fft_forward(s->lp1f, s->x12, s->c12);
    memset(s->c12 + WSJTX_JT4SYNC_NFFT3 / 2, 0,
        (size_t)(WSJTX_JT4SYNC_NFFT2 / 2 + 1 -
            WSJTX_JT4SYNC_NFFT3 / 2) * sizeof(*s->c12));
    wsjtx_fft_backward(s->lp1i, s->c12, s->x12);
    /* The inverse writes NFFT3 samples; the tail of x12
     * past it is stale but never read. */
    jz2 = jz / 2;
    for (i = 0; i < jz2; i++)
        dat[i] = s->x12[i];
    return jz2;
}

int wsjtx_jt4sync_spectra(wsjtx_jt4sync_t *s, const float *dat,
    int jz, float *s2)
{
    int nsteps, nh = WSJTX_JT4SYNC_NH;
    int j, i;

    nsteps = jz / JT4_NQ - 1;
    if (nsteps > WSJTX_JT4SYNC_NSMAX)
        nsteps = WSJTX_JT4SYNC_NSMAX;
    if (nsteps < 0)
        nsteps = 0;
    for (j = 0; j < nsteps; j++) {
        const float *dp = dat + j * JT4_NQ;
        float fac = 1.0f / (float)WSJTX_JT4SYNC_NFFT;

        for (i = 0; i < nh; i++)
            s->d2[i] = dp[i] / 128.0f;
        memset(s->d2 + nh, 0,
            (size_t)(WSJTX_JT4SYNC_NFFT - nh) * sizeof(float));
        wsjtx_fft_forward(s->ps4, s->d2, s->cps);
        for (i = 0; i < nh; i++)
            s2[i + nh * j] = fac *
                (s->cps[i + 1].re * s->cps[i + 1].re +
                    s->cps[i + 1].im * s->cps[i + 1].im);
    }
    return nsteps;
}

static void jt4_shell(int n, float *a)
{
    int inc = 1, i, j;
    float v;

    for (;;) {
        inc = 3 * inc + 1;
        if (inc > n)
            break;
    }
    for (;;) {
        inc /= 3;
        for (i = inc; i < n; i++) {
            v = a[i];
            j = i;
            for (;;) {
                if (a[j - inc] > v) {
                    a[j] = a[j - inc];
                    j -= inc;
                    if (j < inc)
                        break;
                } else {
                    break;
                }
            }
            a[j] = v;
        }
        if (inc <= 1)
            break;
    }
}

static float jt4_pctile(const float *x, int npts, int npct)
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
    jt4_shell(npts, tmp);
    j = (int)roundf((float)npts * 0.01f * (float)npct);
    if (j < 1)
        j = 1;
    if (j > npts)
        j = npts;
    xpct = npts > 0 ? tmp[j - 1] : 1.0f;
    free(tmp);
    return xpct;
}

static void jt4_slope(float *y, int npts, float xpk)
{
    float sumw = 0.0f, sumx = 0.0f, sumy = 0.0f;
    float sumx2 = 0.0f, sumxy = 0.0f, sq = 0.0f, rms;
    float delta, a, b, x;
    int i;

    for (i = 1; i <= npts; i++) {
        if (fabsf((float)i - xpk) > 4.0f) {
            sumw += 1.0f;
            x = (float)i;
            sumx += x;
            sumy += y[i - 1];
            sumx2 += x * x;
            sumxy += x * y[i - 1];
        }
    }
    delta = sumw * sumx2 - sumx * sumx;
    a = (sumx2 * sumy - sumx * sumxy) / delta;
    b = (sumw * sumxy - sumx * sumy) / delta;
    for (i = 1; i <= npts; i++) {
        y[i - 1] -= a + b * (float)i;
        if (fabsf((float)i - xpk) > 4.0f)
            sq += y[i - 1] * y[i - 1];
    }
    rms = sqrtf(sq / (sumw - 4.0f));
    for (i = 0; i < npts; i++)
        y[i] /= rms;
}

static float jt4_peakup(float ym, float y0, float yp)
{
    float b = yp - ym;
    float c = yp + ym - 2.0f * y0;

    return -b / (2.0f * c);
}

static float jt4_db(float x)
{
    if (x > 1.259e-10f)
        return 10.0f * log10f(x);
    return -99.0f;
}

static const int jt4_nch[7] = { 1, 2, 4, 9, 18, 36, 72 };

/* CCF of the spectral array against the sync vector. ipk
 * and ich are one-based; ccf takes the lag window from
 * LAG1; lagpk takes the peak lag value. */
static void jt4_xcor4(const float *s2, int nsteps, int ipk,
    int ich, int mode4, float *ccf, float *ccf0, int *lagpk,
    float *flip)
{
    int nh = WSJTX_JT4SYNC_NH;
    int lag1 = WSJTX_JT4SYNC_LAG1;
    int lag2 = WSJTX_JT4SYNC_LAG2;
    float a[WSJTX_JT4SYNC_NSMAX];
    float ccfmax = 0.0f, ccfmin = 0.0f;
    int nw, j, lag, i, n, lagmin = 0;

    if (ich < 1)
        ich = 1;
    if (ich > 7)
        ich = 7;
    nw = jt4_nch[ich - 1];
    for (j = 1; j <= nsteps; j++) {
        n = 2 * mode4;
        if (mode4 == 1) {
            float s1 = s2[ipk - 1 + n + nh * (j - 1)];
            float s3 = s2[ipk - 1 + 3 * n + nh * (j - 1)];
            float s0 = s2[ipk - 1 + nh * (j - 1)];
            float s2v = s2[ipk - 1 + 2 * n + nh * (j - 1)];

            a[j - 1] = (s1 >= s3 ? s1 : s3) -
                (s0 >= s2v ? s0 : s2v);
        } else {
            int kz = nw / 2;
            float ss0 = 0.0f, ss1 = 0.0f, ss2 = 0.0f;
            float ss3 = 0.0f, wsum = 0.0f;
            int k;

            if (kz < 1)
                kz = 1;
            for (k = -kz + 1; k <= kz - 1; k++) {
                int ak = k < 0 ? -k : k;
                float w = (float)(kz - ak) / (float)nw;

                wsum += w;
                ss0 += w * s2[ipk - 1 + k + nh * (j - 1)];
                ss1 += w * s2[ipk - 1 + n + k + nh * (j - 1)];
                ss2 += w *
                    s2[ipk - 1 + 2 * n + k + nh * (j - 1)];
                ss3 += w *
                    s2[ipk - 1 + 3 * n + k + nh * (j - 1)];
            }
            a[j - 1] = ((ss1 >= ss3 ? ss1 : ss3) -
                (ss0 >= ss2 ? ss0 : ss2)) / sqrtf(wsum);
        }
    }
    for (lag = lag1; lag <= lag2; lag++) {
        float x = 0.0f;

        for (i = 1; i <= WSJTX_JT4SYNC_NSYM; i++) {
            j = 2 * i - 1 + lag;
            if (j >= 1 && j <= nsteps)
                x += a[j - 1] *
                    (float)(2 * wsjtx_jt4code_npr[i - 1] - 1);
        }
        ccf[lag - lag1] = 2.0f * x;
        if (ccf[lag - lag1] > ccfmax) {
            ccfmax = ccf[lag - lag1];
            *lagpk = lag;
        }
        if (ccf[lag - lag1] < ccfmin) {
            ccfmin = ccf[lag - lag1];
            lagmin = lag;
        }
    }
    *ccf0 = ccfmax;
    *flip = 1.0f;
    if (-ccfmin > ccfmax) {
        for (lag = lag1; lag <= lag2; lag++)
            ccf[lag - lag1] = -ccf[lag - lag1];
        *lagpk = lagmin;
        *ccf0 = -ccfmin;
        *flip = -1.0f;
    }
}

void wsjtx_jt4sync_search(wsjtx_jt4sync_t *s, const float *s2,
    int nsteps, int ntol, int nfqso, int mode4, int minwidth,
    float *dtx, float *dfx, float *snrx, float *snrsync,
    float *flip, float *width, float *ccfred, float *ccfblue)
{
    int nh = WSJTX_JT4SYNC_NH;
    int lag1 = WSJTX_JT4SYNC_LAG1;
    int lag2 = WSJTX_JT4SYNC_LAG2;
    int nlag = lag2 - lag1 + 1;
    float ccf[WSJTX_JT4SYNC_NCCF];
    float red[WSJTX_JT4SYNC_NH];
    float ccr[WSJTX_JT4SYNC_NH];
    float df = 0.5f * 11025.0f / (float)WSJTX_JT4SYNC_NFFT;
    float ftop = (float)nfqso + 7.0f * (float)mode4 * df;
    float syncbest = -1.0e30f, sync, base, ccfmax, ccf10;
    float sq, rms, xlag, xdt, dt = 2.0f / 11025.0f;
    int ia, ib, iamin, ibmax, iaa = 0, ibb = 0;
    int ich, i, ipk = 0, lagpk = 0, lagpk0, ichpk = 0;
    int lag, i1, nw, ns, jmax, ip = 0, i0b, i1b;
    float ccf0;
    int savered;

    (void)s;
    if (nsteps > WSJTX_JT4SYNC_NSMAX)
        nsteps = WSJTX_JT4SYNC_NSMAX;
    if (nsteps < 0)
        nsteps = 0;
    if (minwidth < 1)
        minwidth = 1;
    if (minwidth > 7)
        minwidth = 7;
    *snrx = -26.0f;
    if (ftop > 11025.0f / 4.0f)
        return;
    ia = (int)(((float)nfqso - (float)ntol) / df);
    ib = (int)(((float)nfqso + (float)ntol) / df);
    iamin = (int)roundf(100.0f / df);
    if (ia < iamin)
        ia = iamin;
    ibmax = (int)roundf(2700.0f / df) - 6 * mode4;
    if (ib > ibmax)
        ib = ibmax;
    for (i = 0; i < nh; i++) {
        ccr[i] = 0.0f;
        red[i] = 0.0f;
    }
    for (ich = minwidth; ich <= 7; ich++) {
        int kz = jt4_nch[ich - 1] / 2;

        savered = 0;
        iaa = ia + kz;
        ibb = ib - kz;
        for (i = iaa; i <= ibb; i++) {
            jt4_xcor4(s2, nsteps, i, ich, mode4, ccf, &ccf0,
                &lagpk0, flip);
            ccr[i - 1] = ccf0;
            jt4_slope(ccf, nlag, (float)(lagpk0 - lag1) + 1.0f);
            sync = fabsf(ccf[lagpk0 - lag1]);
            if (sync > syncbest * 1.03f) {
                ipk = i;
                lagpk = lagpk0;
                ichpk = ich;
                syncbest = sync;
                savered = 1;
            }
        }
        if (savered)
            memcpy(red, ccr, sizeof(red));
    }
    if (syncbest < -1.0e29f || ipk < 1)
        return;
    memcpy(ccr, red, sizeof(ccr));
    base = jt4_pctile(ccr + iaa - 1, ibb - iaa + 1, 45);
    for (i = 0; i < nh; i++)
        ccr[i] -= base;
    *dfx = (float)ipk * df;
    jt4_xcor4(s2, nsteps, ipk, ichpk, mode4, ccf, &ccfmax,
        &lagpk, flip);
    xlag = (float)lagpk;
    if (lagpk > lag1 && lagpk < lag2)
        xlag = (float)lagpk + jt4_peakup(ccf[lagpk - 1 - lag1],
            ccfmax, ccf[lagpk + 1 - lag1]);
    jt4_slope(ccf, nlag, xlag - (float)lag1 + 1.0f);
    sq = 0.0f;
    ns = 0;
    for (lag = lag1; lag <= lag2; lag++) {
        if (fabsf((float)lag - xlag) > 2.0f) {
            sq += ccf[lag - lag1] * ccf[lag - lag1];
            ns++;
        }
    }
    rms = sqrtf(sq / (float)ns);
    *snrsync = jt4_db(fabsf(ccf[lagpk - lag1] / rms - 1.0f)) -
        4.5f;
    if (*snrsync < 0.0f)
        *snrsync = 0.0f;
    xdt = xlag * (float)JT4_NQ;
    *dtx = (float)((int)xdt) * dt;
    ip = 0;
    for (i = 1; i < nh; i++) {
        if (ccr[i] > ccr[ip])
            ip = i;
    }
    ccf10 = 0.5f * ccr[ip];
    i0b = ia - 2;
    for (i = ip; i >= ia - 1; i--) {
        if (ccr[i] <= ccf10) {
            i0b = i;
            break;
        }
    }
    i1 = i0b;
    i1b = ib;
    for (i = ip; i <= ib - 1; i++) {
        if (ccr[i] <= ccf10) {
            i1b = i;
            break;
        }
    }
    nw = i1b - i1;
    *width = (float)nw * df;
    sq = 0.0f;
    ns = 0;
    iaa = ip + 1 - 10 * nw;
    if (iaa < ia)
        iaa = ia;
    ibb = ip + 1 + 10 * nw;
    if (ibb > ib)
        ibb = ib;
    jmax = 2 * mode4 / 3;
    for (i = iaa; i <= ibb; i++) {
        int jj = i - (ip + 1);

        if (jj < 0)
            jj = -jj;
        if (jj > nw && jj < jmax) {
            sq += ccr[jj - 1] * ccr[jj - 1];
            ns++;
        }
    }
    rms = sqrtf(sq / (float)ns);
    *snrx = 10.0f * log10f(ccr[ip] / rms) - 41.2f;
    if (ccfred != NULL)
        memcpy(ccfred, ccr, sizeof(ccr));
    if (ccfblue != NULL)
        memcpy(ccfblue, ccf, (size_t)nlag * sizeof(float));
}
