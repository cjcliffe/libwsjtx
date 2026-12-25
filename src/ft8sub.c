/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/fft.h>
#include <wsjtx/ft8sub.h>

#define FT8SUB_NFRAME (1920 * 79)
#define FT8SUB_NFFT WSJTX_FT8SUB_NMAX
#define FT8SUB_NFILT 4000
#define FT8SUB_NSYM 79
#define FT8SUB_NSPS 1920
#define FT8SUB_NTAB 65536

struct wsjtx_ft8sub {
    wsjtx_fft_cc_t *cc;
    wsjtx_fft_t *r2c;
    wsjtx_complex_f *cref;
    wsjtx_complex_f *camp;
    wsjtx_complex_f *cfilt;
    wsjtx_complex_f *cw;
    wsjtx_complex_f *ctmp;
    wsjtx_complex_f *ctab;
    wsjtx_complex_f *cx;
    float *ddwork;
    float *x;
    float *endcorr;
    float *pulse;
    float *dphi;
    float twopi;
    float dt;
    float fchk0;
    float last_dx;
    int last_i2;
};

static float ft8sub_gfsk(float b, float t)
{
    float pi = 4.0f * atanf(1.0f);
    float c = pi * sqrtf(2.0f / logf(2.0f));

    return 0.5f * (erff(c * b * (t + 0.5f)) - erff(c * b * (t - 0.5f)));
}

static void ft8sub_gen(wsjtx_ft8sub_t *s, const int itone[79],
    float f0, wsjtx_complex_f *cwave, float *wave, int icmplx)
{
    int nsym = FT8SUB_NSYM, nsps = FT8SUB_NSPS;
    float bt = 2.0f, fsample = 12000.0f;
    int nwave = FT8SUB_NFRAME;
    float fchk = (float)(nsym + nsps) + bt + fsample;
    float dphi_peak, phi;
    int i, j, k, nramp, k1;

    if (fchk != s->fchk0) {
        s->twopi = 8.0f * atanf(1.0f);
        s->dt = 1.0f / fsample;
        for (i = 0; i < 3 * nsps; i++) {
            float tt = ((float)(i + 1) - 1.5f * (float)nsps) /
                (float)nsps;

            s->pulse[i] = ft8sub_gfsk(bt, tt);
        }
        for (i = 0; i < FT8SUB_NTAB; i++) {
            float p = (float)i * s->twopi / (float)FT8SUB_NTAB;

            s->ctab[i].re = cosf(p);
            s->ctab[i].im = sinf(p);
        }
        s->fchk0 = fchk;
    }
    dphi_peak = s->twopi * 1.0f / (float)nsps;
    memset(s->dphi, 0, (size_t)((nsym + 2) * nsps) * sizeof(float));
    for (j = 0; j < nsym; j++) {
        int ib = j * nsps;

        for (k = 0; k < 3 * nsps; k++)
            s->dphi[ib + k] += dphi_peak * s->pulse[k] *
                (float)itone[j];
    }
    for (k = 0; k < 2 * nsps; k++)
        s->dphi[k] += dphi_peak * (float)itone[0] * s->pulse[nsps + k];
    for (k = 0; k < 2 * nsps; k++)
        s->dphi[nsym * nsps + k] += dphi_peak *
            (float)itone[nsym - 1] * s->pulse[k];
    for (i = 0; i < (nsym + 2) * nsps; i++)
        s->dphi[i] += s->twopi * f0 * s->dt;
    phi = 0.0f;
    for (j = nsps, k = 0; j < nsps + nwave; j++, k++) {
        if (icmplx == 0) {
            wave[k] = sinf(phi);
        } else {
            int ci = (int)(phi * (float)FT8SUB_NTAB / s->twopi);

            cwave[k] = s->ctab[ci];
        }
        phi = fmodf(phi + s->dphi[j], s->twopi);
    }
    nramp = (int)roundf((float)nsps / 8.0f);
    k1 = nsym * nsps - nramp;
    for (i = 0; i < nramp; i++) {
        float up = (1.0f - cosf(s->twopi * (float)i /
            (2.0f * (float)nramp))) / 2.0f;
        float down = (1.0f + cosf(s->twopi * (float)i /
            (2.0f * (float)nramp))) / 2.0f;

        if (icmplx == 0) {
            wave[i] *= up;
            wave[k1 + i] *= down;
        } else {
            cwave[i] = wsjtx_cscale(cwave[i], up);
            cwave[k1 + i] = wsjtx_cscale(cwave[k1 + i], down);
        }
    }
}

wsjtx_ft8sub_t *wsjtx_ft8sub_alloc(void)
{
    wsjtx_ft8sub_t *s =
        (wsjtx_ft8sub_t *)calloc(1, sizeof(*s));

    if (s == NULL)
        return NULL;
    s->cc = wsjtx_fft_cc_alloc(FT8SUB_NFFT);
    s->r2c = wsjtx_fft_alloc(FT8SUB_NFFT);
    s->cref = (wsjtx_complex_f *)malloc(
        FT8SUB_NFRAME * sizeof(*s->cref));
    s->camp = (wsjtx_complex_f *)malloc(
        FT8SUB_NFFT * sizeof(*s->camp));
    s->cfilt = (wsjtx_complex_f *)malloc(
        FT8SUB_NFFT * sizeof(*s->cfilt));
    s->cw = (wsjtx_complex_f *)malloc(
        FT8SUB_NFFT * sizeof(*s->cw));
    s->ctmp = (wsjtx_complex_f *)malloc(
        FT8SUB_NFFT * sizeof(*s->ctmp));
    s->ctab = (wsjtx_complex_f *)malloc(
        FT8SUB_NTAB * sizeof(*s->ctab));
    s->cx = (wsjtx_complex_f *)malloc(
        (FT8SUB_NFFT / 2 + 1) * sizeof(*s->cx));
    s->ddwork =
        (float *)malloc(FT8SUB_NFFT * sizeof(*s->ddwork));
    s->x = (float *)malloc((FT8SUB_NFFT + 2) * sizeof(*s->x));
    s->endcorr =
        (float *)malloc((FT8SUB_NFILT / 2 + 1) * sizeof(*s->endcorr));
    s->pulse =
        (float *)malloc(3 * FT8SUB_NSPS * sizeof(*s->pulse));
    s->dphi = (float *)malloc(
        (FT8SUB_NSYM + 2) * FT8SUB_NSPS * sizeof(*s->dphi));
    if (s->cc == NULL || s->r2c == NULL || s->cref == NULL ||
        s->camp == NULL || s->cfilt == NULL || s->cw == NULL ||
        s->ctmp == NULL || s->ctab == NULL || s->cx == NULL ||
        s->ddwork == NULL || s->x == NULL || s->endcorr == NULL ||
        s->pulse == NULL || s->dphi == NULL) {
        wsjtx_ft8sub_free(s);
        return NULL;
    }
    {
        float pi = 4.0f * atanf(1.0f);
        float fac = 1.0f / (float)FT8SUB_NFFT;
        float sumw = 0.0f;
        float w[FT8SUB_NFILT + 1];
        int i, j;

        for (j = -FT8SUB_NFILT / 2; j <= FT8SUB_NFILT / 2; j++) {
            float c = cosf(pi * (float)j / (float)FT8SUB_NFILT);

            w[j + FT8SUB_NFILT / 2] = c * c;
            sumw += c * c;
        }
        memset(s->cw, 0, FT8SUB_NFFT * sizeof(*s->cw));
        for (i = 0; i <= FT8SUB_NFILT; i++) {
            int at = (i + FT8SUB_NFFT - (FT8SUB_NFILT / 2 + 1)) %
                FT8SUB_NFFT;

            s->cw[at].re = w[i] / sumw;
        }
        wsjtx_fft_cc_forward(s->cc, s->cw, s->ctmp);
        for (i = 0; i < FT8SUB_NFFT; i++)
            s->cw[i] = wsjtx_cscale(s->ctmp[i], fac);
        for (j = 0; j <= FT8SUB_NFILT / 2; j++) {
            float acc = 0.0f;
            int k;

            for (k = j + FT8SUB_NFILT / 2; k <= FT8SUB_NFILT; k++)
                acc += w[k];
            s->endcorr[j] = 1.0f / (1.0f - acc / sumw);
        }
    }
    return s;
}

void wsjtx_ft8sub_free(wsjtx_ft8sub_t *s)
{
    if (s == NULL)
        return;
    wsjtx_fft_cc_free(s->cc);
    wsjtx_fft_free(s->r2c);
    free(s->cref);
    free(s->camp);
    free(s->cfilt);
    free(s->cw);
    free(s->ctmp);
    free(s->ctab);
    free(s->cx);
    free(s->ddwork);
    free(s->x);
    free(s->endcorr);
    free(s->pulse);
    free(s->dphi);
    free(s);
}

static float ft8sub_sqf(wsjtx_ft8sub_t *s, const float *dd0,
    float f0, float dt, int idt, int measure)
{
    int nstart = (int)(dt * 12000.0f + 1.0f + (float)idt);
    float sqq = 0.0f;
    int i, j;

    memset(s->camp, 0, FT8SUB_NFFT * sizeof(*s->camp));
    memcpy(s->ddwork, dd0, FT8SUB_NFFT * sizeof(*s->ddwork));
    for (i = 1; i <= FT8SUB_NFRAME; i++) {
        j = nstart - 1 + i;
        if (j >= 1 && j <= FT8SUB_NFFT) {
            wsjtx_complex_f r =
                wsjtx_cconj(s->cref[i - 1]);

            s->camp[i - 1].re = s->ddwork[j - 1] * r.re;
            s->camp[i - 1].im = s->ddwork[j - 1] * r.im;
        }
    }
    memcpy(s->cfilt, s->camp, FT8SUB_NFRAME * sizeof(*s->cfilt));
    memset(s->cfilt + FT8SUB_NFRAME, 0,
        (FT8SUB_NFFT - FT8SUB_NFRAME) * sizeof(*s->cfilt));
    wsjtx_fft_cc_forward(s->cc, s->cfilt, s->ctmp);
    for (i = 0; i < FT8SUB_NFFT; i++)
        s->ctmp[i] = wsjtx_cmul(s->ctmp[i], s->cw[i]);
    wsjtx_fft_cc_backward(s->cc, s->ctmp, s->cfilt);
    for (i = 0; i <= FT8SUB_NFILT / 2; i++)
        s->cfilt[i] = wsjtx_cscale(s->cfilt[i], s->endcorr[i]);
    for (i = 0; i <= FT8SUB_NFILT / 2; i++)
        s->cfilt[FT8SUB_NFRAME - 1 - i] =
            wsjtx_cscale(s->cfilt[FT8SUB_NFRAME - 1 - i],
                s->endcorr[i]);
    memset(s->x, 0, (FT8SUB_NFFT + 2) * sizeof(*s->x));
    for (i = 1; i <= FT8SUB_NFRAME; i++) {
        j = nstart + i - 1;
        if (j >= 1 && j <= FT8SUB_NFFT) {
            wsjtx_complex_f z =
                wsjtx_cmul(s->cfilt[i - 1], s->cref[i - 1]);

            s->ddwork[j - 1] -= 2.0f * z.re;
            s->x[i - 1] = s->ddwork[j - 1];
        }
    }
    if (measure) {
        float df = 12000.0f / (float)FT8SUB_NFFT;
        int ia = (int)((f0 - 1.5f * 6.25f) / df);
        int ib = (int)((f0 + 8.5f * 6.25f) / df);

        wsjtx_fft_forward(s->r2c, s->x, s->cx);
        for (i = ia; i <= ib; i++)
            sqq += s->cx[i].re * s->cx[i].re +
                s->cx[i].im * s->cx[i].im;
    }
    return sqq;
}

void wsjtx_ft8sub_subtract(wsjtx_ft8sub_t *s, float *dd0,
    const int itone[79], float f0, float dt, int refine)
{
    s->last_dx = 0.0f;
    s->last_i2 = 0;
    ft8sub_gen(s, itone, f0, s->cref, NULL, 1);
    if (refine) {
        float sqa = ft8sub_sqf(s, dd0, f0, dt, -90, 1);
        float sqb = ft8sub_sqf(s, dd0, f0, dt, 90, 1);
        float sq0 = ft8sub_sqf(s, dd0, f0, dt, 0, 1);
        float b = (sqb - sqa) / 2.0f;
        float c = (sqb + sqa - 2.0f * sq0) / 2.0f;
        float dx = -b / (2.0f * c);

        s->last_dx = dx;
        if (fabsf(dx) > 1.0f)
            return;
        s->last_i2 = (int)roundf(90.0f * dx);
        ft8sub_sqf(s, dd0, f0, dt, s->last_i2, 0);
    } else {
        ft8sub_sqf(s, dd0, f0, dt, 0, 0);
    }
    memcpy(dd0, s->ddwork, FT8SUB_NFFT * sizeof(*s->ddwork));
}

void wsjtx_ft8sub_last_peak(const wsjtx_ft8sub_t *s, float *dx,
    int *i2)
{
    *dx = s->last_dx;
    *i2 = s->last_i2;
}
