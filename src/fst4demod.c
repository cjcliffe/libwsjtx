/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/fst4demod.h>

/* Demodulator ported from WSJT-X
 * lib/fst4/get_fst4_bitmetrics.f90, the llrs assembly in
 * lib/fst4_decode.f90, and normalizebmet in
 * lib/ft8/ft8b.f90. */

struct wsjtx_fst4demod {
    int nss;
    wsjtx_complex_f *ci;
    wsjtx_complex_f *cs;
    float *s2;
};

wsjtx_fst4demod_t *wsjtx_fst4demod_alloc(void)
{
    wsjtx_fst4demod_t *d;

    d = (wsjtx_fst4demod_t *)calloc(1, sizeof(*d));
    if (d == NULL)
        return NULL;
    d->nss = -1;
    return d;
}

void wsjtx_fst4demod_free(wsjtx_fst4demod_t *d)
{
    if (d == NULL)
        return;
    free(d->ci);
    free(d->cs);
    free(d->s2);
    free(d);
}

int wsjtx_fst4demod_setup(wsjtx_fst4demod_t *d, int nss)
{
    float twopi, dphi;
    int tone, j;

    if (nss < 1)
        return -1;
    free(d->ci);
    free(d->cs);
    free(d->s2);
    d->ci = NULL;
    d->cs = NULL;
    d->s2 = NULL;
    d->ci = (wsjtx_complex_f *)malloc(
        (size_t)(4 * nss) * sizeof(wsjtx_complex_f));
    d->cs = (wsjtx_complex_f *)malloc(
        (size_t)(WSJTX_FST4DEMOD_NSYM * 4) *
        sizeof(wsjtx_complex_f));
    d->s2 = (float *)malloc(
        (size_t)65536 * sizeof(float));
    if (d->ci == NULL || d->cs == NULL || d->s2 == NULL) {
        free(d->ci);
        free(d->cs);
        free(d->s2);
        d->ci = NULL;
        d->cs = NULL;
        d->s2 = NULL;
        d->nss = -1;
        return -1;
    }
    twopi = 8.0f * atanf(1.0f);
    dphi = twopi / (float)nss;
    for (tone = 0; tone < 4; tone++) {
        float dp = ((float)tone - 1.5f) * dphi;
        float phi = 0.0f;

        for (j = 0; j < nss; j++) {
            d->ci[tone * nss + j].re = cosf(phi);
            d->ci[tone * nss + j].im = sinf(phi);
            phi = fmodf(phi + dp, twopi);
        }
    }
    d->nss = nss;
    return 0;
}

static void fst4_normalize(float *bmet, int n)
{
    float bmetav = 0.0f;
    float bmet2av = 0.0f;
    float var, bmetsig;
    int i;

    for (i = 0; i < n; i++)
        bmetav += bmet[i];
    bmetav /= (float)n;
    for (i = 0; i < n; i++)
        bmet2av += bmet[i] * bmet[i];
    bmet2av /= (float)n;
    var = bmet2av - bmetav * bmetav;
    if (var > 0.0f)
        bmetsig = sqrtf(var);
    else
        bmetsig = sqrtf(bmet2av);
    for (i = 0; i < n; i++)
        bmet[i] /= bmetsig;
}

/* Max over ascending indexes with the bit set or clear,
 * first wins ties. */
static float fst4_maskmax(const float *s2, int n, int bit,
    int want)
{
    float best = s2[0];
    int first = 1;
    int i;

    for (i = 0; i < n; i++) {
        if (((i >> bit) & 1) == want) {
            if (first || s2[i] > best) {
                best = s2[i];
                first = 0;
            }
        }
    }
    return best;
}

void wsjtx_fst4demod_demod(wsjtx_fst4demod_t *d,
    const wsjtx_complex_f *cframe, float *bitmetrics,
    float *s4, int *nsync_qual, int *badsync)
{
    static const int sync1[8] = { 0, 1, 3, 2, 1, 0, 2, 3 };
    static const int sync2[8] = { 2, 3, 1, 0, 3, 2, 0, 1 };
    static const int graymap[4] = { 0, 1, 3, 2 };
    static const int exp1[16] =
        { 0, 0, 0, 1, 1, 0, 1, 1, 0, 1, 0, 0, 1, 1, 1, 0 };
    static const int exp2[16] =
        { 1, 1, 1, 0, 0, 1, 0, 0, 1, 0, 1, 1, 0, 0, 0, 1 };
    int nss = d->nss;
    int is1 = 0, is2 = 0, is3 = 0, is4 = 0, is5 = 0;
    int nsync, k, t, m, ib, i;

    for (k = 0; k < WSJTX_FST4DEMOD_NSYM; k++) {
        for (t = 0; t < 4; t++) {
            float re = 0.0f, im = 0.0f;
            float mag;

            for (m = 0; m < nss; m++) {
                const wsjtx_complex_f *a =
                    &cframe[k * nss + m];
                const wsjtx_complex_f *b =
                    &d->ci[t * nss + m];

                re += a->re * b->re + a->im * b->im;
                im += a->im * b->re - a->re * b->im;
            }
            d->cs[k * 4 + t].re = re;
            d->cs[k * 4 + t].im = im;
            mag = sqrtf(re * re + im * im);
            s4[k * 4 + t] = mag * mag;
        }
    }
    *badsync = 0;
    for (k = 0; k < 8; k++) {
        int b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0;

        for (t = 1; t < 4; t++) {
            if (s4[k * 4 + t] > s4[k * 4 + b0])
                b0 = t;
            if (s4[(k + 38) * 4 + t] > s4[(k + 38) * 4 + b1])
                b1 = t;
            if (s4[(k + 76) * 4 + t] > s4[(k + 76) * 4 + b2])
                b2 = t;
            if (s4[(k + 114) * 4 + t] >
                s4[(k + 114) * 4 + b3])
                b3 = t;
            if (s4[(k + 152) * 4 + t] >
                s4[(k + 152) * 4 + b4])
                b4 = t;
        }
        if (sync1[k] == b0)
            is1++;
        if (sync2[k] == b1)
            is2++;
        if (sync1[k] == b2)
            is3++;
        if (sync2[k] == b3)
            is4++;
        if (sync1[k] == b4)
            is5++;
    }
    nsync = is1 + is2 + is3 + is4 + is5;
    if (nsync < 16) {
        *badsync = 1;
        return;
    }
    memset(bitmetrics, 0,
        (size_t)(WSJTX_FST4DEMOD_NCOL * WSJTX_FST4DEMOD_NBIT) *
        sizeof(float));
    for (k = 0; k < WSJTX_FST4DEMOD_NSYM; k += 8) {
        wsjtx_complex_f c1[8][4];
        wsjtx_complex_f c2[4][16];
        wsjtx_complex_f c4[2][256];
        int i2, is;

        for (m = 0; m < 8; m++) {
            int ipt = k * 2 + 2 * m;

            for (i = 0; i < 4; i++) {
                c1[m][i] = d->cs[(k + m) * 4 + graymap[i]];
                d->s2[i] = wsjtx_cabs(c1[m][i]);
            }
            for (ib = 0; ib < 2; ib++) {
                float bm = fst4_maskmax(d->s2, 4, 1 - ib, 1) -
                    fst4_maskmax(d->s2, 4, 1 - ib, 0);

                if (ipt + ib < WSJTX_FST4DEMOD_NBIT)
                    bitmetrics[ipt + ib] = bm;
            }
        }
        for (m = 0; m < 4; m++) {
            int ipt = k * 2 + 4 * m;

            for (i = 0; i < 4; i++) {
                for (i2 = 0; i2 < 4; i2++) {
                    is = i * 4 + i2;
                    c2[m][is] = wsjtx_csub(c1[2 * m][i],
                        c1[2 * m + 1][i2]);
                    d->s2[is] = wsjtx_cabs(c2[m][is]);
                }
            }
            for (ib = 0; ib < 4; ib++) {
                float bm = fst4_maskmax(d->s2, 16, 3 - ib, 1) -
                    fst4_maskmax(d->s2, 16, 3 - ib, 0);

                if (ipt + ib < WSJTX_FST4DEMOD_NBIT)
                    bitmetrics[320 + ipt + ib] = bm;
            }
        }
        for (m = 0; m < 2; m++) {
            int ipt = k * 2 + 8 * m;

            for (i = 0; i < 16; i++) {
                for (i2 = 0; i2 < 16; i2++) {
                    is = i * 16 + i2;
                    c4[m][is] = wsjtx_cadd(c2[2 * m][i],
                        c2[2 * m + 1][i2]);
                    d->s2[is] = wsjtx_cabs(c4[m][is]);
                }
            }
            for (ib = 0; ib < 8; ib++) {
                float bm = fst4_maskmax(d->s2, 256, 7 - ib,
                    1) - fst4_maskmax(d->s2, 256, 7 - ib, 0);

                if (ipt + ib < WSJTX_FST4DEMOD_NBIT)
                    bitmetrics[640 + ipt + ib] = bm;
            }
        }
        for (i = 0; i < 256; i++) {
            for (i2 = 0; i2 < 256; i2++) {
                wsjtx_complex_f z =
                    wsjtx_cadd(c4[0][i], c4[1][i2]);

                d->s2[i * 256 + i2] = wsjtx_cabs(z);
            }
        }
        for (ib = 0; ib < 16; ib++) {
            float bm = fst4_maskmax(d->s2, 65536, 15 - ib,
                1) - fst4_maskmax(d->s2, 65536, 15 - ib, 0);

            if (k * 2 + ib < WSJTX_FST4DEMOD_NBIT)
                bitmetrics[960 + k * 2 + ib] = bm;
        }
    }
    *nsync_qual = 0;
    for (i = 0; i < 16; i++) {
        if ((bitmetrics[i] >= 0.0f ? 1 : 0) == exp1[i])
            (*nsync_qual)++;
        if ((bitmetrics[76 + i] >= 0.0f ? 1 : 0) == exp2[i])
            (*nsync_qual)++;
        if ((bitmetrics[152 + i] >= 0.0f ? 1 : 0) == exp1[i])
            (*nsync_qual)++;
        if ((bitmetrics[228 + i] >= 0.0f ? 1 : 0) == exp2[i])
            (*nsync_qual)++;
        if ((bitmetrics[304 + i] >= 0.0f ? 1 : 0) == exp1[i])
            (*nsync_qual)++;
    }
    if (*nsync_qual < 46) {
        *badsync = 1;
        return;
    }
    for (i = 0; i < WSJTX_FST4DEMOD_NCOL; i++)
        fst4_normalize(bitmetrics + i * WSJTX_FST4DEMOD_NBIT,
            WSJTX_FST4DEMOD_NBIT);
    for (i = 0; i < WSJTX_FST4DEMOD_NCOL * WSJTX_FST4DEMOD_NBIT;
        i++)
        bitmetrics[i] *= 2.83f;
}

void wsjtx_fst4demod_llrs(const float *bitmetrics, float *llrs)
{
    static const int src[4] = { 16, 92, 168, 244 };
    int c, b, i;

    for (c = 0; c < WSJTX_FST4DEMOD_NCOL; c++) {
        for (b = 0; b < 4; b++) {
            for (i = 0; i < 60; i++)
                llrs[c * WSJTX_FST4DEMOD_NLLR + b * 60 + i] =
                    bitmetrics[c * WSJTX_FST4DEMOD_NBIT +
                    src[b] + i];
        }
    }
}
