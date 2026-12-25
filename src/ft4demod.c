/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/fft.h>
#include <wsjtx/ft4code.h>
#include <wsjtx/ft4demod.h>
#include <wsjtx/ft8decode.h>
#include <wsjtx/jt77code.h>

#define FT4D_NMAX 72576
#define FT4D_NN 103
#define FT4D_NDOWN 18
#define FT4D_NSS 32
#define FT4D_NDMAX 4032
#define FT4D_NFFT2 4032
#define FT4D_CD 3296
#define FT4D_NHIST 18

static const int8_t ft4_mcq0[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 1, 0, 0
};
static const int8_t ft4_mcqru0[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 1,
    1, 1, 0, 0, 1, 1, 0, 0
};
static const int8_t ft4_mcqfd0[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 1,
    0, 0, 1, 0, 0, 0, 1, 0
};
static const int8_t ft4_mcqtest0[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 1, 0, 1, 0, 1, 1,
    1, 1, 1, 1, 0, 0, 1, 0
};
static const int8_t ft4_mcqww0[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0,
    1, 1, 0, 1, 1, 1, 1, 0
};
static const int ft4_rvec[77] = {
    0, 1, 0, 0, 1, 0, 1, 0, 0, 1, 0, 1, 1, 1, 1, 0, 1, 0, 0, 0,
    1, 0, 0, 1, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 0, 0, 0,
    1, 0, 0, 0, 1, 0, 1, 0, 0, 1, 1, 1, 1, 0, 0, 1, 0, 1, 0, 1,
    0, 1, 0, 1, 1, 0, 1, 1, 1, 1, 1, 0, 0, 0, 1, 0, 1
};
static const int ft4_nappasses[6] = { 2, 2, 2, 2, 2, 3 };
static const int ft4_naptypes[6][4] = {
    { 1, 2, 0, 0 },
    { 2, 3, 0, 0 },
    { 2, 3, 0, 0 },
    { 3, 6, 0, 0 },
    { 3, 6, 0, 0 },
    { 3, 1, 2, 0 }
};
static const int ft4_graymap[4] = { 0, 1, 3, 2 };
static const int ft4_icos4a[4] = { 0, 1, 3, 2 };
static const int ft4_icos4b[4] = { 1, 0, 2, 3 };
static const int ft4_icos4c[4] = { 2, 3, 1, 0 };
static const int ft4_icos4d[4] = { 3, 2, 0, 1 };
static const int8_t ft4_hns1[8] = { 0, 0, 0, 1, 1, 0, 1, 1 };
static const int8_t ft4_hns2[8] = { 0, 1, 0, 0, 1, 1, 1, 0 };
static const int8_t ft4_hns3[8] = { 1, 1, 1, 0, 0, 1, 0, 0 };
static const int8_t ft4_hns4[8] = { 1, 0, 1, 1, 0, 0, 0, 1 };

struct wsjtx_ft4demod {
    wsjtx_ft8decode_t *dec;
    wsjtx_ft4code_t *code;
    wsjtx_jt77code_t *jc;
    wsjtx_fft_t *plan72k;
    wsjtx_fft_cc_t *plan4032;
    wsjtx_fft_cc_t *plan32;
    int ds_have;
    float ds_x[FT4D_NMAX];
    wsjtx_complex_f ds_cx[FT4D_NMAX / 2 + 1];
    float ds_window[FT4D_NFFT2];
    wsjtx_complex_f c1[FT4D_NFFT2];
    wsjtx_complex_f c1tmp[FT4D_NFFT2];
    wsjtx_complex_f cd2[FT4D_NDMAX];
    wsjtx_complex_f cb[FT4D_NDMAX];
    wsjtx_complex_f cd[FT4D_CD];
    wsjtx_complex_f csync[4][2 * FT4D_NSS];
    wsjtx_complex_f ctwk2[33][2 * FT4D_NSS];
    uint8_t one[256][8];
    int8_t mcq[29];
    int8_t mcqru[29];
    int8_t mcqfd[29];
    int8_t mcqtest[29];
    int8_t mcqww[29];
    wsjtx_complex_f csymb[FT4D_NSS];
    wsjtx_complex_f csymb_tmp[FT4D_NSS];
    wsjtx_complex_f cs[4][FT4D_NN];
    float s4[4][FT4D_NN];
    float s2[256];
    float bitmetrics[2 * FT4D_NN][3];
    float llra[174];
    float llrb[174];
    float llrc[174];
    float llrd[174];
    signed char apmask[174];
    int is1;
    int is2;
    int is3;
    int is4;
    int nsync;
    int nsync_qual;
    int ibest;
    int idfbest;
    int npasses;
    int nhist;
    wsjtx_ft4demod_pass_t hist[FT4D_NHIST];
};

/* Frequency tweak over complex samples. Mirrors
 * twkfreq1. */
static void ft4_twkfreq(const wsjtx_complex_f *ca, int npts,
    float fsample, const float *a, wsjtx_complex_f *cb)
{
    float twopi = 6.283185307f;
    wsjtx_complex_f w = { 1.0f, 0.0f };
    wsjtx_complex_f wstep;
    float x0 = 0.5f * (float)(npts + 1);
    float s = 2.0f / (float)npts;
    int i;

    for (i = 0; i < npts; i++) {
        float x = s * ((float)(i + 1) - x0);
        float p2 = 1.5f * x * x - 0.5f;
        float p3 = 2.5f * (x * x * x) - 1.5f * x;
        float p4 = 4.375f * (x * x * x * x) -
            3.75f * (x * x) + 0.375f;
        float dphi = (a[0] + x * a[1] + p2 * a[2] +
            p3 * a[3] + p4 * a[4]) * (twopi / fsample);

        wstep.re = cosf(dphi);
        wstep.im = sinf(dphi);
        w = wsjtx_cmul(w, wstep);
        cb[i] = wsjtx_cmul(w, ca[i]);
    }
}

wsjtx_ft4demod_t *wsjtx_ft4demod_alloc(void)
{
    wsjtx_ft4demod_t *d;
    wsjtx_complex_f ca[2 * FT4D_NSS];
    float a[5] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    float fs, twopi;
    int i, j, idf;

    d = calloc(1, sizeof(*d));
    if (!d)
        return NULL;
    d->dec = wsjtx_ft8decode_alloc();
    d->code = wsjtx_ft4code_alloc();
    d->jc = wsjtx_jt77code_alloc();
    d->plan72k = wsjtx_fft_alloc(FT4D_NMAX);
    d->plan4032 = wsjtx_fft_cc_alloc(FT4D_NFFT2);
    d->plan32 = wsjtx_fft_cc_alloc(FT4D_NSS);
    if (!d->dec || !d->code || !d->jc || !d->plan72k ||
        !d->plan4032 || !d->plan32) {
        wsjtx_ft4demod_free(d);
        return NULL;
    }
    twopi = 8.0f * atanf(1.0f);
    fs = 12000.0f / (float)FT4D_NDOWN;
    for (i = 0; i < 2 * FT4D_NSS; i++) {
        ca[i].re = 1.0f;
        ca[i].im = 0.0f;
    }
    for (idf = -16; idf <= 16; idf++) {
        a[0] = (float)idf;
        ft4_twkfreq(ca, 2 * FT4D_NSS, fs / 2.0f, a,
            d->ctwk2[idf + 16]);
    }
    {
        float phia = 0.0f;
        float phib = 0.0f;
        float phic = 0.0f;
        float phid = 0.0f;
        int k = 0;

        for (i = 0; i < 4; i++) {
            float dphia = 2.0f * twopi *
                (float)ft4_icos4a[i] / (float)FT4D_NSS;
            float dphib = 2.0f * twopi *
                (float)ft4_icos4b[i] / (float)FT4D_NSS;
            float dphic = 2.0f * twopi *
                (float)ft4_icos4c[i] / (float)FT4D_NSS;
            float dphid = 2.0f * twopi *
                (float)ft4_icos4d[i] / (float)FT4D_NSS;

            for (j = 0; j < FT4D_NSS / 2; j++) {
                d->csync[0][k].re = cosf(phia);
                d->csync[0][k].im = sinf(phia);
                d->csync[1][k].re = cosf(phib);
                d->csync[1][k].im = sinf(phib);
                d->csync[2][k].re = cosf(phic);
                d->csync[2][k].im = sinf(phic);
                d->csync[3][k].re = cosf(phid);
                d->csync[3][k].im = sinf(phid);
                phia = fmodf(phia + dphia, twopi);
                phib = fmodf(phib + dphib, twopi);
                phic = fmodf(phic + dphic, twopi);
                phid = fmodf(phid + dphid, twopi);
                k++;
            }
        }
    }
    for (i = 0; i < 256; i++) {
        for (j = 0; j < 8; j++)
            d->one[i][j] = (i & (1 << j)) != 0;
    }
    for (i = 0; i < 29; i++) {
        d->mcq[i] =
            (int8_t)(2 * ((ft4_mcq0[i] + ft4_rvec[i]) & 1) - 1);
        d->mcqru[i] = (int8_t)(2 *
            ((ft4_mcqru0[i] + ft4_rvec[i]) & 1) - 1);
        d->mcqfd[i] = (int8_t)(2 *
            ((ft4_mcqfd0[i] + ft4_rvec[i]) & 1) - 1);
        d->mcqtest[i] = (int8_t)(2 *
            ((ft4_mcqtest0[i] + ft4_rvec[i]) & 1) - 1);
        d->mcqww[i] = (int8_t)(2 *
            ((ft4_mcqww0[i] + ft4_rvec[i]) & 1) - 1);
    }
    {
        float df = 12000.0f / (float)FT4D_NMAX;
        float baud = 12000.0f / 576.0f;
        float bw_transition = 0.5f * baud;
        float bw_flat = 4.0f * baud;
        float wshift[FT4D_NFFT2];
        float pi = 4.0f * atanf(1.0f);
        int iwt = (int)(bw_transition / df);
        int iwf = (int)(bw_flat / df);
        int iws = (int)(baud / df);

        for (i = 0; i < FT4D_NFFT2; i++)
            d->ds_window[i] = 0.0f;
        for (i = 0; i < iwt; i++) {
            d->ds_window[i] = 0.5f * (1.0f + cosf(pi *
                (float)(iwt - 1 - i) / (float)iwt));
        }
        for (i = 0; i < iwf; i++)
            d->ds_window[iwt + i] = 1.0f;
        for (i = 0; i < iwt; i++) {
            d->ds_window[iwt + iwf + i] = 0.5f * (1.0f +
                cosf(pi * (float)i / (float)iwt));
        }
        for (i = 0; i < FT4D_NFFT2; i++)
            wshift[i] = d->ds_window[(i + iws) % FT4D_NFFT2];
        for (i = 0; i < FT4D_NFFT2; i++)
            d->ds_window[i] = wshift[i];
    }
    return d;
}

void wsjtx_ft4demod_free(wsjtx_ft4demod_t *d)
{
    if (!d)
        return;
    wsjtx_fft_free(d->plan72k);
    wsjtx_fft_cc_free(d->plan4032);
    wsjtx_fft_cc_free(d->plan32);
    wsjtx_ft8decode_free(d->dec);
    wsjtx_ft4code_free(d->code);
    wsjtx_jt77code_free(d->jc);
    free(d);
}

wsjtx_jt77code_t *wsjtx_ft4demod_jc(wsjtx_ft4demod_t *d)
{
    return d ? d->jc : NULL;
}

/* Downconvert to complex data sampled at 12000/18 Hz.
 * Mirrors ft4_downsample, caching the long spectrum
 * while the input is unchanged. */
static void ft4_downsample(wsjtx_ft4demod_t *d,
    const float *dd, int newdat, float f0,
    wsjtx_complex_f *c)
{
    float df = 12000.0f / (float)FT4D_NMAX;
    int i0, i;

    if (newdat || !d->ds_have) {
        for (i = 0; i < FT4D_NMAX; i++)
            d->ds_x[i] = dd[i];
        wsjtx_fft_forward(d->plan72k, d->ds_x, d->ds_cx);
        d->ds_have = 1;
    }
    i0 = (int)roundf(f0 / df);
    for (i = 0; i < FT4D_NFFT2; i++) {
        d->c1[i].re = 0.0f;
        d->c1[i].im = 0.0f;
    }
    if (i0 >= 0 && i0 <= FT4D_NMAX / 2)
        d->c1[0] = d->ds_cx[i0];
    for (i = 1; i <= FT4D_NFFT2 / 2; i++) {
        if (i0 + i >= 0 && i0 + i <= FT4D_NMAX / 2)
            d->c1[i] = d->ds_cx[i0 + i];
        if (i0 - i >= 0 && i0 - i <= FT4D_NMAX / 2)
            d->c1[FT4D_NFFT2 - i] = d->ds_cx[i0 - i];
    }
    for (i = 0; i < FT4D_NFFT2; i++) {
        d->c1[i] = wsjtx_cscale(d->c1[i],
            d->ds_window[i] / (float)FT4D_NFFT2);
    }
    wsjtx_fft_cc_backward(d->plan4032, d->c1, d->c1tmp);
    for (i = 0; i < FT4D_NDMAX; i++)
        c[i] = d->c1tmp[i];
}

/* Sync power for a complex, downsampled FT4 signal.
 * Mirrors sync4d. */
static float ft4_sync4d(wsjtx_ft4demod_t *d,
    const wsjtx_complex_f *cd0, int i0,
    const wsjtx_complex_f *ctwk, int blk)
{
    static const float fac = 1.0f / (2.0f * FT4D_NSS);
    wsjtx_complex_f z = { 0.0f, 0.0f };
    int i1 = i0 + blk * 33 * FT4D_NSS;
    int edge = blk == 0 ? -1 : blk == 3 ? 1 : 0;
    int k, n;

    if (i1 >= 0 && i1 + 4 * FT4D_NSS - 1 <= FT4D_NDMAX - 1) {
        n = 2 * FT4D_NSS;
        for (k = 0; k < n; k++) {
            wsjtx_complex_f r = wsjtx_cmul(ctwk[k],
                d->csync[blk][k]);

            r = wsjtx_cconj(r);
            z = wsjtx_cadd(z,
                wsjtx_cmul(cd0[i1 + 2 * k], r));
        }
    } else if (edge < 0 && i1 < 0) {
        int npts = (i1 + 4 * FT4D_NSS - 1) / 2;

        if (npts > 16) {
            int off = 2 * FT4D_NSS - npts - 1;

            for (k = 0; k <= npts; k++) {
                wsjtx_complex_f r = wsjtx_cmul(ctwk[off + k],
                    d->csync[blk][off + k]);

                r = wsjtx_cconj(r);
                z = wsjtx_cadd(z,
                    wsjtx_cmul(cd0[2 * k], r));
            }
        }
    } else if (edge > 0 && i1 + 4 * FT4D_NSS - 1 >
        FT4D_NDMAX - 1) {
        int npts = (FT4D_NDMAX - i1) / 2;

        if (npts > 16) {
            for (k = 0; k < npts; k++) {
                wsjtx_complex_f r = wsjtx_cmul(ctwk[k],
                    d->csync[blk][k]);

                r = wsjtx_cconj(r);
                z = wsjtx_cadd(z,
                    wsjtx_cmul(cd0[i1 + 2 * k], r));
            }
        }
    }
    return wsjtx_cabs(wsjtx_cscale(z, fac));
}

static void ft4_normalizebmet(float *bmet, int n)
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

/* Coherent bit metrics over 1, 2, and 4 symbols. Mirrors
 * get_ft4_bitmetrics. Returns nonzero on bad sync. */
static int ft4_bitmetrics(wsjtx_ft4demod_t *d)
{
    int k, nseq, nsym, nt, ks, ib, ibmax, i, b;
    int is1 = 0, is2 = 0, is3 = 0, is4 = 0;

    for (k = 0; k < FT4D_NN; k++) {
        int i1 = k * FT4D_NSS;

        for (i = 0; i < FT4D_NSS; i++)
            d->csymb[i] = d->cd[i1 + i];
        wsjtx_fft_cc_forward(d->plan32, d->csymb,
            d->csymb_tmp);
        for (i = 0; i < FT4D_NSS; i++)
            d->csymb[i] = d->csymb_tmp[i];
        for (i = 0; i < 4; i++) {
            d->cs[i][k] = d->csymb[i];
            d->s4[i][k] = wsjtx_cabs(d->csymb[i]);
        }
    }
    for (k = 0; k < 4; k++) {
        int p0 = 0, p1 = 0, p2 = 0, p3 = 0;

        for (i = 1; i < 4; i++) {
            if (d->s4[i][k] > d->s4[p0][k])
                p0 = i;
            if (d->s4[i][k + 33] > d->s4[p1][k + 33])
                p1 = i;
            if (d->s4[i][k + 66] > d->s4[p2][k + 66])
                p2 = i;
            if (d->s4[i][k + 99] > d->s4[p3][k + 99])
                p3 = i;
        }
        if (ft4_icos4a[k] == p0)
            is1++;
        if (ft4_icos4b[k] == p1)
            is2++;
        if (ft4_icos4c[k] == p2)
            is3++;
        if (ft4_icos4d[k] == p3)
            is4++;
    }
    d->is1 = is1;
    d->is2 = is2;
    d->is3 = is3;
    d->is4 = is4;
    d->nsync = is1 + is2 + is3 + is4;
    if (d->nsync < 8)
        return 1;
    for (nseq = 0; nseq < 3; nseq++) {
        nsym = nseq == 0 ? 1 : nseq == 1 ? 2 : 4;
        nt = 1 << (2 * nsym);
        for (ks = 0; ks <= FT4D_NN - nsym; ks += nsym) {
            int ipt = ks * 2;

            for (i = 0; i < nt; i++) {
                int i1 = i / 64;
                int i2 = (i & 63) / 16;
                int i3 = (i & 15) / 4;
                int i4 = i & 3;

                if (nsym == 1) {
                    d->s2[i] = wsjtx_cabs(
                        d->cs[ft4_graymap[i4]][ks]);
                } else if (nsym == 2) {
                    wsjtx_complex_f a =
                        d->cs[ft4_graymap[i3]][ks];
                    wsjtx_complex_f c =
                        d->cs[ft4_graymap[i4]][ks + 1];

                    d->s2[i] =
                        wsjtx_cabs(wsjtx_cadd(a, c));
                } else {
                    wsjtx_complex_f t0 =
                        d->cs[ft4_graymap[i1]][ks];
                    wsjtx_complex_f t1 =
                        d->cs[ft4_graymap[i2]][ks + 1];
                    wsjtx_complex_f t2 =
                        d->cs[ft4_graymap[i3]][ks + 2];
                    wsjtx_complex_f t3 =
                        d->cs[ft4_graymap[i4]][ks + 3];

                    d->s2[i] = wsjtx_cabs(wsjtx_cadd(
                        wsjtx_cadd(wsjtx_cadd(t0, t1), t2),
                        t3));
                }
            }
            ibmax = nsym == 1 ? 1 : nsym == 2 ? 3 : 7;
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
                if (ipt + ib > 2 * FT4D_NN - 1)
                    continue;
                d->bitmetrics[ipt + ib][nseq] = bm;
            }
        }
    }
    for (b = 0; b < 2; b++)
        d->bitmetrics[204 + b][1] = d->bitmetrics[204 + b][0];
    for (b = 0; b < 4; b++)
        d->bitmetrics[200 + b][2] = d->bitmetrics[200 + b][1];
    for (b = 0; b < 2; b++)
        d->bitmetrics[204 + b][2] = d->bitmetrics[204 + b][0];
    for (b = 0; b < 3; b++) {
        float col[2 * FT4D_NN];

        for (i = 0; i < 2 * FT4D_NN; i++)
            col[i] = d->bitmetrics[i][b];
        ft4_normalizebmet(col, 2 * FT4D_NN);
        for (i = 0; i < 2 * FT4D_NN; i++)
            d->bitmetrics[i][b] = col[i];
    }
    return 0;
}

void wsjtx_ft4demod_decode(wsjtx_ft4demod_t *d,
    const float dd0[72576], int newdat,
    int nqsoprog, int nfqso, int ndepth,
    int lapcqonly, int ncontest,
    const char *mycall12, const char *hiscall12,
    const int apbits[174], const int apmy_ru[28],
    const int aphis_fd[28],
    float snr, float *f1, float *xdt,
    int *nhard, float *dmin, int *nbadcrc, int *ipass,
    int *iaptype, int *nsnr, float *sync, float *qual,
    char msg37[37], int itone[103])
{
    float f0 = *f1;
    float smax = -99.0f;
    float smax1 = 0.0f;
    float apmag;
    int message77[77];
    char c77[77];
    int ibest = -1;
    int idfbest = 0;
    int iseg, isync, idf, istart, i;
    int doosd;

    if (nqsoprog < 0)
        nqsoprog = 0;
    else if (nqsoprog > 5)
        nqsoprog = 5;
    wsjtx_jt77code_set_mycall(d->jc, mycall12);
    wsjtx_jt77code_set_dxcall(d->jc, hiscall12);
    *nhard = -1;
    *dmin = 0.0f;
    *nbadcrc = 1;
    d->nhist = 0;
    d->is1 = 0;
    d->is2 = 0;
    d->is3 = 0;
    d->is4 = 0;
    d->nsync = 0;
    d->nsync_qual = 0;
    d->ibest = -1;
    d->idfbest = 0;
    for (i = 0; i < 174; i++) {
        d->llra[i] = 0.0f;
        d->llrb[i] = 0.0f;
        d->llrc[i] = 0.0f;
    }
    d->npasses = 3 + ft4_nappasses[nqsoprog];
    if (lapcqonly)
        d->npasses = 4;
    if (ndepth == 1)
        d->npasses = 3;
    if (ncontest >= 6)
        d->npasses = 3;
    doosd = ndepth != 1 && ndepth != 2;

    ft4_downsample(d, dd0, newdat, f0, d->cd2);
    {
        float sum2 = 0.0f;

        for (i = 0; i < FT4D_NDMAX; i++) {
            sum2 += d->cd2[i].re * d->cd2[i].re +
                d->cd2[i].im * d->cd2[i].im;
        }
        sum2 /= (float)FT4D_NMAX / (float)FT4D_NDOWN;
        if (sum2 > 0.0f) {
            float sq = sqrtf(sum2);

            for (i = 0; i < FT4D_NDMAX; i++) {
                d->cd2[i].re /= sq;
                d->cd2[i].im /= sq;
            }
        }
    }
    for (iseg = 1; iseg <= 3; iseg++) {
        float f1l;
        int idfmin, idfmax, idfstp, ibmin, ibmax, ibstp;

        for (isync = 1; isync <= 2; isync++) {
            if (isync == 1) {
                idfmin = -12;
                idfmax = 12;
                idfstp = 3;
                if (iseg == 1) {
                    ibmin = 108;
                    ibmax = 560;
                } else if (iseg == 2) {
                    smax1 = smax;
                    ibmin = 560;
                    ibmax = 1012;
                } else {
                    ibmin = -344;
                    ibmax = 108;
                }
                ibstp = 4;
            } else {
                idfmin = idfbest - 4;
                idfmax = idfbest + 4;
                idfstp = 1;
                ibmin = ibest - 5;
                ibmax = ibest + 5;
                ibstp = 1;
            }
            ibest = -1;
            idfbest = 0;
            smax = -99.0f;
            for (idf = idfmin; idf <= idfmax; idf += idfstp) {
                for (istart = ibmin; istart <= ibmax;
                    istart += ibstp) {
                    float s = 0.0f;

                    for (i = 0; i < 4; i++) {
                        s += ft4_sync4d(d, d->cd2, istart,
                            d->ctwk2[idf + 16], i);
                    }
                    if (s > smax) {
                        smax = s;
                        ibest = istart;
                        idfbest = idf;
                    }
                }
            }
        }
        if (iseg == 1)
            smax1 = smax;
        if (smax < 1.2f)
            continue;
        if (iseg > 1 && smax < smax1)
            continue;
        f1l = f0 + (float)idfbest;
        if (f1l <= 10.0f || f1l >= 4990.0f)
            continue;
        d->ibest = ibest;
        d->idfbest = idfbest;
        *f1 = f1l;
        *xdt = (float)ibest / 666.67f - 0.5f;
        *sync = smax;
        ft4_downsample(d, dd0, 0, f1l, d->cb);
        {
            float sum2 = 0.0f;

            for (i = 0; i < FT4D_NDMAX; i++) {
                float m = wsjtx_cabs(d->cb[i]);

                sum2 += m * m;
            }
            sum2 /= (float)FT4D_NSS * (float)FT4D_NN;
            if (sum2 > 0.0f) {
                float sq = sqrtf(sum2);

                for (i = 0; i < FT4D_NDMAX; i++) {
                    d->cb[i].re /= sq;
                    d->cb[i].im /= sq;
                }
            }
        }
        for (i = 0; i < FT4D_CD; i++) {
            d->cd[i].re = 0.0f;
            d->cd[i].im = 0.0f;
        }
        if (ibest >= 0) {
            int it = ibest + FT4D_CD - 1;
            int np;

            if (it > FT4D_NDMAX - 1)
                it = FT4D_NDMAX - 1;
            np = it - ibest + 1;
            for (i = 0; i < np; i++)
                d->cd[i] = d->cb[ibest + i];
        } else {
            int n = FT4D_CD + 2 * ibest;

            for (i = 0; i < n; i++)
                d->cd[-ibest + i] = d->cb[i];
        }
        if (ft4_bitmetrics(d))
            continue;
        {
            int ns1 = 0, ns2 = 0, ns3 = 0, ns4 = 0;

            for (i = 0; i < 8; i++) {
                int h0 = d->bitmetrics[i][0] >= 0.0f;
                int h1 = d->bitmetrics[66 + i][0] >= 0.0f;
                int h2 = d->bitmetrics[132 + i][0] >= 0.0f;
                int h3 = d->bitmetrics[198 + i][0] >= 0.0f;

                if (h0 == ft4_hns1[i])
                    ns1++;
                if (h1 == ft4_hns2[i])
                    ns2++;
                if (h2 == ft4_hns3[i])
                    ns3++;
                if (h3 == ft4_hns4[i])
                    ns4++;
            }
            d->nsync_qual = ns1 + ns2 + ns3 + ns4;
            if (d->nsync_qual < 20)
                continue;
        }
        for (i = 0; i < 58; i++) {
            d->llra[i] = 2.83f * d->bitmetrics[8 + i][0];
            d->llrb[i] = 2.83f * d->bitmetrics[8 + i][1];
            d->llrc[i] = 2.83f * d->bitmetrics[8 + i][2];
            d->llra[58 + i] =
                2.83f * d->bitmetrics[74 + i][0];
            d->llrb[58 + i] =
                2.83f * d->bitmetrics[74 + i][1];
            d->llrc[58 + i] =
                2.83f * d->bitmetrics[74 + i][2];
            d->llra[116 + i] =
                2.83f * d->bitmetrics[140 + i][0];
            d->llrb[116 + i] =
                2.83f * d->bitmetrics[140 + i][1];
            d->llrc[116 + i] =
                2.83f * d->bitmetrics[140 + i][2];
        }
        apmag = 0.0f;
        for (i = 0; i < 174; i++) {
            float a = fabsf(d->llra[i]);

            if (i == 0 || a > apmag)
                apmag = a;
        }
        apmag *= 1.1f;
        for (i = 1; i <= d->npasses; i++) {
            const float *llr = d->llrc;
            int iap = 0;
            int maxosd;
            int message91l[91];
            int cwl[174];
            int ntype = 0;
            int nhardl = -1;
            float dminl = 0.0f;
            int skip = 0;
            int k;

            if (i <= 3) {
                if (i == 1)
                    llr = d->llra;
                else if (i == 2)
                    llr = d->llrb;
            }
            for (k = 0; k < 174; k++) {
                d->apmask[k] = 0;
                d->llrd[k] = d->llrc[k];
            }
            if (i > 3) {
                iap = ft4_naptypes[nqsoprog][i - 4];
                if (lapcqonly)
                    iap = 1;
                if (ncontest <= 5 && iap >= 3 &&
                    fabsf(f1l - (float)nfqso) > 50.0f)
                    skip = 1;
                else if (iap >= 2 && apbits[0] > 1)
                    skip = 2;
                else if (iap >= 3 && apbits[29] > 1)
                    skip = 3;
                if (skip == 0) {
                    if (iap == 1) {
                        const int8_t *mc = NULL;

                        if (ncontest == 0)
                            mc = d->mcq;
                        else if (ncontest == 1 ||
                            ncontest == 2)
                            mc = d->mcqtest;
                        else if (ncontest == 3)
                            mc = d->mcqfd;
                        else if (ncontest == 4)
                            mc = d->mcqru;
                        else if (ncontest == 5)
                            mc = d->mcqww;
                        for (k = 0; k < 29; k++) {
                            d->apmask[k] = 1;
                            if (mc != NULL) {
                                d->llrd[k] =
                                    apmag * (float)mc[k];
                            }
                        }
                    }
                    if (iap == 2) {
                        if (ncontest == 0 || ncontest == 1 ||
                            ncontest == 5) {
                            for (k = 0; k < 29; k++) {
                                d->apmask[k] = 1;
                                d->llrd[k] = apmag *
                                    (float)apbits[k];
                            }
                        } else if (ncontest == 2 ||
                            ncontest == 3) {
                            for (k = 0; k < 28; k++) {
                                d->apmask[k] = 1;
                                d->llrd[k] = apmag *
                                    (float)apbits[k];
                            }
                        } else if (ncontest == 4) {
                            for (k = 1; k < 29; k++) {
                                d->apmask[k] = 1;
                                d->llrd[k] = apmag *
                                    (float)apmy_ru[k - 1];
                            }
                        }
                    }
                    if (iap == 3) {
                        if (ncontest == 0 || ncontest == 1 ||
                            ncontest == 2 || ncontest == 5) {
                            for (k = 0; k < 58; k++) {
                                d->apmask[k] = 1;
                                d->llrd[k] = apmag *
                                    (float)apbits[k];
                            }
                        } else if (ncontest == 3) {
                            for (k = 0; k < 56; k++)
                                d->apmask[k] = 1;
                            for (k = 0; k < 28; k++) {
                                d->llrd[k] = apmag *
                                    (float)apbits[k];
                                d->llrd[28 + k] = apmag *
                                    (float)aphis_fd[k];
                            }
                        } else if (ncontest == 4) {
                            for (k = 1; k < 57; k++)
                                d->apmask[k] = 1;
                            for (k = 0; k < 28; k++) {
                                d->llrd[1 + k] = apmag *
                                    (float)apmy_ru[k];
                                d->llrd[29 + k] = apmag *
                                    (float)apbits[29 + k];
                            }
                        }
                    }
                    if (iap == 4 || iap == 5 ||
                        iap == 6) {
                        for (k = 0; k < 174; k++)
                            d->apmask[k] = 0;
                        if (ncontest <= 5) {
                            for (k = 0; k < 77; k++) {
                                d->apmask[k] = 1;
                                if (iap == 6) {
                                    d->llrd[k] = apmag *
                                        (float)apbits[k];
                                }
                            }
                        }
                    }
                    llr = d->llrd;
                }
            }
            if (skip != 0) {
                if (d->nhist < FT4D_NHIST) {
                    wsjtx_ft4demod_pass_t *h =
                        &d->hist[d->nhist++];

                    h->iseg = iseg;
                    h->ipass = i;
                    h->executed = 0;
                    h->iaptype = iap;
                    h->maxosd = 0;
                    h->ntype = 0;
                    h->nhard = -1;
                    h->rej = 0;
                    h->skipreason = skip;
                    h->dmin = 0.0f;
                    h->has_apm = 0;
                }
                continue;
            }
            maxosd = 2;
            if (fabsf((float)nfqso - f1l) <= 50.0f)
                maxosd = 3;
            if (!doosd)
                maxosd = -1;
            for (k = 0; k < 91; k++)
                message91l[k] = 0;
            for (k = 0; k < 174; k++)
                cwl[k] = 0;
            ntype = wsjtx_ft8decode_decode(d->dec, llr, 91,
                maxosd, 2, d->apmask, message91l, cwl,
                &nhardl, &dminl);
            *nhard = nhardl;
            *dmin = dminl;
            for (k = 0; k < 77; k++)
                message77[k] = message91l[k];
            if (d->nhist < FT4D_NHIST) {
                wsjtx_ft4demod_pass_t *h = &d->hist[d->nhist];

                h->iseg = iseg;
                h->ipass = i;
                h->executed = 1;
                h->iaptype = iap;
                h->maxosd = maxosd;
                h->ntype = ntype;
                h->nhard = nhardl;
                h->rej = 0;
                h->skipreason = 0;
                h->dmin = dminl;
                h->has_apm = i > 3;
                if (i > 3) {
                    for (k = 0; k < 174; k++) {
                        h->apmask[k] = d->apmask[k];
                        h->llrz[k] = llr[k];
                    }
                }
            }
            {
                int sum = 0;

                for (k = 0; k < 77; k++)
                    sum += message77[k] & 1;
                if (sum == 0) {
                    if (d->nhist < FT4D_NHIST) {
                        d->hist[d->nhist].rej = 1;
                        d->nhist++;
                    }
                    continue;
                }
            }
            if (nhardl < 0) {
                if (d->nhist < FT4D_NHIST)
                    d->nhist++;
                continue;
            }
            for (k = 0; k < 77; k++)
                message77[k] = (message77[k] + ft4_rvec[k]) &
                    1;
            for (k = 0; k < 77; k++)
                c77[k] = message77[k] ? '1' : '0';
            if (!wsjtx_jt77code_unpack77(d->jc, c77, 1,
                msg37)) {
                if (d->nhist < FT4D_NHIST) {
                    d->hist[d->nhist].rej = 2;
                    d->nhist++;
                }
                goto abandoned;
            }
            if (d->nhist < FT4D_NHIST)
                d->nhist++;
            wsjtx_ft4code_encode_bits(d->code, message77,
                itone);
            {
                float s = snr - 1.0f;
                float xsnr = s > 0.0f ?
                    10.0f * log10f(s) - 14.8f : -21.0f;

                *nsnr =
                    (int)roundf(fmaxf(-21.0f, xsnr));
            }
            *nbadcrc = 0;
            *ipass = i;
            *iaptype = iap;
            *qual = 1.0f - ((float)nhardl + dminl) / 60.0f;
            return;
        }
    }
abandoned:
    if (d->nhist > 0) {
        *ipass = d->npasses + 1;
        *iaptype = d->hist[d->nhist - 1].iaptype;
    }
}

int wsjtx_ft4demod_is1(const wsjtx_ft4demod_t *d)
{
    return d->is1;
}

int wsjtx_ft4demod_is2(const wsjtx_ft4demod_t *d)
{
    return d->is2;
}

int wsjtx_ft4demod_is3(const wsjtx_ft4demod_t *d)
{
    return d->is3;
}

int wsjtx_ft4demod_is4(const wsjtx_ft4demod_t *d)
{
    return d->is4;
}

int wsjtx_ft4demod_nsync(const wsjtx_ft4demod_t *d)
{
    return d->nsync;
}

int wsjtx_ft4demod_nsync_qual(const wsjtx_ft4demod_t *d)
{
    return d->nsync_qual;
}

int wsjtx_ft4demod_ibest(const wsjtx_ft4demod_t *d)
{
    return d->ibest;
}

int wsjtx_ft4demod_idfbest(const wsjtx_ft4demod_t *d)
{
    return d->idfbest;
}

int wsjtx_ft4demod_npasses(const wsjtx_ft4demod_t *d)
{
    return d->npasses;
}

const float *wsjtx_ft4demod_llra(const wsjtx_ft4demod_t *d)
{
    return d->llra;
}

const float *wsjtx_ft4demod_llrb(const wsjtx_ft4demod_t *d)
{
    return d->llrb;
}

const float *wsjtx_ft4demod_llrc(const wsjtx_ft4demod_t *d)
{
    return d->llrc;
}

int wsjtx_ft4demod_nhist(const wsjtx_ft4demod_t *d)
{
    return d->nhist;
}

const wsjtx_ft4demod_pass_t *wsjtx_ft4demod_hist(
    const wsjtx_ft4demod_t *d, int i)
{
    if (i < 0 || i >= d->nhist)
        return NULL;
    return &d->hist[i];
}
