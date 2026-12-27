/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/fft.h>
#include <wsjtx/wsprsync.h>

/* Sync search absorbed from WSJT-X lib/wsprd/wsprd.c. The
 * transforms run on the library FFT; the windowed reads
 * past the input end see zeros, matching the zero
 * padding the original overreads. */

#define WSPR_NFFT1 1474560
#define WSPR_NFFT1H 737281
#define WSPR_NFFT1_15 11796480
#define WSPR_NFFT1H_15 5898241

static const unsigned char wspr_pr3[162] = {
    1, 1, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 1, 1, 0, 0, 0,
    1, 0, 0, 1, 0, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0,
    0, 1, 0, 1, 0, 0, 0, 0, 0, 0, 1, 0, 1, 1, 0, 0, 1, 1,
    0, 1, 0, 0, 0, 1, 1, 0, 1, 0, 0, 0, 0, 1, 1, 0, 1, 0,
    1, 0, 1, 0, 1, 0, 0, 1, 0, 0, 1, 0, 1, 1, 0, 0, 0, 1,
    1, 0, 1, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 1,
    0, 0, 1, 1, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1, 0, 0, 0, 1,
    1, 1, 0, 0, 0, 0, 0, 1, 0, 1, 0, 0, 1, 1, 0, 0, 0, 0,
    0, 0, 0, 1, 1, 0, 1, 0, 1, 1, 0, 0, 0, 1, 1, 0, 0, 0
};

struct wsjtx_wsprsync {
    int is15;
    wsjtx_fft_t *cond;
    wsjtx_fft_cc_t *condb;
    wsjtx_fft_cc_t *spec;
    float *cond_real;
    wsjtx_complex_f *cond_c1;
    wsjtx_complex_f *cond_c2;
    wsjtx_complex_f *cond_c3;
    float *ps;
    float psavg[512];
    float window[512];
    wsjtx_complex_f spec_in[512];
    wsjtx_complex_f spec_out[512];
    float smspec[WSJTX_WSPR_SMSPEC];
    float noise;
    int nffts;
    wsjtx_wsprsync_cand_t peaks[WSJTX_WSPR_NCAND];
    int npeak;
};

static wsjtx_wsprsync_t *wspr_alloc(int is15)
{
    wsjtx_wsprsync_t *s =
        (wsjtx_wsprsync_t *)calloc(1, sizeof(*s));
    int nfft1 = is15 ? WSPR_NFFT1_15 : WSPR_NFFT1;
    int nfft1h = is15 ? WSPR_NFFT1H_15 : WSPR_NFFT1H;
    int i;

    if (s == NULL)
        return NULL;
    s->is15 = is15;
    s->cond = wsjtx_fft_alloc(nfft1);
    s->condb = wsjtx_fft_cc_alloc(WSJTX_WSPR_NFFT2);
    s->spec = wsjtx_fft_cc_alloc(512);
    s->cond_real =
        (float *)malloc(sizeof(float) * (size_t)nfft1);
    s->cond_c1 = (wsjtx_complex_f *)malloc(
        sizeof(wsjtx_complex_f) * (size_t)nfft1h);
    s->cond_c2 = (wsjtx_complex_f *)malloc(
        sizeof(wsjtx_complex_f) * WSJTX_WSPR_NFFT2);
    s->cond_c3 = (wsjtx_complex_f *)malloc(
        sizeof(wsjtx_complex_f) * WSJTX_WSPR_NFFT2);
    s->ps = (float *)malloc(
        sizeof(float) * 512 * WSJTX_WSPR_NFFTS);
    if (s->cond == NULL || s->condb == NULL ||
        s->spec == NULL || s->cond_real == NULL ||
        s->cond_c1 == NULL || s->cond_c2 == NULL ||
        s->cond_c3 == NULL || s->ps == NULL) {
        wsjtx_wsprsync_free(s);
        return NULL;
    }
    for (i = 0; i < 512; i++)
        s->window[i] = (float)sin(0.006147931 * i);
    return s;
}

wsjtx_wsprsync_t *wsjtx_wsprsync_alloc(void)
{
    return wspr_alloc(0);
}

wsjtx_wsprsync_t *wsjtx_wsprsync_alloc15(void)
{
    return wspr_alloc(1);
}

void wsjtx_wsprsync_free(wsjtx_wsprsync_t *s)
{
    if (s == NULL)
        return;
    wsjtx_fft_free(s->cond);
    wsjtx_fft_cc_free(s->condb);
    wsjtx_fft_cc_free(s->spec);
    free(s->cond_real);
    free(s->cond_c1);
    free(s->cond_c2);
    free(s->cond_c3);
    free(s->ps);
    free(s);
}

static int wspr_condition(wsjtx_wsprsync_t *s,
    const int16_t *pcm, float *idat, float *qdat,
    int is15)
{
    int nfft2 = WSJTX_WSPR_NFFT2;
    int nh2 = nfft2 / 2;
    int nfft1 = is15 ? WSPR_NFFT1_15 : WSPR_NFFT1;
    int nwav = is15 ? WSJTX_WSPR_WAVN15 : WSJTX_WSPR_WAVN;
    double df = 12000.0 / nfft1;
    double fc = is15 ? 1612.5 : 1500.0;
    int i0 = (int)(fc / df + 0.5);
    int i, j;

    if (s->is15 != is15)
        return 0;
    for (i = 0; i < nwav; i++)
        s->cond_real[i] = (float)(pcm[i] / 32768.0);
    for (; i < nfft1; i++)
        s->cond_real[i] = 0.0f;
    wsjtx_fft_forward(s->cond, s->cond_real, s->cond_c1);
    for (i = 0; i < nfft2; i++) {
        j = i0 + i;
        if (i > nh2)
            j = j - nfft2;
        s->cond_c2[i] = s->cond_c1[j];
    }
    wsjtx_fft_cc_backward(s->condb, s->cond_c2, s->cond_c3);
    for (i = 0; i < nfft2; i++) {
        idat[i] = (float)(s->cond_c3[i].re / 1000.0);
        qdat[i] = (float)(s->cond_c3[i].im / 1000.0);
    }
    return nfft2;
}

int wsjtx_wsprsync_condition(wsjtx_wsprsync_t *s,
    const int16_t *pcm, float *idat, float *qdat)
{
    return wspr_condition(s, pcm, idat, qdat, 0);
}

int wsjtx_wsprsync_condition15(wsjtx_wsprsync_t *s,
    const int16_t *pcm, float *idat, float *qdat)
{
    return wspr_condition(s, pcm, idat, qdat, 1);
}

int wsjtx_wsprsync_spectra(wsjtx_wsprsync_t *s,
    const float *idat, const float *qdat, int npoints)
{
    int nffts = 4 * (npoints / 512) - 1;
    int i, j, k;

    if (nffts < 0)
        nffts = 0;
    if (nffts > WSJTX_WSPR_NFFTS)
        nffts = WSJTX_WSPR_NFFTS;
    for (i = 0; i < nffts; i++) {
        for (j = 0; j < 512; j++) {
            k = i * 128 + j;
            if (k < npoints) {
                s->spec_in[j].re = idat[k] * s->window[j];
                s->spec_in[j].im = qdat[k] * s->window[j];
            } else {
                s->spec_in[j].re = 0.0f;
                s->spec_in[j].im = 0.0f;
            }
        }
        wsjtx_fft_cc_forward(s->spec, s->spec_in,
            s->spec_out);
        for (j = 0; j < 512; j++) {
            k = j + 256;
            if (k > 511)
                k = k - 512;
            s->ps[j * WSJTX_WSPR_NFFTS + i] =
                s->spec_out[k].re * s->spec_out[k].re +
                s->spec_out[k].im * s->spec_out[k].im;
        }
    }
    for (j = 0; j < 512; j++)
        s->psavg[j] = 0.0f;
    for (i = 0; i < nffts; i++) {
        for (j = 0; j < 512; j++)
            s->psavg[j] += s->ps[j * WSJTX_WSPR_NFFTS + i];
    }
    s->nffts = nffts;
    return nffts;
}

int wsjtx_wsprsync_nffts(const wsjtx_wsprsync_t *s)
{
    return s->nffts;
}

const float *wsjtx_wsprsync_psavg(const wsjtx_wsprsync_t *s)
{
    return s->psavg;
}

static int wspr_floatcomp(const void *elem1, const void *elem2)
{
    if (*(const float *)elem1 < *(const float *)elem2)
        return -1;
    return *(const float *)elem1 > *(const float *)elem2;
}

int wsjtx_wsprsync_candidates(wsjtx_wsprsync_t *s,
    const wsjtx_wsprsync_opts_t *opts,
    wsjtx_wsprsync_cand_t *cands, int maxcand)
{
    static const int window[7] = { 1, 1, 1, 1, 1, 1, 1 };
    wsjtx_wsprsync_cand_t work[WSJTX_WSPR_NCAND];
    wsjtx_wsprsync_cand_t tmp;
    float tmpsort[WSJTX_WSPR_SMSPEC];
    float min_snr, snr_scaling_factor, noise_level;
    float df = 375.0f / 256.0f / 2.0f;
    int nffts = s->nffts;
    int npk = 0;
    int i, j, k, pass;

    for (i = 0; i < WSJTX_WSPR_SMSPEC; i++) {
        s->smspec[i] = 0.0f;
        for (j = -3; j <= 3; j++) {
            k = 256 - 205 + i + j;
            s->smspec[i] =
                s->smspec[i] + window[j + 3] * s->psavg[k];
        }
    }
    for (j = 0; j < WSJTX_WSPR_SMSPEC; j++)
        tmpsort[j] = s->smspec[j];
    qsort(tmpsort, WSJTX_WSPR_SMSPEC, sizeof(float),
        wspr_floatcomp);
    noise_level = tmpsort[122];
    s->noise = noise_level;
    min_snr = (float)pow(10.0, -8.0 / 10.0);
    snr_scaling_factor = opts->wspr15 ? 35.3f : 26.3f;
    for (j = 0; j < WSJTX_WSPR_SMSPEC; j++) {
        s->smspec[j] = (float)(s->smspec[j] / noise_level -
            1.0);
        if (s->smspec[j] < min_snr)
            s->smspec[j] = (float)(0.1 * min_snr);
    }
    for (i = 0; i < WSJTX_WSPR_NCAND; i++) {
        s->peaks[i].freq = 0.0f;
        s->peaks[i].snr = 0.0f;
        s->peaks[i].shift = 0;
        s->peaks[i].drift = 0.0f;
        s->peaks[i].sync = 0.0f;
    }
    for (j = 1; j < 410; j++) {
        int candidate = (s->smspec[j] > s->smspec[j - 1]) &&
            (s->smspec[j] > s->smspec[j + 1]) && (npk < 200);

        if (candidate) {
            s->peaks[npk].freq = (j - 205) * df;
            s->peaks[npk].snr =
                (float)(10 * log10(s->smspec[j]) -
                snr_scaling_factor);
            npk++;
        }
    }
    if (opts->more) {
        for (j = 0; j < 411; j = j + 3) {
            int candidate = (s->smspec[j] > min_snr) &&
                (npk < 200);

            if (candidate) {
                s->peaks[npk].freq = (j - 205) * df;
                s->peaks[npk].snr =
                    (float)(10 * log10(s->smspec[j]) -
                    snr_scaling_factor);
                npk++;
            }
        }
    }
    i = 0;
    for (j = 0; j < npk; j++) {
        if (s->peaks[j].freq >= opts->fmin &&
            s->peaks[j].freq <= opts->fmax) {
            s->peaks[i] = s->peaks[j];
            i++;
        }
    }
    npk = i;
    s->npeak = npk;
    for (pass = 1; pass <= npk - 1; pass++) {
        for (k = 0; k < npk - pass; k++) {
            if (s->peaks[k].snr < s->peaks[k + 1].snr) {
                tmp = s->peaks[k];
                s->peaks[k] = s->peaks[k + 1];
                s->peaks[k + 1] = tmp;
            }
        }
    }
    for (j = 0; j < npk; j++)
        work[j] = s->peaks[j];
    for (j = 0; j < npk; j++) {
        float smax = -1e30f;
        int if0 = (int)(work[j].freq / df + 256);
        int ifr, k0, idrift;

        for (ifr = if0 - 2; ifr <= if0 + 2; ifr++) {
            for (k0 = -10; k0 < 22; k0++) {
                for (idrift = -opts->maxdrift;
                    idrift <= opts->maxdrift; idrift++) {
                    float ss = 0.0f;
                    float powsum = 0.0f;
                    float sync1;

                    for (k = 0; k < 162; k++) {
                        int ifd = (int)(ifr +
                            ((float)k - 81.0) / 81.0 *
                            ((float)idrift) / (2.0 * df));
                        int kindex = k0 + 2 * k;

                        if (kindex >= 0 && kindex < nffts) {
                            float p0 = s->ps[(ifd - 3) *
                                WSJTX_WSPR_NFFTS + kindex];
                            float p1 = s->ps[(ifd - 1) *
                                WSJTX_WSPR_NFFTS + kindex];
                            float p2 = s->ps[(ifd + 1) *
                                WSJTX_WSPR_NFFTS + kindex];
                            float p3 = s->ps[(ifd + 3) *
                                WSJTX_WSPR_NFFTS + kindex];

                            p0 = (float)sqrt(p0);
                            p1 = (float)sqrt(p1);
                            p2 = (float)sqrt(p2);
                            p3 = (float)sqrt(p3);
                            ss = ss + (2 * wspr_pr3[k] - 1) *
                                ((p1 + p3) - (p0 + p2));
                            powsum = powsum + p0 + p1 + p2 +
                                p3;
                        }
                    }
                    sync1 = ss / powsum;
                    if (sync1 > smax) {
                        smax = sync1;
                        work[j].shift = 128 * (k0 + 1);
                        work[j].drift = (float)idrift;
                        work[j].freq = (ifr - 256) * df;
                        work[j].sync = sync1;
                    }
                }
            }
        }
    }
    if (cands != NULL && maxcand > 0) {
        if (maxcand > npk)
            maxcand = npk;
        for (j = 0; j < maxcand; j++)
            cands[j] = work[j];
    }
    return npk;
}

const float *wsjtx_wsprsync_smspec(const wsjtx_wsprsync_t *s)
{
    return s->smspec;
}

float wsjtx_wsprsync_noise(const wsjtx_wsprsync_t *s)
{
    return s->noise;
}

int wsjtx_wsprsync_npeak(const wsjtx_wsprsync_t *s)
{
    return s->npeak;
}

void wsjtx_wsprsync_peak(const wsjtx_wsprsync_t *s, int i,
    float *freq, float *snr)
{
    *freq = s->peaks[i].freq;
    *snr = s->peaks[i].snr;
}
