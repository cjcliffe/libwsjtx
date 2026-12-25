/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/fft.h>
#include <wsjtx/ft8code.h>
#include <wsjtx/ft8decode.h>
#include <wsjtx/ft8demod.h>
#include <wsjtx/ft8sub.h>
#include <wsjtx/jt77code.h>

#define FT8D_NMAX 180000
#define FT8D_NN 79
#define FT8D_NDOWN 60
#define FT8D_DS_NFFT1 192000
#define FT8D_DS_NCX 96001
#define FT8D_DS_NFFT2 3200
#define FT8D_CD 3200
#define FT8D_NP2 2812

static const int8_t ft8_mcq0[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 1, 0, 0
};
static const int8_t ft8_mcqru0[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 1,
    1, 1, 0, 0, 1, 1, 0, 0
};
static const int8_t ft8_mcqfd0[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 1,
    0, 0, 1, 0, 0, 0, 1, 0
};
static const int8_t ft8_mcqtest0[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 1, 0, 1, 0, 1, 1,
    1, 1, 1, 1, 0, 0, 1, 0
};
static const int8_t ft8_mcqww0[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0,
    1, 1, 0, 1, 1, 1, 1, 0
};
static const int8_t ft8_mrrr0[19] = {
    0, 1, 1, 1, 1, 1, 1, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 0, 1
};
static const int8_t ft8_m730[19] = {
    0, 1, 1, 1, 1, 1, 1, 0, 1, 0, 0, 1, 0, 1, 0, 0, 0, 0, 1
};
static const int8_t ft8_mrr730[19] = {
    0, 1, 1, 1, 1, 1, 1, 0, 0, 1, 1, 1, 0, 1, 0, 1, 0, 0, 1
};
static const int ft8_nappasses[6] = { 2, 2, 2, 4, 4, 3 };
static const int ft8_naptypes[6][4] = {
    { 1, 2, 0, 0 },
    { 2, 3, 0, 0 },
    { 2, 3, 0, 0 },
    { 3, 4, 5, 6 },
    { 3, 4, 5, 6 },
    { 3, 1, 2, 0 }
};
static const int ft8_graymap[8] = { 0, 1, 3, 2, 5, 6, 4, 7 };
static const int ft8_icos7[7] = { 3, 1, 4, 0, 6, 5, 2 };

struct wsjtx_ft8demod {
    wsjtx_ft8decode_t *dec;
    wsjtx_ft8code_t *code;
    wsjtx_jt77code_t *jc;
    wsjtx_ft8sub_t *sub;
    wsjtx_fft_t *plan192k;
    wsjtx_fft_cc_t *plan3200;
    wsjtx_fft_cc_t *plan32;
    int ds_have;
    float ds_x[FT8D_DS_NFFT1];
    wsjtx_complex_f ds_cx[FT8D_DS_NCX];
    float taper[101];
    wsjtx_complex_f csync[7][32];
    uint8_t one[512][9];
    int8_t mcq[29];
    int8_t mcqru[29];
    int8_t mcqfd[29];
    int8_t mcqtest[29];
    int8_t mcqww[29];
    int8_t mrrr[19];
    int8_t m73[19];
    int8_t mrr73[19];
    wsjtx_complex_f c1[FT8D_CD];
    wsjtx_complex_f c1tmp[FT8D_CD];
    wsjtx_complex_f cd0[FT8D_CD];
    wsjtx_complex_f ctwk[32];
    wsjtx_complex_f csymb[32];
    wsjtx_complex_f csymb_tmp[32];
    wsjtx_complex_f cs[8][FT8D_NN];
    float s8[8][FT8D_NN];
    float s2[512];
    float bmeta[174];
    float bmetb[174];
    float bmetc[174];
    float bmetd[174];
    float llra[174];
    float llrb[174];
    float llrc[174];
    float llrd[174];
    float llrz[174];
    signed char apmask[174];
    int ibest;
    float delfbest;
    int is1;
    int is2;
    int is3;
    int nsync;
    int npasses;
    float snr_xsig;
    float snr_xnoi;
    float snr_a;
    float snr_b;
    int nhist;
    wsjtx_ft8demod_pass_t hist[8];
};

wsjtx_ft8demod_t *wsjtx_ft8demod_alloc(void)
{
    wsjtx_ft8demod_t *d;
    float pi;
    int i, j;

    d = calloc(1, sizeof(*d));
    if (!d)
        return NULL;
    d->dec = wsjtx_ft8decode_alloc();
    d->code = wsjtx_ft8code_alloc();
    d->jc = wsjtx_jt77code_alloc();
    d->sub = wsjtx_ft8sub_alloc();
    d->plan192k = wsjtx_fft_alloc(FT8D_DS_NFFT1);
    d->plan3200 = wsjtx_fft_cc_alloc(FT8D_DS_NFFT2);
    d->plan32 = wsjtx_fft_cc_alloc(32);
    if (!d->dec || !d->code || !d->jc || !d->sub ||
        !d->plan192k || !d->plan3200 || !d->plan32) {
        wsjtx_ft8demod_free(d);
        return NULL;
    }
    pi = 4.0f * atanf(1.0f);
    for (i = 0; i <= 100; i++)
        d->taper[i] = 0.5f * (1.0f + cosf((float)i * pi / 100.0f));
    for (i = 0; i < 7; i++) {
        float twopi = 8.0f * atanf(1.0f);
        float phi = 0.0f;
        float dphi = twopi * (float)ft8_icos7[i] / 32.0f;

        for (j = 0; j < 32; j++) {
            d->csync[i][j].re = cosf(phi);
            d->csync[i][j].im = sinf(phi);
            phi = fmodf(phi + dphi, twopi);
        }
    }
    for (i = 0; i < 512; i++) {
        for (j = 0; j < 9; j++)
            d->one[i][j] = (i & (1 << j)) != 0;
    }
    for (i = 0; i < 29; i++) {
        d->mcq[i] = (int8_t)(2 * ft8_mcq0[i] - 1);
        d->mcqru[i] = (int8_t)(2 * ft8_mcqru0[i] - 1);
        d->mcqfd[i] = (int8_t)(2 * ft8_mcqfd0[i] - 1);
        d->mcqtest[i] = (int8_t)(2 * ft8_mcqtest0[i] - 1);
        d->mcqww[i] = (int8_t)(2 * ft8_mcqww0[i] - 1);
    }
    for (i = 0; i < 19; i++) {
        d->mrrr[i] = (int8_t)(2 * ft8_mrrr0[i] - 1);
        d->m73[i] = (int8_t)(2 * ft8_m730[i] - 1);
        d->mrr73[i] = (int8_t)(2 * ft8_mrr730[i] - 1);
    }
    return d;
}

void wsjtx_ft8demod_free(wsjtx_ft8demod_t *d)
{
    if (!d)
        return;
    wsjtx_fft_free(d->plan192k);
    wsjtx_fft_cc_free(d->plan3200);
    wsjtx_fft_cc_free(d->plan32);
    wsjtx_ft8decode_free(d->dec);
    wsjtx_ft8code_free(d->code);
    wsjtx_jt77code_free(d->jc);
    wsjtx_ft8sub_free(d->sub);
    free(d);
}

wsjtx_jt77code_t *wsjtx_ft8demod_jc(wsjtx_ft8demod_t *d)
{
    return d ? d->jc : NULL;
}

/* Downconvert to complex data sampled at 200 Hz. Mirrors
 * ft8_downsample, caching the long spectrum while the
 * input is unchanged. */
static void ft8_downsample(wsjtx_ft8demod_t *d,
    const float *dd, int newdat, float f0)
{
    float df, baud, ft, fb;
    int i0, it, ib, k, i;

    if (newdat || !d->ds_have) {
        for (i = 0; i < FT8D_NMAX; i++)
            d->ds_x[i] = dd[i];
        for (i = FT8D_NMAX; i < FT8D_DS_NFFT1; i++)
            d->ds_x[i] = 0.0f;
        wsjtx_fft_forward(d->plan192k, d->ds_x, d->ds_cx);
        d->ds_have = 1;
    }
    df = 12000.0f / (float)FT8D_DS_NFFT1;
    baud = 12000.0f / 1920.0f;
    i0 = (int)roundf(f0 / df);
    ft = f0 + 8.5f * baud;
    it = (int)roundf(ft / df);
    if (it > FT8D_DS_NFFT1 / 2)
        it = FT8D_DS_NFFT1 / 2;
    fb = f0 - 1.5f * baud;
    ib = (int)roundf(fb / df);
    if (ib < 1)
        ib = 1;
    k = 0;
    for (i = 0; i < FT8D_CD; i++) {
        d->c1[i].re = 0.0f;
        d->c1[i].im = 0.0f;
    }
    for (i = ib; i <= it; i++) {
        d->c1[k] = d->ds_cx[i];
        k++;
    }
    if (k < 102) {
        for (i = 0; i < FT8D_CD; i++) {
            d->cd0[i].re = 0.0f;
            d->cd0[i].im = 0.0f;
        }
        return;
    }
    for (i = 0; i <= 100; i++) {
        d->c1[i] = wsjtx_cscale(d->c1[i], d->taper[100 - i]);
        d->c1[k - 1 - 100 + i] =
            wsjtx_cscale(d->c1[k - 1 - 100 + i], d->taper[i]);
    }
    {
        int shift = i0 - ib;

        shift %= FT8D_CD;
        if (shift < 0)
            shift += FT8D_CD;
        for (i = 0; i < FT8D_CD; i++)
            d->c1tmp[i] = d->c1[(i + shift) % FT8D_CD];
        for (i = 0; i < FT8D_CD; i++)
            d->c1[i] = d->c1tmp[i];
    }
    wsjtx_fft_cc_backward(d->plan3200, d->c1, d->c1tmp);
    {
        float fac = 1.0f / sqrtf((float)FT8D_DS_NFFT1 *
            (float)FT8D_DS_NFFT2);
        int n;

        for (n = 0; n < FT8D_CD; n++)
            d->cd0[n] = wsjtx_cscale(d->c1tmp[n], fac);
    }
}

/* Sync power for a complex, downsampled FT8 signal. Mirrors
 * sync8d. */
static float ft8_sync8d(wsjtx_ft8demod_t *d, int i0,
    int itwk)
{
    float sync = 0.0f;
    int i, j;

    for (i = 0; i < 7; i++) {
        int i1 = i0 + i * 32;
        int i2 = i1 + 36 * 32;
        int i3 = i1 + 72 * 32;
        wsjtx_complex_f z1 = { 0.0f, 0.0f };
        wsjtx_complex_f z2 = { 0.0f, 0.0f };
        wsjtx_complex_f z3 = { 0.0f, 0.0f };

        for (j = 0; j < 32; j++) {
            wsjtx_complex_f r = d->csync[i][j];

            if (itwk)
                r = wsjtx_cmul(d->ctwk[j], r);
            r = wsjtx_cconj(r);
            if (i1 >= 0 && i1 + 31 <= FT8D_NP2 - 1)
                z1 = wsjtx_cadd(z1,
                    wsjtx_cmul(d->cd0[i1 + j], r));
            if (i2 >= 0 && i2 + 31 <= FT8D_NP2 - 1)
                z2 = wsjtx_cadd(z2,
                    wsjtx_cmul(d->cd0[i2 + j], r));
            if (i3 >= 0 && i3 + 31 <= FT8D_NP2 - 1)
                z3 = wsjtx_cadd(z3,
                    wsjtx_cmul(d->cd0[i3 + j], r));
        }
        sync += wsjtx_cabs2(z1) + wsjtx_cabs2(z2) +
            wsjtx_cabs2(z3);
    }
    return sync;
}

static void ft8_normalizebmet(float *bmet, int n)
{
    float av = 0.0f;
    float av2 = 0.0f;
    float var, sig;
    int i;

    for (i = 0; i < n; i++)
        av += bmet[i];
    av /= (float)n;
    for (i = 0; i < n; i++)
        av2 += bmet[i] * bmet[i];
    av2 /= (float)n;
    var = av2 - av * av;
    if (var > 0.0f)
        sig = sqrtf(var);
    else
        sig = sqrtf(av2);
    for (i = 0; i < n; i++)
        bmet[i] /= sig;
}

void wsjtx_ft8demod_decode(wsjtx_ft8demod_t *d,
    float dd0[180000], int newdat,
    int nqsoprog, int nfqso, int nftx, int ndepth, int nzhsym,
    int lapon, int lapcqonly, int napwid, int lsubtract,
    int nagain, int ncontest, const char *mycall12,
    const char *hiscall12,
    float *f1, float *xdt, float xbase,
    const int apsym[58], const int aph10[10],
    int *nhard, float *dmin, int *nbadcrc, int *ipass,
    int *iaptype, char msg37[37], float *xsnr, int itone[79])
{
    float fs2, dt2, smax, sync, delf;
    double twopi, dphi;
    float phi;
    float f1l, xdtl;
    float apmag;
    int message77[77];
    int message91[91];
    int cw[174];
    char c77[77];
    int ibest, i0, idt, ifr, i, j, k;
    int ntype, i3, n3;

    if (nqsoprog < 0)
        nqsoprog = 0;
    else if (nqsoprog > 5)
        nqsoprog = 5;
    wsjtx_jt77code_set_mycall(d->jc, mycall12);
    wsjtx_jt77code_set_dxcall(d->jc, hiscall12);
    *nhard = -1;
    fs2 = 12000.0f / (float)FT8D_NDOWN;
    dt2 = 1.0f / fs2;
    twopi = 8.0 * atan(1.0);
    d->delfbest = 0.0f;
    ibest = 0;
    f1l = *f1;
    xdtl = *xdt;
    d->nhist = 0;

    ft8_downsample(d, dd0, newdat, f1l);

    i0 = (int)roundf((xdtl + 0.5f) * fs2);
    smax = 0.0f;
    for (idt = i0 - 10; idt <= i0 + 10; idt++) {
        sync = ft8_sync8d(d, idt, 0);
        if (sync > smax) {
            smax = sync;
            ibest = idt;
        }
    }

    smax = 0.0f;
    for (ifr = -5; ifr <= 5; ifr++) {
        delf = (float)ifr * 0.5f;
        dphi = twopi * (double)delf * (double)dt2;
        phi = 0.0f;
        for (i = 0; i < 32; i++) {
            d->ctwk[i].re = cosf(phi);
            d->ctwk[i].im = sinf(phi);
            phi = (float)fmod(phi + dphi, twopi);
        }
        sync = ft8_sync8d(d, ibest, 1);
        if (sync > smax) {
            smax = sync;
            d->delfbest = delf;
        }
    }
    /* ft8b tweaks cd0 here, then immediately overwrites it
     * with a fresh downsample at the refined f1. */
    f1l = f1l + d->delfbest;

    ft8_downsample(d, dd0, 0, f1l);

    {
        float ss[9];
        int bi = 0;

        for (idt = -4; idt <= 4; idt++)
            ss[idt + 4] = ft8_sync8d(d, ibest + idt, 0);
        smax = ss[0];
        for (i = 1; i < 9; i++) {
            if (ss[i] > smax) {
                smax = ss[i];
                bi = i;
            }
        }
        ibest = bi - 4 + ibest;
    }
    d->ibest = ibest;
    *f1 = f1l;
    *xdt = ((float)ibest - 1.0f) * dt2;
    xdtl = *xdt;
    sync = smax;

    for (k = 0; k < FT8D_NN; k++) {
        int i1 = ibest + k * 32;

        for (i = 0; i < 32; i++) {
            d->csymb[i].re = 0.0f;
            d->csymb[i].im = 0.0f;
        }
        if (i1 >= 0 && i1 + 31 <= FT8D_NP2 - 1) {
            for (i = 0; i < 32; i++)
                d->csymb[i] = d->cd0[i1 + i];
        }
        wsjtx_fft_cc_forward(d->plan32, d->csymb,
            d->csymb_tmp);
        for (i = 0; i < 32; i++)
            d->csymb[i] = d->csymb_tmp[i];
        for (i = 0; i < 8; i++) {
            d->cs[i][k].re = d->csymb[i].re / 1000.0f;
            d->cs[i][k].im = d->csymb[i].im / 1000.0f;
            d->s8[i][k] = wsjtx_cabs(d->csymb[i]);
        }
    }

    d->is1 = 0;
    d->is2 = 0;
    d->is3 = 0;
    for (k = 0; k < 7; k++) {
        int p0 = 0;
        int p1 = 0;
        int p2 = 0;

        for (i = 1; i < 8; i++) {
            if (d->s8[i][k] > d->s8[p0][k])
                p0 = i;
            if (d->s8[i][k + 36] > d->s8[p1][k + 36])
                p1 = i;
            if (d->s8[i][k + 72] > d->s8[p2][k + 72])
                p2 = i;
        }
        if (ft8_icos7[k] == p0)
            d->is1++;
        if (ft8_icos7[k] == p1)
            d->is2++;
        if (ft8_icos7[k] == p2)
            d->is3++;
    }
    d->nsync = d->is1 + d->is2 + d->is3;
    if (d->nsync <= 6) {
        *nbadcrc = 1;
        return;
    }

    {
        int nsym, ihalf, ib, ibmax, nt;

        for (nsym = 1; nsym <= 3; nsym++) {
            nt = 1 << (3 * nsym);
            for (ihalf = 1; ihalf <= 2; ihalf++) {
                for (k = 1; k <= 29; k += nsym) {
                    int ks = (ihalf == 1) ? k + 6 : k + 42;
                    int i32 = (k - 1) * 3 + (ihalf - 1) * 87;

                    if (nsym == 1)
                        ibmax = 2;
                    else if (nsym == 2)
                        ibmax = 5;
                    else
                        ibmax = 8;
                    for (i = 0; i < nt; i++) {
                        int i1 = i / 64;
                        int i2 = (i & 63) / 8;
                        int i3b = i & 7;

                        if (nsym == 1) {
                            d->s2[i] = wsjtx_cabs(
                                d->cs[ft8_graymap[i3b]][ks]);
                        } else if (nsym == 2) {
                            wsjtx_complex_f a =
                                d->cs[ft8_graymap[i2]][ks];
                            wsjtx_complex_f b =
                                d->cs[ft8_graymap[i3b]][ks + 1];

                            d->s2[i] = wsjtx_cabs(
                                wsjtx_cadd(a, b));
                        } else {
                            wsjtx_complex_f a =
                                d->cs[ft8_graymap[i1]][ks];
                            wsjtx_complex_f b =
                                d->cs[ft8_graymap[i2]][ks + 1];
                            wsjtx_complex_f c =
                                d->cs[ft8_graymap[i3b]][ks + 2];

                            d->s2[i] = wsjtx_cabs(wsjtx_cadd(
                                wsjtx_cadd(a, b), c));
                        }
                    }
                    for (ib = 0; ib <= ibmax; ib++) {
                        float bm0 = -1.0f;
                        float bm1 = -1.0f;
                        float bm;
                        int first0 = 1;
                        int first1 = 1;

                        for (i = 0; i < nt; i++) {
                            if (d->one[i][ibmax - ib]) {
                                if (first1 || d->s2[i] > bm1) {
                                    bm1 = d->s2[i];
                                    first1 = 0;
                                }
                            } else {
                                if (first0 || d->s2[i] > bm0) {
                                    bm0 = d->s2[i];
                                    first0 = 0;
                                }
                            }
                        }
                        bm = bm1 - bm0;
                        if (i32 + ib >= 174)
                            continue;
                        if (nsym == 1) {
                            float den = bm1 > bm0 ? bm1 : bm0;
                            float cm;

                            d->bmeta[i32 + ib] = bm;
                            if (den > 0.0f)
                                cm = bm / den;
                            else
                                cm = 0.0f;
                            d->bmetd[i32 + ib] = cm;
                        } else if (nsym == 2) {
                            d->bmetb[i32 + ib] = bm;
                        } else {
                            d->bmetc[i32 + ib] = bm;
                        }
                    }
                }
            }
        }
    }
    ft8_normalizebmet(d->bmeta, 174);
    ft8_normalizebmet(d->bmetb, 174);
    ft8_normalizebmet(d->bmetc, 174);
    ft8_normalizebmet(d->bmetd, 174);
    for (i = 0; i < 174; i++) {
        d->llra[i] = 2.83f * d->bmeta[i];
        d->llrb[i] = 2.83f * d->bmetb[i];
        d->llrc[i] = 2.83f * d->bmetc[i];
        d->llrd[i] = 2.83f * d->bmetd[i];
    }
    apmag = 0.0f;
    for (i = 0; i < 174; i++) {
        float a = fabsf(d->llra[i]);

        if (i == 0 || a > apmag)
            apmag = a;
    }
    apmag *= 1.01f;

    if (lapon || ncontest == 7) {
        if (!lapcqonly)
            d->npasses = 4 + ft8_nappasses[nqsoprog];
        else
            d->npasses = 5;
    } else {
        d->npasses = 4;
    }
    if (nzhsym < 50)
        d->npasses = 4;

    for (i = 1; i <= d->npasses; i++) {
        int ip = i;
        int iap = 0;
        int maxosd;
        wsjtx_ft8demod_pass_t *h;

        for (j = 0; j < 174; j++)
            d->llrz[j] = d->llra[j];
        if (ip == 2) {
            for (j = 0; j < 174; j++)
                d->llrz[j] = d->llrb[j];
        }
        if (ip == 3) {
            for (j = 0; j < 174; j++)
                d->llrz[j] = d->llrc[j];
        }
        if (ip == 4) {
            for (j = 0; j < 174; j++)
                d->llrz[j] = d->llrd[j];
        }
        if (ip <= 4) {
            for (j = 0; j < 174; j++)
                d->apmask[j] = 0;
        }
        h = &d->hist[d->nhist];
        h->ipass = ip;
        h->executed = 0;
        h->iaptype = 0;
        h->maxosd = 0;
        h->ntype = 0;
        h->nhard = 0;
        h->rej = 0;
        h->skipreason = 0;
        h->dmin = 0.0f;
        h->has_apm = 0;
        if (ip > 4) {
            int skip = 0;

            if (!lapcqonly)
                iap = ft8_naptypes[nqsoprog][ip - 5];
            else
                iap = 1;
            if (ncontest <= 5 && iap >= 3 &&
                (fabsf(f1l - (float)nfqso) > (float)napwid &&
                 fabsf(f1l - (float)nftx) > (float)napwid))
                skip = 1;
            else if (ncontest == 6)
                skip = 2;
            else if (ncontest == 7 && f1l > 950.0f)
                skip = 3;
            else if (iap >= 2 && apsym[0] > 1)
                skip = 4;
            else if (ncontest == 7 && iap >= 2 && aph10[0] > 1)
                skip = 5;
            else if (iap >= 3 && apsym[29] > 1)
                skip = 6;
            if (skip) {
                h->iaptype = iap;
                h->skipreason = skip;
                d->nhist++;
                continue;
            }
            if (iap == 1) {
                const int8_t *m = NULL;

                for (j = 0; j < 174; j++)
                    d->apmask[j] = 0;
                for (j = 0; j < 29; j++)
                    d->apmask[j] = 1;
                if (ncontest == 0 || ncontest == 7)
                    m = d->mcq;
                else if (ncontest == 1 || ncontest == 2 ||
                    ncontest == 8)
                    m = d->mcqtest;
                else if (ncontest == 3)
                    m = d->mcqfd;
                else if (ncontest == 4)
                    m = d->mcqru;
                else if (ncontest == 5)
                    m = d->mcqww;
                if (m) {
                    for (j = 0; j < 29; j++)
                        d->llrz[j] = apmag * (float)m[j];
                }
                d->apmask[74] = 1;
                d->apmask[75] = 1;
                d->apmask[76] = 1;
                d->llrz[74] = apmag * -1.0f;
                d->llrz[75] = apmag * -1.0f;
                d->llrz[76] = apmag * 1.0f;
            }
            if (iap == 2) {
                for (j = 0; j < 174; j++)
                    d->apmask[j] = 0;
                if (ncontest == 0 || ncontest == 1 ||
                    ncontest == 5 || ncontest == 8) {
                    for (j = 0; j < 29; j++) {
                        d->apmask[j] = 1;
                        d->llrz[j] = apmag * (float)apsym[j];
                    }
                    d->apmask[74] = 1;
                    d->apmask[75] = 1;
                    d->apmask[76] = 1;
                    d->llrz[74] = apmag * -1.0f;
                    d->llrz[75] = apmag * -1.0f;
                    d->llrz[76] = apmag * 1.0f;
                } else if (ncontest == 2) {
                    for (j = 0; j < 28; j++) {
                        d->apmask[j] = 1;
                        d->llrz[j] = apmag * (float)apsym[j];
                    }
                    d->apmask[71] = 1;
                    d->apmask[72] = 1;
                    d->apmask[73] = 1;
                    d->llrz[71] = apmag * -1.0f;
                    d->llrz[72] = apmag * 1.0f;
                    d->llrz[73] = apmag * -1.0f;
                    d->apmask[74] = 1;
                    d->apmask[75] = 1;
                    d->apmask[76] = 1;
                    d->llrz[74] = apmag * -1.0f;
                    d->llrz[75] = apmag * -1.0f;
                    d->llrz[76] = apmag * -1.0f;
                } else if (ncontest == 3) {
                    for (j = 0; j < 28; j++) {
                        d->apmask[j] = 1;
                        d->llrz[j] = apmag * (float)apsym[j];
                    }
                    d->apmask[74] = 1;
                    d->apmask[75] = 1;
                    d->apmask[76] = 1;
                    d->llrz[74] = apmag * -1.0f;
                    d->llrz[75] = apmag * -1.0f;
                    d->llrz[76] = apmag * -1.0f;
                } else if (ncontest == 4) {
                    for (j = 0; j < 28; j++) {
                        d->apmask[1 + j] = 1;
                        d->llrz[1 + j] =
                            apmag * (float)apsym[j];
                    }
                    d->apmask[74] = 1;
                    d->apmask[75] = 1;
                    d->apmask[76] = 1;
                    d->llrz[74] = apmag * -1.0f;
                    d->llrz[75] = apmag * 1.0f;
                    d->llrz[76] = apmag * 1.0f;
                } else if (ncontest == 7) {
                    for (j = 0; j < 28; j++) {
                        d->apmask[28 + j] = 1;
                        d->llrz[28 + j] =
                            apmag * (float)apsym[j];
                    }
                    for (j = 0; j < 10; j++) {
                        d->apmask[56 + j] = 1;
                        d->llrz[56 + j] =
                            apmag * (float)aph10[j];
                    }
                    for (j = 71; j < 77; j++)
                        d->apmask[j] = 1;
                    d->llrz[71] = apmag * -1.0f;
                    d->llrz[72] = apmag * -1.0f;
                    d->llrz[73] = apmag * 1.0f;
                    d->llrz[74] = apmag * -1.0f;
                    d->llrz[75] = apmag * -1.0f;
                    d->llrz[76] = apmag * -1.0f;
                }
            }
            if (iap == 3) {
                for (j = 0; j < 174; j++)
                    d->apmask[j] = 0;
                if (ncontest == 0 || ncontest == 1 ||
                    ncontest == 2 || ncontest == 5 ||
                    ncontest == 7 || ncontest == 8) {
                    for (j = 0; j < 58; j++) {
                        d->apmask[j] = 1;
                        d->llrz[j] = apmag * (float)apsym[j];
                    }
                    d->apmask[74] = 1;
                    d->apmask[75] = 1;
                    d->apmask[76] = 1;
                    d->llrz[74] = apmag * -1.0f;
                    d->llrz[75] = apmag * -1.0f;
                    d->llrz[76] = apmag * 1.0f;
                } else if (ncontest == 3) {
                    for (j = 0; j < 56; j++)
                        d->apmask[j] = 1;
                    for (j = 0; j < 28; j++)
                        d->llrz[j] = apmag * (float)apsym[j];
                    for (j = 0; j < 28; j++)
                        d->llrz[28 + j] =
                            apmag * (float)apsym[29 + j];
                    d->apmask[71] = 1;
                    d->apmask[72] = 1;
                    d->apmask[73] = 1;
                    d->apmask[74] = 1;
                    d->apmask[75] = 1;
                    d->apmask[76] = 1;
                    d->llrz[74] = apmag * -1.0f;
                    d->llrz[75] = apmag * -1.0f;
                    d->llrz[76] = apmag * -1.0f;
                } else if (ncontest == 4) {
                    for (j = 1; j < 57; j++)
                        d->apmask[j] = 1;
                    for (j = 0; j < 28; j++)
                        d->llrz[1 + j] =
                            apmag * (float)apsym[j];
                    for (j = 0; j < 28; j++)
                        d->llrz[29 + j] =
                            apmag * (float)apsym[29 + j];
                    d->apmask[74] = 1;
                    d->apmask[75] = 1;
                    d->apmask[76] = 1;
                    d->llrz[74] = apmag * -1.0f;
                    d->llrz[75] = apmag * 1.0f;
                    d->llrz[76] = apmag * 1.0f;
                }
            }
            if (iap == 5 && ncontest == 7) {
                h->iaptype = iap;
                h->skipreason = 7;
                d->nhist++;
                continue;
            }
            if (iap == 4 || iap == 5 || iap == 6) {
                const int8_t *m = NULL;

                for (j = 0; j < 174; j++)
                    d->apmask[j] = 0;
                if (ncontest <= 5 ||
                    (ncontest == 7 && iap == 6) ||
                    ncontest == 8) {
                    if (iap == 4)
                        m = d->mrrr;
                    else if (iap == 5)
                        m = d->m73;
                    else
                        m = d->mrr73;
                    for (j = 0; j < 77; j++)
                        d->apmask[j] = 1;
                    for (j = 0; j < 58; j++)
                        d->llrz[j] = apmag * (float)apsym[j];
                    for (j = 0; j < 19; j++)
                        d->llrz[58 + j] = apmag * (float)m[j];
                } else if (ncontest == 7 && iap == 4) {
                    for (j = 0; j < 28; j++) {
                        d->apmask[j] = 1;
                        d->llrz[j] = apmag * (float)apsym[j];
                    }
                    for (j = 0; j < 10; j++) {
                        d->apmask[56 + j] = 1;
                        d->llrz[56 + j] =
                            apmag * (float)aph10[j];
                    }
                    for (j = 71; j < 77; j++)
                        d->apmask[j] = 1;
                    d->llrz[71] = apmag * -1.0f;
                    d->llrz[72] = apmag * -1.0f;
                    d->llrz[73] = apmag * 1.0f;
                    d->llrz[74] = apmag * -1.0f;
                    d->llrz[75] = apmag * -1.0f;
                    d->llrz[76] = apmag * -1.0f;
                }
            }
            h->has_apm = 1;
            for (j = 0; j < 174; j++) {
                h->apmask[j] = d->apmask[j];
                h->llrz[j] = d->llrz[j];
            }
        }

        for (j = 0; j < 174; j++)
            cw[j] = 0;
        *dmin = 0.0f;
        maxosd = 2;
        if (ndepth == 1)
            maxosd = -1;
        if (ndepth == 2)
            maxosd = 0;
        if (ndepth == 3 &&
            (fabsf((float)nfqso - f1l) <= (float)napwid ||
             fabsf((float)nftx - f1l) <= (float)napwid ||
             ncontest == 7))
            maxosd = 2;
        ntype = wsjtx_ft8decode_decode(d->dec, d->llrz, 91,
            maxosd, 2, d->apmask, message91, cw, nhard, dmin);
        if (*nhard >= 0) {
            for (j = 0; j < 77; j++)
                message77[j] = message91[j];
        }
        h->executed = 1;
        h->iaptype = iap;
        h->maxosd = maxosd;
        h->ntype = ntype;
        h->nhard = *nhard;
        h->dmin = *dmin;
        d->nhist++;

        for (j = 0; j < 37; j++)
            msg37[j] = ' ';
        *nbadcrc = 1;
        if (*nhard < 0 || *nhard > 36) {
            h->rej = 1;
            continue;
        }
        {
            int nzero = 0;

            for (j = 0; j < 174; j++) {
                if (cw[j] == 0)
                    nzero++;
            }
            if (nzero == 174) {
                h->rej = 2;
                continue;
            }
        }
        for (j = 0; j < 77; j++)
            c77[j] = message77[j] ? '1' : '0';
        n3 = (c77[71] - '0') * 4 + (c77[72] - '0') * 2 +
            (c77[73] - '0');
        i3 = (c77[74] - '0') * 4 + (c77[75] - '0') * 2 +
            (c77[76] - '0');
        if (i3 > 5 || (i3 == 0 && n3 > 6)) {
            h->rej = 3;
            continue;
        }
        if (i3 == 0 && n3 == 2) {
            h->rej = 4;
            continue;
        }
        if (!wsjtx_jt77code_unpack77(d->jc, c77, 1, msg37)) {
            h->rej = 5;
            continue;
        }
        *nbadcrc = 0;
        {
            int tones[79];

            wsjtx_ft8code_encode(d->code, c77, tones, NULL);
            for (j = 0; j < 79; j++)
                itone[j] = tones[j];
        }
        if (lsubtract)
            wsjtx_ft8sub_subtract(d->sub, dd0, itone, f1l, xdtl,
                0);
        {
            float xsig = 0.0f;
            float xnoi = 0.0f;
            float arg, xa, xb;

            for (j = 0; j < 79; j++) {
                float s = d->s8[itone[j]][j];

                xsig += s * s;
                {
                    int ios = (itone[j] + 4) % 7;

                    s = d->s8[ios][j];
                    xnoi += s * s;
                }
            }
            xa = 0.001f;
            xb = 0.001f;
            arg = xsig / xnoi - 1.0f;
            if (arg > 0.1f)
                xa = arg;
            arg = xsig / xbase / 3000000.0f - 1.0f;
            if (arg > 0.1f)
                xb = arg;
            xa = 10.0f * log10f(xa) - 27.0f;
            xb = 10.0f * log10f(xb) - 27.0f;
            d->snr_xsig = xsig;
            d->snr_xnoi = xnoi;
            d->snr_a = xa;
            d->snr_b = xb;
            *xsnr = nagain ? xa : xb;
            if (d->nsync <= 10 && *xsnr < -24.0f) {
                *nbadcrc = 1;
                *ipass = ip;
                *iaptype = iap;
                return;
            }
            if (*xsnr < -24.0f)
                *xsnr = -24.0f;
            *ipass = ip;
            *iaptype = iap;
            return;
        }
    }
    *ipass = d->npasses + 1;
    *iaptype = 0;
    for (i = 0; i < d->nhist; i++)
        *iaptype = d->hist[i].iaptype;
}

int wsjtx_ft8demod_is1(const wsjtx_ft8demod_t *d)
{
    return d ? d->is1 : 0;
}

int wsjtx_ft8demod_is2(const wsjtx_ft8demod_t *d)
{
    return d ? d->is2 : 0;
}

int wsjtx_ft8demod_is3(const wsjtx_ft8demod_t *d)
{
    return d ? d->is3 : 0;
}

int wsjtx_ft8demod_nsync(const wsjtx_ft8demod_t *d)
{
    return d ? d->nsync : 0;
}

int wsjtx_ft8demod_ibest(const wsjtx_ft8demod_t *d)
{
    return d ? d->ibest : 0;
}

float wsjtx_ft8demod_delfbest(const wsjtx_ft8demod_t *d)
{
    return d ? d->delfbest : 0.0f;
}

int wsjtx_ft8demod_npasses(const wsjtx_ft8demod_t *d)
{
    return d ? d->npasses : 0;
}

const float *wsjtx_ft8demod_llra(const wsjtx_ft8demod_t *d)
{
    return d ? d->llra : NULL;
}

const float *wsjtx_ft8demod_llrb(const wsjtx_ft8demod_t *d)
{
    return d ? d->llrb : NULL;
}

const float *wsjtx_ft8demod_llrc(const wsjtx_ft8demod_t *d)
{
    return d ? d->llrc : NULL;
}

const float *wsjtx_ft8demod_llrd(const wsjtx_ft8demod_t *d)
{
    return d ? d->llrd : NULL;
}

int wsjtx_ft8demod_nhist(const wsjtx_ft8demod_t *d)
{
    return d ? d->nhist : 0;
}

const wsjtx_ft8demod_pass_t *wsjtx_ft8demod_hist(
    const wsjtx_ft8demod_t *d, int i)
{
    if (!d || i < 0 || i >= d->nhist)
        return NULL;
    return &d->hist[i];
}

void wsjtx_ft8demod_snr_detail(const wsjtx_ft8demod_t *d,
    float *xsig, float *xnoi, float *a, float *b)
{
    if (!d)
        return;
    if (xsig)
        *xsig = d->snr_xsig;
    if (xnoi)
        *xnoi = d->snr_xnoi;
    if (a)
        *a = d->snr_a;
    if (b)
        *b = d->snr_b;
}
