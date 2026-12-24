/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/fft.h>
#include <wsjtx/jt65sub.h>

#define SUB_NSYM 126
#define SUB_NS 4458
#define SUB_NREF (SUB_NSYM * SUB_NS)
#define SUB_NFFT 564480
#define SUB_NFILT 1600

struct wsjtx_jt65sub {
    wsjtx_fft_cc_t *plan;
    wsjtx_complex_f *cref;
    wsjtx_complex_f *camp;
    wsjtx_complex_f *cw;
    wsjtx_complex_f *fa;
    wsjtx_complex_f *fb;
};

wsjtx_jt65sub_t *wsjtx_jt65sub_alloc(void)
{
    wsjtx_jt65sub_t *s = (wsjtx_jt65sub_t *)calloc(1, sizeof(*s));
    float pi, sum;
    int j;

    if (s == NULL)
        return NULL;
    s->plan = wsjtx_fft_cc_alloc(SUB_NFFT);
    s->cref = (wsjtx_complex_f *)malloc(
        SUB_NREF * sizeof(wsjtx_complex_f));
    s->camp = (wsjtx_complex_f *)malloc(
        SUB_NREF * sizeof(wsjtx_complex_f));
    s->cw = (wsjtx_complex_f *)malloc(
        SUB_NFFT * sizeof(wsjtx_complex_f));
    s->fa = (wsjtx_complex_f *)malloc(
        SUB_NFFT * sizeof(wsjtx_complex_f));
    s->fb = (wsjtx_complex_f *)malloc(
        SUB_NFFT * sizeof(wsjtx_complex_f));
    if (s->plan == NULL || s->cref == NULL || s->camp == NULL ||
        s->cw == NULL || s->fa == NULL || s->fb == NULL) {
        wsjtx_jt65sub_free(s);
        return NULL;
    }
    pi = 4.0f * atanf(1.0f);
    sum = 0.0f;
    memset(s->fa, 0, SUB_NFFT * sizeof(wsjtx_complex_f));
    for (j = -SUB_NFILT / 2; j <= SUB_NFILT / 2; j++) {
        float w = cosf(pi * (float)j / (float)SUB_NFILT);

        w *= w;
        sum += w;
        s->fa[(j + SUB_NFFT) % SUB_NFFT].re = w;
    }
    for (j = 0; j < SUB_NFFT; j++)
        s->fa[j].re /= sum;
    wsjtx_fft_cc_forward(s->plan, s->fa, s->cw);
    return s;
}

void wsjtx_jt65sub_free(wsjtx_jt65sub_t *s)
{
    if (s == NULL)
        return;
    wsjtx_fft_cc_free(s->plan);
    free(s->fb);
    free(s->fa);
    free(s->cw);
    free(s->camp);
    free(s->cref);
    free(s);
}

void wsjtx_jt65sub_subtract(wsjtx_jt65sub_t *s, float *dd, int npts,
    float f0, float dt, const int *mdat, const int *chansym)
{
    int tone[SUB_NSYM];
    float pi = 4.0f * atanf(1.0f);
    float fac = 1.0f / (float)SUB_NFFT;
    double phi = 0.0;
    int nstart = (int)(dt * 12000.0f + 1.0f);
    int ind = 0;
    int i, k;

    for (k = 0; k < SUB_NSYM; k++)
        tone[k] = 0;
    for (k = 0; k < 63; k++)
        tone[mdat[k] - 1] = chansym[k] + 2;
    for (k = 0; k < SUB_NSYM; k++) {
        double dphi;
        float omega;

        if (tone[k] == 0) {
            omega = 2.0f * pi * f0;
        } else {
            double t = (double)f0 + 2.6917 * (double)tone[k];

            omega = (float)((double)(2.0f * pi) * t);
        }
        dphi = (double)omega / 12000.0;
        for (i = 0; i < SUB_NS; i++) {
            int id = nstart - 1 + ind;

            s->cref[ind].re = (float)cos(phi);
            s->cref[ind].im = (float)sin(phi);
            phi = fmod(phi + dphi, (double)(2.0f * pi));
            if (id >= 0 && id < npts) {
                s->camp[ind].re = dd[id] * s->cref[ind].re;
                s->camp[ind].im = -dd[id] * s->cref[ind].im;
            } else {
                s->camp[ind].re = 0.0f;
                s->camp[ind].im = 0.0f;
            }
            ind++;
        }
    }
    memcpy(s->fa, s->camp, SUB_NREF * sizeof(wsjtx_complex_f));
    memset(s->fa + SUB_NREF, 0,
        (SUB_NFFT - SUB_NREF) * sizeof(wsjtx_complex_f));
    wsjtx_fft_cc_forward(s->plan, s->fa, s->fb);
    for (i = 0; i < SUB_NFFT; i++) {
        float ar = fac * s->fb[i].re;
        float ai = fac * s->fb[i].im;
        float br = s->cw[i].re;
        float bi = s->cw[i].im;

        s->fb[i].re = ar * br - ai * bi;
        s->fb[i].im = ar * bi + ai * br;
    }
    wsjtx_fft_cc_backward(s->plan, s->fb, s->fa);
    for (i = 0; i < SUB_NREF; i++) {
        int j = nstart - 1 + i;

        if (j >= 0 && j < npts) {
            float v = s->fa[i].re * s->cref[i].re -
                s->fa[i].im * s->cref[i].im;

            dd[j] -= 2.0f * v;
        }
    }
}
