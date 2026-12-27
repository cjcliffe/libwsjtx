/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/fft.h>
#include <wsjtx/msk144sync.h>

/* Sync ported from WSJT-X lib/analytic.f90 (the
 * bandpass half), lib/tweak1.f90, lib/msk144sync.f90,
 * and lib/msk144_freq_search.f90. The equalizer
 * correction is an exact identity at the zero
 * coefficients the disk path runs, so the filter is
 * the bandpass alone. */

#define MSK_NH (WSJTX_MSK144SYNC_NFFT / 2)
#define MSK_MAXN (8 * WSJTX_MSK144SYNC_NSPM)

struct wsjtx_msk144sync {
    wsjtx_fft_cc_t *plan;
    float *h;
    wsjtx_complex_f *buf;
    wsjtx_complex_f *cdat2;
    wsjtx_complex_f *c;
    wsjtx_complex_f *ct2;
    wsjtx_complex_f *cc;
    float *xcc;
    float *xcco;
    wsjtx_complex_f cb[42];
};

wsjtx_msk144sync_t *wsjtx_msk144sync_alloc(void)
{
    wsjtx_msk144sync_t *s =
        (wsjtx_msk144sync_t *)calloc(1, sizeof(*s));
    float pi, t, beta, df;
    float pp[12];
    int s8[8] = { 0, 1, 1, 1, 0, 0, 1, 0 };
    int i;

    if (s == NULL)
        return NULL;
    s->plan = wsjtx_fft_cc_alloc(WSJTX_MSK144SYNC_NFFT);
    s->h = (float *)malloc(
        (size_t)(MSK_NH + 1) * sizeof(float));
    s->buf = (wsjtx_complex_f *)malloc(
        (size_t)WSJTX_MSK144SYNC_NFFT *
        sizeof(wsjtx_complex_f));
    s->cdat2 = (wsjtx_complex_f *)malloc(
        (size_t)MSK_MAXN * sizeof(wsjtx_complex_f));
    s->c = (wsjtx_complex_f *)malloc(
        (size_t)WSJTX_MSK144SYNC_NSPM *
        sizeof(wsjtx_complex_f));
    s->ct2 = (wsjtx_complex_f *)malloc(
        (size_t)(2 * WSJTX_MSK144SYNC_NSPM) *
        sizeof(wsjtx_complex_f));
    s->cc = (wsjtx_complex_f *)malloc(
        (size_t)WSJTX_MSK144SYNC_NSPM *
        sizeof(wsjtx_complex_f));
    s->xcc = (float *)malloc(
        (size_t)WSJTX_MSK144SYNC_NSPM * sizeof(float));
    s->xcco = (float *)malloc(
        (size_t)WSJTX_MSK144SYNC_NSPM * sizeof(float));
    if (s->plan == NULL || s->h == NULL || s->buf == NULL ||
        s->cdat2 == NULL || s->c == NULL || s->ct2 == NULL ||
        s->cc == NULL || s->xcc == NULL || s->xcco == NULL) {
        wsjtx_msk144sync_free(s);
        return NULL;
    }
    pi = 4.0f * atanf(1.0f);
    t = 1.0f / 2000.0f;
    beta = 0.1f;
    df = 12000.0f / (float)WSJTX_MSK144SYNC_NFFT;
    for (i = 0; i <= MSK_NH; i++) {
        float ff = (float)i * df;
        float f = ff - 1500.0f;
        float af = fabsf(f);

        s->h[i] = 1.0f;
        if (af > (1.0f - beta) / (2.0f * t) &&
            af <= (1.0f + beta) / (2.0f * t)) {
            s->h[i] *= 0.5f * (1.0f + cosf((pi * t / beta) *
                (af - (1.0f - beta) / (2.0f * t))));
        } else if (af > (1.0f + beta) / (2.0f * t)) {
            s->h[i] = 0.0f;
        }
    }
    for (i = 0; i < 12; i++)
        pp[i] = sinf((float)i * pi / 12.0f);
    for (i = 0; i < 8; i++)
        s8[i] = 2 * s8[i] - 1;
    for (i = 0; i < 6; i++)
        s->cb[i].im = pp[i + 6] * (float)s8[0];
    for (i = 0; i < 12; i++)
        s->cb[6 + i].im = pp[i] * (float)s8[2];
    for (i = 0; i < 12; i++)
        s->cb[18 + i].im = pp[i] * (float)s8[4];
    for (i = 0; i < 12; i++)
        s->cb[30 + i].im = pp[i] * (float)s8[6];
    for (i = 0; i < 12; i++)
        s->cb[i].re = pp[i] * (float)s8[1];
    for (i = 0; i < 12; i++)
        s->cb[12 + i].re = pp[i] * (float)s8[3];
    for (i = 0; i < 12; i++)
        s->cb[24 + i].re = pp[i] * (float)s8[5];
    for (i = 0; i < 6; i++)
        s->cb[36 + i].re = pp[i] * (float)s8[7];
    return s;
}

void wsjtx_msk144sync_free(wsjtx_msk144sync_t *s)
{
    if (s == NULL)
        return;
    wsjtx_fft_cc_free(s->plan);
    free(s->h);
    free(s->buf);
    free(s->cdat2);
    free(s->c);
    free(s->ct2);
    free(s->cc);
    free(s->xcc);
    free(s->xcco);
    free(s);
}

void wsjtx_msk144sync_analytic(wsjtx_msk144sync_t *s,
    const float *d, int npts, wsjtx_complex_f *c)
{
    float fac = 2.0f / (float)WSJTX_MSK144SYNC_NFFT;
    int i;

    for (i = 0; i < npts; i++) {
        s->buf[i].re = fac * d[i];
        s->buf[i].im = 0.0f;
    }
    for (i = npts; i < WSJTX_MSK144SYNC_NFFT; i++) {
        s->buf[i].re = 0.0f;
        s->buf[i].im = 0.0f;
    }
    wsjtx_fft_cc_forward(s->plan, s->buf, c);
    for (i = 0; i <= MSK_NH; i++)
        c[i] = wsjtx_cscale(c[i], s->h[i]);
    c[0] = wsjtx_cscale(c[0], 0.5f);
    for (i = MSK_NH + 1; i < WSJTX_MSK144SYNC_NFFT; i++) {
        c[i].re = 0.0f;
        c[i].im = 0.0f;
    }
    wsjtx_fft_cc_backward(s->plan, c, s->buf);
    memcpy(c, s->buf, (size_t)WSJTX_MSK144SYNC_NFFT *
        sizeof(wsjtx_complex_f));
}

static void msk_tweak1(const wsjtx_complex_f *ca, int n,
    float f0, wsjtx_complex_f *cb)
{
    double twopi = 8.0 * atan(1.0);
    float dphi = (float)(twopi * (double)f0 / 12000.0);
    float stepc = cosf(dphi);
    float steps = sinf(dphi);
    double wr = 1.0, wi = 0.0;
    int i;

    for (i = 0; i < n; i++) {
        double tr = wr * (double)stepc - wi * (double)steps;
        float w4re, w4im;

        wi = wr * (double)steps + wi * (double)stepc;
        wr = tr;
        w4re = (float)wr;
        w4im = (float)wi;
        cb[i].re = w4re * ca[i].re - w4im * ca[i].im;
        cb[i].im = w4re * ca[i].im + w4im * ca[i].re;
    }
}

static void msk_freq_search(wsjtx_msk144sync_t *s,
    const wsjtx_complex_f *cdat, float fc, int if1, int if2,
    float delf, int nframes, const int *navmask, float *xmax,
    float *bestf, wsjtx_complex_f *cs, float *xccs)
{
    int navg = 0;
    int n = nframes * WSJTX_MSK144SYNC_NSPM;
    float fac;
    int ifr, i, j, ish;

    for (i = 0; i < nframes; i++)
        navg += navmask[i];
    fac = 1.0f / (48.0f * sqrtf((float)navg));
    for (ifr = if1; ifr <= if2; ifr++) {
        float ferr = (float)ifr * delf;
        float xb = 0.0f;

        msk_tweak1(cdat, n, -(fc + ferr), s->cdat2);
        for (j = 0; j < WSJTX_MSK144SYNC_NSPM; j++) {
            s->c[j].re = 0.0f;
            s->c[j].im = 0.0f;
        }
        for (i = 0; i < nframes; i++) {
            if (navmask[i] != 1)
                continue;
            for (j = 0; j < WSJTX_MSK144SYNC_NSPM; j++) {
                s->c[j].re +=
                    s->cdat2[i * WSJTX_MSK144SYNC_NSPM + j].re;
                s->c[j].im +=
                    s->cdat2[i * WSJTX_MSK144SYNC_NSPM + j].im;
            }
        }
        memcpy(s->ct2, s->c, (size_t)WSJTX_MSK144SYNC_NSPM *
            sizeof(wsjtx_complex_f));
        memcpy(s->ct2 + WSJTX_MSK144SYNC_NSPM, s->c,
            (size_t)WSJTX_MSK144SYNC_NSPM *
            sizeof(wsjtx_complex_f));
        for (ish = 0; ish < WSJTX_MSK144SYNC_NSPM; ish++) {
            float sumre = 0.0f, sumim = 0.0f;

            for (j = 0; j < 42; j++) {
                float are = s->ct2[ish + j].re +
                    s->ct2[336 + ish + j].re;
                float aim = s->ct2[ish + j].im +
                    s->ct2[336 + ish + j].im;

                sumre += are * s->cb[j].re + aim * s->cb[j].im;
                sumim += are * s->cb[j].im - aim * s->cb[j].re;
            }
            s->cc[ish].re = sumre;
            s->cc[ish].im = sumim;
            s->xcc[ish] = wsjtx_cabs(s->cc[ish]);
            if (s->xcc[ish] > xb)
                xb = s->xcc[ish];
        }
        xb *= fac;
        if (xb > *xmax) {
            *xmax = xb;
            *bestf = ferr;
            memcpy(cs, s->c,
                (size_t)WSJTX_MSK144SYNC_NSPM *
                sizeof(wsjtx_complex_f));
            /* The caller hands the search the second
             * element of a zero-based column, so the
             * stored curve sits one slot up: slot zero
             * keeps whatever was there (zeros here)
             * and the last value falls off the end. */
            xccs[0] = 0.0f;
            memcpy(xccs + 1, s->xcc,
                (size_t)(WSJTX_MSK144SYNC_NSPM - 1) *
                sizeof(float));
        }
    }
}

void wsjtx_msk144sync_search(wsjtx_msk144sync_t *s,
    const wsjtx_complex_f *cdat, int nframes, int ntol,
    float delf, const int *navmask, int npeaks, float fc,
    float *fest, int *npklocs, int *nsuccess, float *xmax,
    wsjtx_complex_f *c)
{
    int nrange = (int)roundf((float)ntol / delf);
    float xm = 0.0f, bf = 0.0f;
    float *xcc = s->xcco;
    int ipk, i;

    for (i = 0; i < WSJTX_MSK144SYNC_NSPM; i++) {
        xcc[i] = 0.0f;
        c[i].re = 0.0f;
        c[i].im = 0.0f;
    }
    msk_freq_search(s, cdat, fc, -nrange, nrange, delf,
        nframes, navmask, &xm, &bf, c, xcc);
    *xmax = xm;
    *fest = fc + bf;
    for (ipk = 0; ipk < npeaks; ipk++) {
        int ic = 0;

        for (i = 1; i < WSJTX_MSK144SYNC_NSPM; i++) {
            if (xcc[i] > xcc[ic])
                ic = i;
        }
        npklocs[ipk] = ic + 1;
        for (i = ic + 1 - 7; i <= ic + 1 + 7; i++) {
            if (i >= 0 && i < WSJTX_MSK144SYNC_NSPM)
                xcc[i] = 0.0f;
        }
    }
    *nsuccess = (*xmax >= 1.3f) ? 1 : 0;
}
