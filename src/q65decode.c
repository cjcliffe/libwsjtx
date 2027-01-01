/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */

/* q65.h declares a static helper this file never defines, a
 * case GCC reports at end of translation unit. Clang needs its
 * own spelling: it also warns on the bare prototype, which the
 * GCC spelling does not cover. */
#ifdef __clang__
#pragma clang diagnostic ignored "-Wunused-function"
#elif defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "namespace.h"
#include "q65.h"
#include "qra15_65_64_irr_e23.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/fft.h>
#include <wsjtx/jt65sync.h>
#include <wsjtx/q65decode.h>

struct wsjtx_q65decode {
    int nsubmode;
    int mode_q65;
    int nsps;
    float baud;
    int ibwa;
    int ibwb;
    int maxiters;
    int LL;
    float sync[WSJTX_Q65DECODE_NSYM];
    float *s3;
    float *s3prob;
    wsjtx_complex_f *cs;
    wsjtx_complex_f *cs2;
    wsjtx_fft_cc_t *plan64;
    q65_codec_ds codec;
};

/* Sync symbol positions, upstream one-based numbering. */
static const int isync[22] = {
    1, 9, 12, 13, 15, 22, 23, 26, 27, 33, 35,
    38, 46, 50, 55, 60, 62, 66, 69, 74, 76, 85
};

wsjtx_q65decode_t *wsjtx_q65decode_alloc(void)
{
    wsjtx_q65decode_t *d =
        (wsjtx_q65decode_t *)calloc(1, sizeof(*d));

    if (d == NULL)
        return NULL;
    if (q65_init(&d->codec, &qra15_65_64_irr_e23) != 1) {
        free(d);
        return NULL;
    }
    return d;
}

void wsjtx_q65decode_free(wsjtx_q65decode_t *d)
{
    if (d == NULL)
        return;
    q65_free(&d->codec);
    wsjtx_fft_cc_free(d->plan64);
    free(d->s3);
    free(d->s3prob);
    free(d->cs);
    free(d->cs2);
    free(d);
}

int wsjtx_q65decode_setup(wsjtx_q65decode_t *d, int nsubmode,
    int mode_q65, int nsps, int ibwa, int ibwb, int maxiters)
{
    int k;

    d->nsubmode = nsubmode;
    d->mode_q65 = mode_q65;
    d->nsps = nsps;
    d->baud = 12000.0f / (float)nsps;
    d->ibwa = ibwa;
    d->ibwb = ibwb;
    d->maxiters = maxiters;
    d->LL = WSJTX_Q65DECODE_NALPHA * (2 + mode_q65);
    for (k = 0; k < WSJTX_Q65DECODE_NSYM; k++)
        d->sync[k] = -22.0f / 63.0f;
    for (k = 0; k < 22; k++)
        d->sync[isync[k] - 1] = 1.0f;

    free(d->s3);
    d->s3 = NULL;
    free(d->s3prob);
    d->s3prob = NULL;
    free(d->cs);
    d->cs = NULL;
    free(d->cs2);
    d->cs2 = NULL;
    wsjtx_fft_cc_free(d->plan64);
    d->plan64 = NULL;
    d->s3 = (float *)calloc(
        (size_t)d->LL * WSJTX_Q65DECODE_NDATA, sizeof(*d->s3));
    d->s3prob = (float *)calloc(
        (size_t)WSJTX_Q65DECODE_NALPHA * WSJTX_Q65DECODE_NDATA,
        sizeof(*d->s3prob));
    d->cs = (wsjtx_complex_f *)calloc((size_t)(nsps / 2),
        sizeof(*d->cs));
    d->cs2 = (wsjtx_complex_f *)calloc(
        (size_t)(nsps / 2) + (size_t)d->LL, sizeof(*d->cs2));
    d->plan64 = wsjtx_fft_cc_alloc(nsps / 2);
    if (d->s3 == NULL || d->s3prob == NULL || d->cs == NULL ||
        d->cs2 == NULL || d->plan64 == NULL)
        return -1;
    return 0;
}

/* Spectra read for one plane: live for iavg 0, the
 * drift-compensated plane for iavg 3, the iseq average
 * otherwise. */
static float dec_s1(const wsjtx_q65sync_t *s, int iavg, int iseq,
    int j, int i)
{
    if (iavg == 0)
        return wsjtx_q65sync_s1(s, j, i);
    if (iavg == 3)
        return wsjtx_q65sync_s1w(s, j, i);
    return wsjtx_q65sync_s1a(s, iseq, j, i);
}

void wsjtx_q65decode_extract(wsjtx_q65decode_t *d,
    const wsjtx_q65sync_t *s, int ipk, int jpk, int iavg,
    int iseq)
{
    int iz = wsjtx_q65sync_iz(s);
    int jz = wsjtx_q65sync_jz(s);
    int i0 = wsjtx_q65sync_i0(s);
    int j0 = wsjtx_q65sync_j0(s);
    int i1 = i0 + ipk - 64 + d->mode_q65;
    int i2 = i1 + d->LL - 1;
    int j, k, b, n;

    memset(d->s3, 0,
        (size_t)d->LL * WSJTX_Q65DECODE_NDATA * sizeof(*d->s3));
    if (i1 >= 1 && i2 <= iz) {
        j = j0 + jpk - 7;
        n = 0;
        for (k = 1; k <= WSJTX_Q65DECODE_NSYM; k++) {
            j += 8;
            if (d->sync[k - 1] > 0.0f)
                continue;
            n++;
            if (j >= 1 && j <= jz) {
                for (b = 0; b < d->LL; b++)
                    d->s3[(size_t)(n - 1) * (size_t)d->LL +
                        (size_t)b] =
                        dec_s1(s, iavg, iseq, j - 1, i1 - 1 + b);
            }
        }
    }
    wsjtx_q65decode_bzap(d->s3, d->LL);
}

void wsjtx_q65decode_bzap(float *s3, int LL)
{
    int *hist = (int *)calloc((size_t)LL, sizeof(*hist));
    int j, k, hmax;

    if (hist == NULL)
        return;
    for (j = 0; j < WSJTX_Q65DECODE_NDATA; j++) {
        float mx = s3[(size_t)j * (size_t)LL];
        int am = 0;

        for (k = 1; k < LL; k++) {
            float v = s3[(size_t)j * (size_t)LL + (size_t)k];

            if (v > mx) {
                mx = v;
                am = k;
            }
        }
        hist[am]++;
    }
    hmax = hist[0];
    for (k = 1; k < LL; k++) {
        if (hist[k] > hmax)
            hmax = hist[k];
    }
    if (hmax > 15) {
        for (k = 0; k < LL; k++) {
            if (hist[k] > 15) {
                for (j = 0; j < WSJTX_Q65DECODE_NDATA; j++)
                    s3[(size_t)j * (size_t)LL + (size_t)k] = 1.0f;
            }
        }
    }
    free(hist);
}

/* 1.72 to the ibw by squaring, matching the
 * upstream exponentiation bit for bit. */
static float pow172(int ibw)
{
    float x = 1.72f, r = 1.0f;
    int n = ibw;

    while (n > 0) {
        if (n & 1)
            r *= x;
        x *= x;
        n >>= 1;
    }
    return r;
}

float wsjtx_q65decode_b90ts(int ibw, int nsps)
{
    return pow172(ibw) / (12000.0f / (float)nsps);
}

void wsjtx_q65decode_c77(const int dat4[WSJTX_Q65DECODE_DAT4],
    char c77[77])
{
    int i, b;

    for (i = 0; i < 12; i++) {
        for (b = 5; b >= 0; b--)
            c77[6 * i + (5 - b)] =
                (((dat4[i] >> b) & 1) != 0) ? '1' : '0';
    }
    for (b = 4; b >= 0; b--)
        c77[72 + (4 - b)] =
            ((((dat4[12] / 2) >> b) & 1) != 0) ? '1' : '0';
}

int wsjtx_q65decode_intrinsics(wsjtx_q65decode_t *d, float b90ts)
{
    return q65_intrinsics_fastfading(&d->codec, d->s3prob, d->s3,
        d->nsubmode, b90ts, 1);
}

void wsjtx_q65decode_dec2(wsjtx_q65decode_t *d, wsjtx_jt77code_t *c,
    float b90ts, const int apmask[WSJTX_Q65DECODE_DAT4],
    const int apsymbols[WSJTX_Q65DECODE_DAT4],
    int dat4[WSJTX_Q65DECODE_DAT4],
    char decoded[WSJTX_Q65DECODE_MSG], float *esnodb, int *irc)
{
    int ydec[WSJTX_Q65DECODE_NDATA];
    int rc, i, sum;

    memset(decoded, ' ', WSJTX_Q65DECODE_MSG);
    if (wsjtx_q65decode_intrinsics(d, b90ts) < 0) {
        *esnodb = 0.0f;
        *irc = -1;
        return;
    }
    rc = q65_decode(&d->codec, ydec, dat4, d->s3prob, apmask,
        apsymbols, d->maxiters);
    *irc = rc;
    *esnodb = 0.0f;
    if (rc >= 0) {
        float esnodb0 = 0.0f;

        if (q65_esnodb_fastfading(&d->codec, &esnodb0, ydec,
            d->s3) < 0) {
            *irc = -1;
            return;
        }
        *esnodb = esnodb0;
    }
    sum = 0;
    for (i = 0; i < WSJTX_Q65DECODE_DAT4; i++)
        sum += dat4[i];
    if (sum <= 0)
        *irc = -2;
    if (*irc >= 0) {
        char c77[77];

        wsjtx_q65decode_c77(dat4, c77);
        wsjtx_jt77code_unpack77(c, c77, 0, decoded);
    }
}

void wsjtx_q65decode_run(wsjtx_q65decode_t *d, wsjtx_jt77code_t *c,
    const int apmask[WSJTX_Q65DECODE_DAT4],
    const int apsymbols[WSJTX_Q65DECODE_DAT4], int iaptype,
    int dat4[WSJTX_Q65DECODE_DAT4],
    char decoded[WSJTX_Q65DECODE_MSG], float *snr2, int *idec,
    int *ibw_win)
{
    int ibw;

    memset(dat4, 0, WSJTX_Q65DECODE_DAT4 * sizeof(*dat4));
    *idec = -1;
    for (ibw = d->ibwa; ibw <= d->ibwb; ibw++) {
        float b90ts = wsjtx_q65decode_b90ts(ibw, d->nsps);
        float esnodb = 0.0f;
        int irc = -2;

        wsjtx_q65decode_dec2(d, c, b90ts, apmask, apsymbols, dat4,
            decoded, &esnodb, &irc);
        if (irc >= 0) {
            *snr2 = esnodb -
                wsjtx_jt65sync_db(2500.0f / d->baud) + 3.0f;
            *idec = iaptype;
            *ibw_win = ibw;
            return;
        }
    }
    *ibw_win = d->ibwb + 1;
}

void wsjtx_q65decode_ccf85_geom(float df, int mode_q65, int nfqso,
    int ntol, int *i0, int *ia, int *ia2)
{
    int iaw;

    *i0 = (int)((float)nfqso / df + 0.5f);
    *ia = (int)((float)ntol / df);
    iaw = (int)(100.0f / df + 0.5f);
    *ia2 = *ia;
    if (10 * mode_q65 > *ia2)
        *ia2 = 10 * mode_q65;
    if (iaw > *ia2)
        *ia2 = iaw;
}

int wsjtx_q65decode_ccf85(const wsjtx_q65sync_t *s,
    const int *codewords, int ncw, int nfqso, int i0, int ia,
    int ia2, int iavg, int iseq, int *ipk, int *jpk, float *f0,
    float *xdt, int *imsg_best, float *better, float *ccf1)
{
    int iz = wsjtx_q65sync_iz(s);
    int jz = wsjtx_q65sync_jz(s);
    int j0 = wsjtx_q65sync_j0(s);
    int lag1 = wsjtx_q65sync_lag1(s);
    int lag2 = wsjtx_q65sync_lag2(s);
    int mode = wsjtx_q65sync_mode(s);
    float df = wsjtx_q65sync_df(s);
    float dtstep = wsjtx_q65sync_dtstep(s);
    int nlags = lag2 - lag1 + 1;
    int nfreq = 2 * ia2 + 1;
    int iia = (int)(200.0f / df);
    float *ccf;
    float *best;
    float ccf_best = 0.0f;
    int itone[WSJTX_Q65DECODE_NSYM];
    int imsg, lag, k, i, ii, j, b;

    *ipk = 0;
    *jpk = 0;
    *f0 = 0.0f;
    *xdt = 0.0f;
    *imsg_best = -1;
    *better = 0.0f;
    for (i = 0; i < nfreq; i++)
        ccf1[i] = 0.0f;
    if (ncw < 1)
        return 0;
    ccf = (float *)calloc((size_t)nlags * (size_t)nfreq,
        sizeof(*ccf));
    best = (float *)calloc((size_t)ncw, sizeof(*best));
    if (ccf == NULL || best == NULL) {
        free(ccf);
        free(best);
        return -1;
    }
    for (imsg = 0; imsg < ncw; imsg++) {
        float ccfmax;
        int bipk, bjpk;

        i = 0;
        k = 0;
        for (j = 1; j <= WSJTX_Q65DECODE_NSYM; j++) {
            if (j == isync[i]) {
                i++;
                itone[j - 1] = 0;
            } else {
                itone[j - 1] =
                    codewords[(size_t)imsg *
                    WSJTX_Q65DECODE_NDATA + (size_t)k] + 1;
                k++;
            }
        }
        memset(ccf, 0,
            (size_t)nlags * (size_t)nfreq * sizeof(*ccf));
        for (lag = lag1; lag <= lag2; lag++) {
            for (k = 1; k <= WSJTX_Q65DECODE_NSYM; k++) {
                j = j0 + 8 * (k - 1) + 1 + lag;
                if (j < 1 || j > jz)
                    continue;
                for (i = -ia2; i <= ia2; i++) {
                    ii = i0 + mode * itone[k - 1] + i;
                    if (ii >= iia && ii <= iz)
                        ccf[(size_t)(lag - lag1) *
                            (size_t)nfreq +
                            (size_t)(i + ia2)] +=
                            dec_s1(s, iavg, iseq, j - 1, ii - 1);
                }
            }
        }
        ccfmax = ccf[(size_t)(ia2 - ia)];
        bipk = -ia;
        bjpk = lag1;
        for (lag = lag1; lag <= lag2; lag++) {
            for (i = -ia; i <= ia; i++) {
                float v = ccf[(size_t)(lag - lag1) *
                    (size_t)nfreq + (size_t)(i + ia2)];
                if (v > ccfmax) {
                    ccfmax = v;
                    bipk = i;
                    bjpk = lag;
                }
            }
        }
        if (ccfmax > ccf_best) {
            ccf_best = ccfmax;
            *ipk = bipk;
            *jpk = bjpk;
            *f0 = (float)nfqso + (float)bipk * df;
            *xdt = (float)bjpk * dtstep;
            *imsg_best = imsg + 1;
            for (b = 0; b < nfreq; b++)
                ccf1[b] = ccf[(size_t)(bjpk - lag1) *
                    (size_t)nfreq + (size_t)b];
        }
        best[imsg] = ccfmax;
    }
    if (*imsg_best > 0) {
        float mx;

        best[*imsg_best - 1] = 0.0f;
        mx = best[0];
        for (i = 1; i < ncw; i++) {
            if (best[i] > mx)
                mx = best[i];
        }
        *better = ccf_best / mx;
    }
    free(ccf);
    free(best);
    return 0;
}

#define WSJTX_Q65DECODE_PLOG_MIN -242.0f

void wsjtx_q65decode_dec1(wsjtx_q65decode_t *d, wsjtx_jt77code_t *c,
    const int *codewords, int ncw, float b90ts,
    int dat4[WSJTX_Q65DECODE_DAT4],
    char decoded[WSJTX_Q65DECODE_MSG], float *esnodb, int *irc,
    float *plog)
{
    int ydec[WSJTX_Q65DECODE_NDATA];
    int rc, i, sum;

    memset(decoded, ' ', WSJTX_Q65DECODE_MSG);
    *esnodb = 0.0f;
    *plog = -HUGE_VALF;
    *irc = -1;
    if (ncw < 1 || ncw > 256)
        return;
    if (wsjtx_q65decode_intrinsics(d, b90ts) < 0)
        return;
    rc = q65_decode_fullaplist(&d->codec, ydec, dat4, d->s3prob,
        codewords, ncw);
    *plog = q65_llh;
    *irc = rc;
    if (rc >= 0) {
        float esnodb0 = 0.0f;

        if (q65_esnodb_fastfading(&d->codec, &esnodb0, ydec,
            d->s3) < 0) {
            *irc = -1;
            return;
        }
        *esnodb = esnodb0;
    }
    sum = 0;
    for (i = 0; i < WSJTX_Q65DECODE_DAT4; i++)
        sum += dat4[i];
    if (sum <= 0)
        *irc = -2;
    if (*irc >= 0 && *plog > WSJTX_Q65DECODE_PLOG_MIN) {
        char c77[77];

        wsjtx_q65decode_c77(dat4, c77);
        wsjtx_jt77code_unpack77(c, c77, 0, decoded);
    } else {
        *irc = -1;
    }
}

void wsjtx_q65decode_run_q3(wsjtx_q65decode_t *d, wsjtx_jt77code_t *c,
    const int *codewords, int ncw,
    int dat4[WSJTX_Q65DECODE_DAT4],
    char decoded[WSJTX_Q65DECODE_MSG], float *snr2, int *idec,
    int *ibw_win)
{
    int ibw;

    memset(dat4, 0, WSJTX_Q65DECODE_DAT4 * sizeof(*dat4));
    *idec = -1;
    for (ibw = d->ibwa; ibw <= d->ibwb; ibw++) {
        float b90ts = wsjtx_q65decode_b90ts(ibw, d->nsps);
        float esnodb = 0.0f;
        float plog = -HUGE_VALF;
        int irc = -2;

        wsjtx_q65decode_dec1(d, c, codewords, ncw, b90ts, dat4,
            decoded, &esnodb, &irc, &plog);
        if (irc >= 0) {
            *snr2 = esnodb -
                wsjtx_jt65sync_db(2500.0f / d->baud) + 3.0f;
            *idec = 3;
            *ibw_win = ibw;
            return;
        }
    }
    *ibw_win = d->ibwb + 1;
}

float wsjtx_q65decode_snr(wsjtx_q65decode_t *d,
    const wsjtx_q65sync_t *s, const int dat4[WSJTX_Q65DECODE_DAT4],
    float dtdec, float f0dec, int iavg, int iseq)
{
    int iz = wsjtx_q65sync_iz(s);
    int jz = wsjtx_q65sync_jz(s);
    int j0 = wsjtx_q65sync_j0(s);
    float dtstep = wsjtx_q65sync_dtstep(s);
    float df = wsjtx_q65sync_df(s);
    int codeword[WSJTX_Q65DECODE_NDATA];
    int itone[WSJTX_Q65DECODE_NSYM];
    float *spec;
    float avg, smax, sig_area, sum1, sum2;
    int lagpk, i0loc, nsum, ia, ib;
    int i, j, k, ii;

    q65_encode(&d->codec, codeword, dat4);
    i = 1;
    k = 0;
    for (j = 1; j <= WSJTX_Q65DECODE_NSYM; j++) {
        if (j == isync[i - 1]) {
            i++;
            itone[j - 1] = 0;
        } else {
            itone[j - 1] = codeword[k] + 1;
            k++;
        }
    }

    spec = (float *)calloc((size_t)iz, sizeof(*spec));
    if (spec == NULL)
        return -99.0f;
    lagpk = (int)roundf(dtdec / dtstep);
    for (k = 1; k <= WSJTX_Q65DECODE_NSYM; k++) {
        j = j0 + 8 * (k - 1) + 1 + lagpk;
        if (j < 1 || j > jz)
            continue;
        for (i = 1; i <= iz; i++) {
            ii = i + d->mode_q65 * itone[k - 1];
            if (ii >= 1 && ii <= iz)
                spec[i - 1] +=
                    dec_s1(s, iavg, iseq, j - 1, ii - 1);
        }
    }

    i0loc = (int)roundf(f0dec / df);
    nsum = 10 * d->mode_q65;
    {
        int nn = (int)roundf(50.0f / df);

        if (nn > nsum)
            nsum = nn;
    }
    ia = i0loc - 2 * nsum < 1 ? 1 : i0loc - 2 * nsum;
    ib = i0loc + 2 * nsum > iz ? iz : i0loc + 2 * nsum;
    sum1 = 0.0f;
    for (i = ia; i <= ia + nsum - 1; i++)
        sum1 += spec[i - 1];
    sum2 = 0.0f;
    for (i = ib - nsum + 1; i <= ib; i++)
        sum2 += spec[i - 1];
    avg = (sum1 + sum2) / (2.0f * (float)nsum);
    for (i = 0; i < iz; i++)
        spec[i] /= avg;
    smax = spec[ia - 1];
    for (i = ia + 1; i <= ib; i++) {
        if (spec[i - 1] > smax)
            smax = spec[i - 1];
    }
    sig_area = 0.0f;
    for (i = ia + nsum; i <= ib - nsum; i++)
        sig_area += spec[i - 1] - 1.0f;
    free(spec);
    if (sig_area > 1.0f)
        return wsjtx_jt65sync_db(sig_area) -
            wsjtx_jt65sync_db(2500.0f / df);
    return wsjtx_jt65sync_db(1.0f) -
        wsjtx_jt65sync_db(2500.0f / df);
}

void wsjtx_q65decode_twkfreq(const wsjtx_complex_f *in,
    wsjtx_complex_f *out, int npts, float fsample,
    const float a[3])
{
    const float twopi = 6.283185307f;
    float x0 = 0.5f * (float)(npts + 1);
    float s = 2.0f / (float)npts;
    float w_re = 1.0f, w_im = 0.0f;
    int i;

    for (i = 1; i <= npts; i++) {
        float x = s * ((float)i - x0);
        float p2 = 1.5f * x * x - 0.5f;
        float dphi =
            (a[0] + x * a[1] + p2 * a[2]) * (twopi / fsample);
        float s_re = cosf(dphi), s_im = sinf(dphi);
        float t_re = w_re * s_re - w_im * s_im;
        float t_im = w_re * s_im + w_im * s_re;

        w_re = t_re;
        w_im = t_im;
        out[i - 1].re =
            w_re * in[i - 1].re - w_im * in[i - 1].im;
        out[i - 1].im =
            w_re * in[i - 1].im + w_im * in[i - 1].re;
    }
}

void wsjtx_q65decode_spec64(wsjtx_q65decode_t *d,
    const wsjtx_complex_f *c0, int npts, int jpk)
{
    int nsps2 = d->nsps / 2;
    int LL = d->LL;
    int mode = d->mode_q65;
    float xbase0[1152];
    float xbase[1152];
    float row[WSJTX_Q65DECODE_NDATA];
    int k, j, n, ii, i, ja, jb, nz, b;

    j = 0;
    n = 0;
    for (k = 1; k <= 84; k++) {
        if (k == isync[n]) {
            n++;
            continue;
        }
        j++;
        ja = (k - 1) * nsps2 + jpk;
        jb = ja + nsps2 - 1;
        if (ja < 0)
            ja = 0;
        if (jb > npts - 1)
            jb = npts - 1;
        nz = jb - ja;
        if (nz >= 0) {
            for (b = 0; b <= nz; b++)
                d->cs[b] = c0[ja + b];
            for (b = nz + 1; b < nsps2; b++) {
                d->cs[b].re = 0.0f;
                d->cs[b].im = 0.0f;
            }
        } else {
            for (b = 0; b < nsps2; b++) {
                d->cs[b].re = 0.0f;
                d->cs[b].im = 0.0f;
            }
        }
        wsjtx_fft_cc_forward(d->plan64, d->cs, d->cs2);
        for (ii = 1; ii <= LL; ii++) {
            i = ii - 65 + mode;
            if (i < 0)
                i += nsps2;
            d->s3[(size_t)(j - 1) * (size_t)LL + (size_t)(ii - 1)] =
                wsjtx_cabs2(d->cs2[i]);
        }
    }
    for (ii = 0; ii < LL; ii++) {
        for (j = 0; j < WSJTX_Q65DECODE_NDATA; j++)
            row[j] = d->s3[(size_t)j * (size_t)LL + (size_t)ii];
        xbase0[ii] = wsjtx_jt65sync_pctile(row,
            WSJTX_Q65DECODE_NDATA, 45);
    }
    {
        float sum = 0.0f;

        for (ii = 0; ii < 24; ii++)
            sum += xbase0[ii];
        sum /= 24.0f;
        for (ii = 0; ii < 24; ii++)
            xbase[ii] = sum;
    }
    {
        float sum = 0.0f;

        for (ii = LL - 25; ii < LL; ii++)
            sum += xbase0[ii];
        sum /= 24.0f;
        for (ii = LL - 25; ii < LL; ii++)
            xbase[ii] = sum;
    }
    for (ii = 24; ii <= LL - 26; ii++) {
        float sum = 0.0f;

        for (b = ii - 24; b <= ii + 25; b++)
            sum += xbase0[b];
        xbase[ii] = sum / 51.0f;
    }
    for (ii = 0; ii < LL; ii++) {
        float div = xbase[ii] + 0.001f;

        for (j = 0; j < WSJTX_Q65DECODE_NDATA; j++)
            d->s3[(size_t)j * (size_t)LL + (size_t)ii] /= div;
    }
}

void wsjtx_q65decode_loops(wsjtx_q65decode_t *d, wsjtx_jt77code_t *c,
    const wsjtx_complex_f *c00, wsjtx_complex_f *c0, int npts2,
    int ndepth, int jpk0, float xdt0, float f0, float drift,
    const int apmask[WSJTX_Q65DECODE_DAT4],
    const int apsymbols[WSJTX_Q65DECODE_DAT4], int iaptype,
    float *xdt1, float *f1, float *snr2,
    int dat4[WSJTX_Q65DECODE_DAT4], int *idec, int *ibw_out,
    int *irc_out, int *idfbest, int *idtbest, int *ndistbest)
{
    int nsps2 = d->nsps / 2;
    float baud = 6000.0f / (float)nsps2;
    int ibw0 = (d->ibwa + d->ibwb) / 2;
    int idfmax = 1, idtmax = 1, maxdist = 4;
    int idf, idt, ibw = 0, ndf, ndt, ndist, won;
    const float s3lim = 20.0f;
    float a[3];
    float base, esnodb;
    char decoded[WSJTX_Q65DECODE_MSG];
    int irc;

    if ((ndepth & 3) == 2) {
        idfmax = 3;
        idtmax = 3;
        maxdist = 5;
    }
    if ((ndepth & 3) == 3) {
        idfmax = 5;
        idtmax = 5;
        maxdist = 5;
    }
    *xdt1 = xdt0;
    *f1 = f0;
    *idfbest = 0;
    *idtbest = 0;
    *ndistbest = 0;
    *idec = -1;
    irc = -99;
    ndf = 0;
    ndt = 0;
    esnodb = 0.0f;
    for (idf = 1; idf <= idfmax; idf++) {
        ndf = idf / 2;
        if (idf % 2 == 0)
            ndf = -ndf;
        a[0] = -(f0 + 0.5f * baud * (float)ndf);
        a[1] = -0.5f * drift;
        a[2] = 0.0f;
        wsjtx_q65decode_twkfreq(c00, c0, npts2, 6000.0f, a);
        for (idt = 1; idt <= idtmax; idt++) {
            int jpk, m;
            size_t n;

            ndt = idt / 2;
            if (idt % 2 == 0)
                ndt = -ndt;
            jpk = jpk0 + nsps2 * ndt / 16;
            if (jpk < 0)
                jpk = 0;
            if (jpk > 29000)
                jpk = 29000;
            wsjtx_q65decode_spec64(d, c0, npts2, jpk);
            n = (size_t)d->LL * WSJTX_Q65DECODE_NDATA;
            base = wsjtx_jt65sync_pctile(d->s3, (int)n, 40);
            for (m = 0; m < (int)n; m++) {
                d->s3[m] /= base;
                if (d->s3[m] > s3lim)
                    d->s3[m] = s3lim;
            }
            wsjtx_q65decode_bzap(d->s3, d->LL);
            for (ibw = d->ibwa; ibw <= d->ibwb; ibw++) {
                float b90, b90ts;

                ndist = ndf * ndf + ndt * ndt +
                    (ibw - ibw0) * (ibw - ibw0);
                if (ndist > maxdist)
                    continue;
                b90 = pow172(ibw);
                if (b90 > 345.0f)
                    continue;
                b90ts = b90 / baud;
                wsjtx_q65decode_dec2(d, c, b90ts, apmask,
                    apsymbols, dat4, decoded, &esnodb, &irc);
                if (irc >= 0) {
                    *idfbest = idf;
                    *idtbest = idt;
                    *ndistbest = ndist;
                    won = 1;
                    goto done;
                }
            }
        }
    }
    won = 0;
done:
    if (won) {
        *idec = iaptype;
        *snr2 = esnodb - wsjtx_jt65sync_db(2500.0f / baud);
        *xdt1 = xdt0 +
            (float)(nsps2 * ndt) / (16.0f * 6000.0f);
        *f1 = f0 + 0.5f * baud * (float)ndf;
        *ibw_out = ibw;
    } else {
        *ibw_out = d->ibwb + 1;
    }
    *irc_out = irc;
}

int wsjtx_q65decode_LL(const wsjtx_q65decode_t *d)
{
    return d->LL;
}

float wsjtx_q65decode_s3(const wsjtx_q65decode_t *d, int j, int k)
{
    return d->s3[(size_t)j * (size_t)d->LL + (size_t)k];
}

float wsjtx_q65decode_s3prob(const wsjtx_q65decode_t *d, int s,
    int m)
{
    return d->s3prob[(size_t)s * WSJTX_Q65DECODE_NALPHA +
        (size_t)m];
}
