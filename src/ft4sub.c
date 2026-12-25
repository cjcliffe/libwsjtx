/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/fft.h>
#include <wsjtx/ft4sub.h>

#define FT4SUB_NFRAME ((103 + 2) * 576)
#define FT4SUB_NFFT WSJTX_FT4SUB_NMAX
#define FT4SUB_NFILT 1400
#define FT4SUB_NSYM 103
#define FT4SUB_NSPS 576

struct wsjtx_ft4sub {
    wsjtx_fft_cc_t *cc;
    wsjtx_complex_f *cref;
    wsjtx_complex_f *camp;
    wsjtx_complex_f *cfilt;
    wsjtx_complex_f *cw;
    wsjtx_complex_f *ctmp;
    float *pulse;
    float *dphi;
    float twopi;
    float dt;
};

static float ft4sub_gfsk(float b, float t)
{
    float pi = 4.0f * atanf(1.0f);
    float c = pi * sqrtf(2.0f / logf(2.0f));

    return 0.5f * (erff(c * b * (t + 0.5f)) - erff(c * b * (t - 0.5f)));
}

static void ft4sub_gen(wsjtx_ft4sub_t *s, const int itone[103],
    float f0)
{
    float dphi_peak = s->twopi / (float)FT4SUB_NSPS;
    float phi = 0.0f;
    int i, j, k;

    memset(s->dphi, 0, (size_t)FT4SUB_NFRAME * sizeof(float));
    for (j = 0; j < FT4SUB_NSYM; j++) {
        int ib = j * FT4SUB_NSPS;

        for (k = 0; k < 3 * FT4SUB_NSPS; k++)
            s->dphi[ib + k] += dphi_peak * s->pulse[k] *
                (float)itone[j];
    }
    for (i = 0; i < FT4SUB_NFRAME; i++)
        s->dphi[i] += s->twopi * f0 * s->dt;
    for (k = 0; k < FT4SUB_NFRAME; k++) {
        s->cref[k].re = cosf(phi);
        s->cref[k].im = sinf(phi);
        phi = fmodf(phi + s->dphi[k], s->twopi);
    }
    for (i = 0; i < FT4SUB_NSPS; i++) {
        float up = (1.0f - cosf(s->twopi * (float)i /
            (2.0f * (float)FT4SUB_NSPS))) / 2.0f;
        float down = (1.0f + cosf(s->twopi * (float)i /
            (2.0f * (float)FT4SUB_NSPS))) / 2.0f;
        int k1 = (FT4SUB_NSYM + 1) * FT4SUB_NSPS;

        s->cref[i] = wsjtx_cscale(s->cref[i], up);
        s->cref[k1 + i] = wsjtx_cscale(s->cref[k1 + i], down);
    }
}

wsjtx_ft4sub_t *wsjtx_ft4sub_alloc(void)
{
    wsjtx_ft4sub_t *s =
        (wsjtx_ft4sub_t *)calloc(1, sizeof(*s));
    int i;

    if (s == NULL)
        return NULL;
    s->cc = wsjtx_fft_cc_alloc(FT4SUB_NFFT);
    s->cref = (wsjtx_complex_f *)malloc(
        FT4SUB_NFRAME * sizeof(*s->cref));
    s->camp = (wsjtx_complex_f *)malloc(
        FT4SUB_NFFT * sizeof(*s->camp));
    s->cfilt = (wsjtx_complex_f *)malloc(
        FT4SUB_NFFT * sizeof(*s->cfilt));
    s->cw = (wsjtx_complex_f *)malloc(
        FT4SUB_NFFT * sizeof(*s->cw));
    s->ctmp = (wsjtx_complex_f *)malloc(
        FT4SUB_NFFT * sizeof(*s->ctmp));
    s->pulse = (float *)malloc(
        3 * FT4SUB_NSPS * sizeof(*s->pulse));
    s->dphi = (float *)malloc(
        (size_t)FT4SUB_NFRAME * sizeof(*s->dphi));
    if (s->cc == NULL || s->cref == NULL ||
        s->camp == NULL || s->cfilt == NULL ||
        s->cw == NULL || s->ctmp == NULL ||
        s->pulse == NULL || s->dphi == NULL) {
        wsjtx_ft4sub_free(s);
        return NULL;
    }
    s->twopi = 8.0f * atanf(1.0f);
    s->dt = 1.0f / 12000.0f;
    for (i = 0; i < 3 * FT4SUB_NSPS; i++) {
        float tt = ((float)(i + 1) - 1.5f * (float)FT4SUB_NSPS) /
            (float)FT4SUB_NSPS;

        s->pulse[i] = ft4sub_gfsk(1.0f, tt);
    }
    {
        float pi = 4.0f * atanf(1.0f);
        float fac = 1.0f / (float)FT4SUB_NFFT;
        float sumw = 0.0f;
        float w[FT4SUB_NFILT + 1];
        int j;

        for (j = -FT4SUB_NFILT / 2; j <= FT4SUB_NFILT / 2; j++) {
            float c = cosf(pi * (float)j / (float)FT4SUB_NFILT);

            w[j + FT4SUB_NFILT / 2] = c * c;
            sumw += c * c;
        }
        memset(s->cw, 0, FT4SUB_NFFT * sizeof(*s->cw));
        for (i = 0; i <= FT4SUB_NFILT; i++) {
            int at = (i + FT4SUB_NFFT - (FT4SUB_NFILT / 2 + 1)) %
                FT4SUB_NFFT;

            s->cw[at].re = w[i] / sumw;
        }
        wsjtx_fft_cc_forward(s->cc, s->cw, s->ctmp);
        for (i = 0; i < FT4SUB_NFFT; i++)
            s->cw[i] = wsjtx_cscale(s->ctmp[i], fac);
    }
    return s;
}

void wsjtx_ft4sub_free(wsjtx_ft4sub_t *s)
{
    if (s == NULL)
        return;
    wsjtx_fft_cc_free(s->cc);
    free(s->cref);
    free(s->camp);
    free(s->cfilt);
    free(s->cw);
    free(s->ctmp);
    free(s->pulse);
    free(s->dphi);
    free(s);
}

void wsjtx_ft4sub_subtract(wsjtx_ft4sub_t *s, float *dd0,
    const int itone[103], float f0, float dt)
{
    int nstart = (int)(dt * 12000.0f + 1.0f - 576.0f);
    int i, j;

    ft4sub_gen(s, itone, f0);
    memset(s->camp, 0, FT4SUB_NFFT * sizeof(*s->camp));
    for (i = 0; i < FT4SUB_NFRAME; i++) {
        j = nstart - 1 + i;
        if (j >= 0 && j < FT4SUB_NFFT) {
            wsjtx_complex_f r = wsjtx_cconj(s->cref[i]);

            s->camp[i].re = dd0[j] * r.re;
            s->camp[i].im = dd0[j] * r.im;
        }
    }
    memcpy(s->cfilt, s->camp, FT4SUB_NFRAME * sizeof(*s->cfilt));
    memset(s->cfilt + FT4SUB_NFRAME, 0,
        (FT4SUB_NFFT - FT4SUB_NFRAME) * sizeof(*s->cfilt));
    wsjtx_fft_cc_forward(s->cc, s->cfilt, s->ctmp);
    for (i = 0; i < FT4SUB_NFFT; i++)
        s->ctmp[i] = wsjtx_cmul(s->ctmp[i], s->cw[i]);
    wsjtx_fft_cc_backward(s->cc, s->ctmp, s->cfilt);
    for (i = 0; i < FT4SUB_NFRAME; i++) {
        j = nstart - 1 + i;
        if (j >= 0 && j < FT4SUB_NFFT) {
            wsjtx_complex_f z =
                wsjtx_cmul(s->cfilt[i], s->cref[i]);

            dd0[j] -= 2.0f * z.re;
        }
    }
}
