/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/jt65sync.h>
#include "synth.h"

#define SYNTH_RATE 12000
#define SYNTH_RMS 100.0f
/* Exact sigma of the two-uniform LCG noise below. */
#define SYNTH_NOISE_SIGMA 1337.523f
#define FT8_NSPS 1920
#define FT8_NSYM 79
#define FT8_NTAB 65536
#define FT8_NWAVE (FT8_NSYM * FT8_NSPS)
#define FT4_NSPS 576
#define FT4_NSYM 103
#define FT4_NTAB 65536
#define FT4_NWAVE ((FT4_NSYM + 2) * FT4_NSPS)
#define FST4_NTAB 65536

static uint32_t synth_lcg;

static int synth_quant(float x)
{
    float r = x >= 0.0f ? x + 0.5f : x - 0.5f;

    if (r > 32767.0f)
        r = 32767.0f;
    if (r < -32768.0f)
        r = -32768.0f;
    return (int)r;
}

static float synth_noise(void)
{
    uint32_t a, b;

    synth_lcg = 1664525u * synth_lcg + 1013904223u;
    a = synth_lcg >> 16;
    synth_lcg = 1664525u * synth_lcg + 1013904223u;
    b = synth_lcg >> 16;
    return ((int)a + (int)b - 65535) * 0.05f / SYNTH_NOISE_SIGMA;
}

void wsjtx_synth_tone(float f, float a, int16_t *out)
{
    int n;

    for (n = 0; n < WSJTX_SYNTH_N; n++) {
        float v = a * sinf(2.0f * 3.14159265f * f * n / SYNTH_RATE);

        out[n] = (int16_t)synth_quant(v);
    }
}

void wsjtx_synth_noisen(uint32_t seed, int16_t *out, int n)
{
    int i;

    synth_lcg = seed;
    for (i = 0; i < n; i++)
        out[i] = (int16_t)synth_quant(SYNTH_RMS * synth_noise());
}

void wsjtx_synth_noise(uint32_t seed, int16_t *out)
{
    wsjtx_synth_noisen(seed, out, WSJTX_SYNTH_N);
}

void wsjtx_synth_jt65(wsjtx_jt65code_t *code, const char *msg, float f0,
    float snrdb, float xdt, float drift, uint32_t seed, int mode65,
    int16_t *out)
{
    static const double baud = 11025.0 / 4096.0;
    wsjtx_jt65sync_pattern_t pat;
    char image[23], cok[4];
    int dgen[12], sent[63], itone[126], nprc[126];
    int n, j, k, isym, nspecial, itype, nprc_test;
    double dt = 1.0 / SYNTH_RATE;
    double twopi = 8.0 * atan(1.0);
    double phi = 0.0;
    float sps = (float)(SYNTH_RATE / baud);
    float ratio = 2500.0f / (SYNTH_RATE / 2.0f);
    float sig = sqrtf(2.0f * ratio) * powf(10.0f, 0.05f * snrdb);
    float flip;
    int i;

    memset(image, ' ', 22);
    memcpy(image, msg, strlen(msg));
    image[22] = '\0';
    wsjtx_jt65code_format(image);
    wsjtx_jt65code_check(image, cok, &nspecial, &flip);
    wsjtx_jt65code_pack(code, image, dgen, &itype);
    wsjtx_jt65code_rs_encode(code, dgen, sent);
    wsjtx_jt65code_interleave(sent, 1);
    wsjtx_jt65code_gray(sent, 63, 1);
    wsjtx_jt65sync_setup(&pat);
    memset(nprc, 0, sizeof(nprc));
    for (i = 0; i < 63; i++)
        nprc[pat.mdat2[i] - 1] = 1;

    nprc_test = 0;
    if (strlen(msg) > 10 &&
        memcmp(msg + strlen(msg) - 4, " OOO", 4) == 0)
        nprc_test = 1;
    k = 0;
    for (j = 0; j < 126; j++) {
        if (nprc[j] == nprc_test) {
            itone[j] = sent[k] + 2;
            k++;
        } else {
            itone[j] = 0;
        }
    }
    {
        size_t mlen = strlen(msg);
        int nshorthand = 0;

        while (mlen > 0 && msg[mlen - 1] == ' ')
            mlen--;
        if (mlen == 2 || mlen == 3) {
            if (memcmp(msg, "RO", 2) == 0)
                nshorthand = 2;
            else if (mlen == 3 && memcmp(msg, "RRR", 3) == 0)
                nshorthand = 3;
            else if (memcmp(msg, "73", 2) == 0)
                nshorthand = 4;
        }
        if (nshorthand > 0) {
            int ntoggle = 0;

            for (j = 0; j < 126; j += 4) {
                int g;

                for (g = 0; g < 4 && j + g < 126; g++)
                    itone[j + g] = ntoggle * 10 * nshorthand;
                ntoggle = (ntoggle + 1) % 2;
            }
        }
    }

    synth_lcg = seed;
    k = (int)(SYNTH_RATE + xdt * SYNTH_RATE);
    for (n = 0; n < WSJTX_SYNTH_N; n++)
        out[n] = 0;
    for (i = 1; i <= WSJTX_SYNTH_N; i++) {
        double freq, dphi;
        float xphi, v;

        isym = (int)floorf((float)i / sps) + 1;
        if (isym > 126)
            break;
        freq = f0 + (drift / 60.0) * (i - WSJTX_SYNTH_N / 2) * dt +
            itone[isym - 1] * baud * mode65;
        dphi = twopi * freq * dt;
        phi += dphi;
        if (phi > twopi)
            phi -= twopi;
        xphi = (float)phi;
        v = sig * sinf(xphi) + synth_noise();
        k++;
        if (k >= 1 && k <= WSJTX_SYNTH_N)
            out[k - 1] = (int16_t)synth_quant(SYNTH_RMS * v);
    }
}

void wsjtx_synth_jt65mix(wsjtx_jt65code_t *code, const char *msg1, float f1,
    float snr1, const char *msg2, float f2, float snr2, uint32_t seed,
    int16_t *out)
{
    static int16_t sa[WSJTX_SYNTH_N];
    static int16_t sb[WSJTX_SYNTH_N];
    int n;

    wsjtx_synth_jt65(code, msg1, f1, snr1, 0.0f, 0.0f, seed, 1, sa);
    wsjtx_synth_jt65(code, msg2, f2, snr2, 0.0f, 0.0f,
        seed ^ 0x9e3779b9u, 1, sb);
    for (n = 0; n < WSJTX_SYNTH_N; n++)
        out[n] = (int16_t)(((int)sa[n] + (int)sb[n]) / 2);
}

void wsjtx_synth_q65(const int *itone, int ntrperiod, int mode65,
    float f0, float snrdb, float xdt, float f1, int nstp,
    uint32_t seed, int16_t *out)
{
    double dt = 1.0 / SYNTH_RATE;
    double twopi = 8.0 * atan(1.0);
    double phi = 0.0;
    double baud = 12000.0 / 3600.0;
    float sig = sqrtf(2.0f * 2500.0f / 6000.0f) *
        powf(10.0f, 0.05f * snrdb);
    double scale = SYNTH_RMS;
    int npts = ntrperiod * SYNTH_RATE;
    int nsps = 3600;
    int n, i, k, isym;

    if (ntrperiod == 15)
        nsps = 1800;
    else if (ntrperiod == 60)
        nsps = 7200;
    else if (ntrperiod == 120)
        nsps = 16000;
    else if (ntrperiod == 300)
        nsps = 41472;
    baud = 12000.0 / nsps;
    if (snrdb >= 90.0f) {
        sig = 1.0;
        scale = 32767.0;
    }
    synth_lcg = seed;
    k = (int)((xdt + (ntrperiod <= 30 ? 0.5f : 1.0f)) * SYNTH_RATE);
    for (n = 0; n < npts; n++)
        out[n] = 0;
    for (i = 1; i <= npts; i++) {
        double freq, dphi, drift;
        float xphi, v;

        isym = i / nsps + 1;
        if (isym > 85)
            break;
        drift = f1 * i * dt / 60.0;
        if (nstp != 0)
            drift -= nstp * floor(drift / nstp + 0.5);
        freq = f0 + drift + itone[isym - 1] * baud * mode65;
        dphi = twopi * freq * dt;
        phi += dphi;
        if (phi > twopi)
            phi -= twopi;
        xphi = (float)phi;
        v = sig * sinf(xphi);
        if (snrdb < 90.0f)
            v += synth_noise();
        k++;
        if (k >= 1 && k <= npts)
            out[k - 1] = (int16_t)synth_quant((float)(scale * v));
    }
}

void wsjtx_synth_q65mix(const int *itone1, float f1, float snr1,
    const int *itone2, float f2, float snr2, int ntrperiod, int mode65,
    uint32_t seed, int16_t *out)
{
    int npts = ntrperiod * SYNTH_RATE;
    int16_t *sa = (int16_t *)malloc((size_t)npts * sizeof(*sa));
    int16_t *sb = (int16_t *)malloc((size_t)npts * sizeof(*sb));
    int n;

    if (sa == NULL || sb == NULL) {
        memset(out, 0, (size_t)npts * sizeof(*out));
        free(sa);
        free(sb);
        return;
    }
    wsjtx_synth_q65(itone1, ntrperiod, mode65, f1, snr1, 0.0f, 0.0f,
        0, seed, sa);
    wsjtx_synth_q65(itone2, ntrperiod, mode65, f2, snr2, 0.0f, 0.0f,
        0, seed ^ 0x9e3779b9u, sb);
    for (n = 0; n < npts; n++)
        out[n] = (int16_t)(((int)sa[n] + (int)sb[n]) / 2);
    free(sa);
    free(sb);
}

static float synth_gfsk(float bt, float t, float c)
{
    return 0.5f * (erff(c * bt * (t + 0.5f)) -
        erff(c * bt * (t - 0.5f)));
}

void wsjtx_synth_ft8(const int *itone, float f0, float snrdb,
    float xdt, uint32_t seed, int16_t *out)
{
    float pi = 4.0f * atanf(1.0f);
    float twopi = 2.0f * pi;
    float dt = 1.0f / SYNTH_RATE;
    float bt = 2.0f;
    float c = pi * sqrtf(2.0f / logf(2.0f));
    float dphi_peak = twopi / (float)FT8_NSPS;
    float sig = sqrtf(2.0f * 2500.0f / 6000.0f) *
        powf(10.0f, 0.05f * snrdb);
    float *dphi = (float *)calloc(
        (size_t)(FT8_NSYM + 2) * FT8_NSPS, sizeof(float));
    float *ctabi = (float *)malloc(
        (size_t)FT8_NTAB * sizeof(float));
    float *wave = (float *)malloc(
        (size_t)FT8_NWAVE * sizeof(float));
    float *full = (float *)malloc(
        (size_t)WSJTX_SYNTH_FT8N * sizeof(float));
    int shift = (int)((xdt + 0.5f) * SYNTH_RATE +
        (xdt + 0.5f >= 0.0f ? 0.5f : -0.5f));
    float phi = 0.0f, peak = 0.0f, fac;
    int clean = snrdb >= 90.0f;
    int i, j, k, n;

    if (snrdb > 90.0f)
        sig = 1.0f;
    if (dphi == NULL || ctabi == NULL || wave == NULL ||
        full == NULL) {
        memset(out, 0, (size_t)WSJTX_SYNTH_FT8N * sizeof(*out));
        free(dphi);
        free(ctabi);
        free(wave);
        free(full);
        return;
    }
    for (i = 0; i < FT8_NTAB; i++) {
        float p = (float)i * twopi / (float)FT8_NTAB;

        ctabi[i] = sinf(p);
    }
    for (j = 0; j < FT8_NSYM; j++) {
        int ib = j * FT8_NSPS;

        for (i = 0; i < 3 * FT8_NSPS; i++) {
            float tt = ((float)i + 1.0f - 1.5f * FT8_NSPS) /
                (float)FT8_NSPS;

            dphi[ib + i] += dphi_peak *
                synth_gfsk(bt, tt, c) * (float)itone[j];
        }
    }
    for (i = 0; i < 2 * FT8_NSPS; i++) {
        float tt = ((float)(FT8_NSPS + i) + 1.0f -
            1.5f * FT8_NSPS) / (float)FT8_NSPS;

        dphi[i] += dphi_peak * synth_gfsk(bt, tt, c) *
            (float)itone[0];
    }
    for (i = 0; i < 2 * FT8_NSPS; i++) {
        float tt = ((float)i + 1.0f - 1.5f * FT8_NSPS) /
            (float)FT8_NSPS;

        dphi[FT8_NSYM * FT8_NSPS + i] += dphi_peak *
            synth_gfsk(bt, tt, c) *
            (float)itone[FT8_NSYM - 1];
    }
    for (i = 0; i < (FT8_NSYM + 2) * FT8_NSPS; i++)
        dphi[i] += twopi * f0 * dt;
    for (k = 0; k < FT8_NWAVE; k++) {
        int ti;

        j = FT8_NSPS + k;
        ti = (int)((phi * (float)FT8_NTAB) / twopi);
        if (ti >= FT8_NTAB)
            ti = FT8_NTAB - 1;
        wave[k] = ctabi[ti];
        phi = fmodf(phi + dphi[j], twopi);
    }
    for (i = 0; i < FT8_NSPS / 8; i++) {
        float w = (1.0f - cosf(twopi * (float)i /
            (2.0f * (FT8_NSPS / 8)))) / 2.0f;

        wave[i] *= w;
        w = (1.0f + cosf(twopi * (float)i /
            (2.0f * (FT8_NSPS / 8)))) / 2.0f;
        wave[FT8_NWAVE - FT8_NSPS / 8 + i] *= w;
    }
    synth_lcg = seed;
    for (n = 0; n < WSJTX_SYNTH_FT8N; n++) {
        int src = (n - shift) % WSJTX_SYNTH_FT8N;
        float v = 0.0f;

        if (src < 0)
            src += WSJTX_SYNTH_FT8N;
        if (src < FT8_NWAVE)
            v = sig * wave[src];
        if (!clean)
            v = (v + synth_noise()) * 100.0f;
        else if (fabsf(v) > peak)
            peak = fabsf(v);
        full[n] = v;
    }
    fac = clean ? 32766.9f / peak : 1.0f;
    for (n = 0; n < WSJTX_SYNTH_FT8N; n++)
        out[n] = (int16_t)synth_quant(full[n] * fac);
    free(dphi);
    free(ctabi);
    free(wave);
    free(full);
}

void wsjtx_synth_ft8mix(const int *itone1, float f1, float snr1,
    const int *itone2, float f2, float snr2, uint32_t seed,
    int16_t *out)
{
    int16_t *sa = (int16_t *)malloc(
        (size_t)WSJTX_SYNTH_FT8N * sizeof(int16_t));
    int16_t *sb = (int16_t *)malloc(
        (size_t)WSJTX_SYNTH_FT8N * sizeof(int16_t));
    int n;

    if (sa == NULL || sb == NULL) {
        memset(out, 0, (size_t)WSJTX_SYNTH_FT8N * sizeof(*out));
        free(sa);
        free(sb);
        return;
    }
    wsjtx_synth_ft8(itone1, f1, snr1, 0.0f, seed, sa);
    wsjtx_synth_ft8(itone2, f2, snr2, 0.0f,
        seed ^ 0x9e3779b9u, sb);
    for (n = 0; n < WSJTX_SYNTH_FT8N; n++)
        out[n] = (int16_t)(((int)sa[n] + (int)sb[n]) / 2);
    free(sa);
    free(sb);
}

void wsjtx_synth_ft4(const int *itone, float f0, float snrdb,
    float xdt, uint32_t seed, int16_t *out)
{
    float pi = 4.0f * atanf(1.0f);
    float twopi = 2.0f * pi;
    float dt = 1.0f / SYNTH_RATE;
    float bt = 1.0f;
    float c = pi * sqrtf(2.0f / logf(2.0f));
    float dphi_peak = twopi / (float)FT4_NSPS;
    float sig = sqrtf(2.0f * 2500.0f / 6000.0f) *
        powf(10.0f, 0.05f * snrdb);
    float *dphi = (float *)calloc(
        (size_t)FT4_NWAVE, sizeof(float));
    float *ctabi = (float *)malloc(
        (size_t)FT4_NTAB * sizeof(float));
    float *wave = (float *)malloc(
        (size_t)FT4_NWAVE * sizeof(float));
    float *full = (float *)malloc(
        (size_t)WSJTX_SYNTH_FT4N * sizeof(float));
    int shift = (int)((xdt + 0.5f) * SYNTH_RATE +
        (xdt + 0.5f >= 0.0f ? 0.5f : -0.5f)) - FT4_NSPS;
    float phi = 0.0f, peak = 0.0f, fac;
    int clean = snrdb >= 90.0f;
    int i, j, k, n;

    if (snrdb > 90.0f)
        sig = 1.0f;
    if (dphi == NULL || ctabi == NULL || wave == NULL ||
        full == NULL) {
        memset(out, 0, (size_t)WSJTX_SYNTH_FT4N * sizeof(*out));
        free(dphi);
        free(ctabi);
        free(wave);
        free(full);
        return;
    }
    for (i = 0; i < FT4_NTAB; i++) {
        float p = (float)i * twopi / (float)FT4_NTAB;

        ctabi[i] = sinf(p);
    }
    for (j = 0; j < FT4_NSYM; j++) {
        int ib = j * FT4_NSPS;

        for (i = 0; i < 3 * FT4_NSPS; i++) {
            float tt = ((float)i + 1.0f - 1.5f * FT4_NSPS) /
                (float)FT4_NSPS;

            dphi[ib + i] += dphi_peak *
                synth_gfsk(bt, tt, c) * (float)itone[j];
        }
    }
    for (i = 0; i < FT4_NWAVE; i++)
        dphi[i] += twopi * f0 * dt;
    for (k = 0; k < FT4_NWAVE; k++) {
        int ti;

        ti = (int)((phi * (float)FT4_NTAB) / twopi);
        if (ti >= FT4_NTAB)
            ti = FT4_NTAB - 1;
        wave[k] = ctabi[ti];
        phi = fmodf(phi + dphi[k], twopi);
    }
    for (i = 0; i < FT4_NSPS; i++) {
        float w = (1.0f - cosf(twopi * (float)i /
            (2.0f * FT4_NSPS))) / 2.0f;

        wave[i] *= w;
        w = (1.0f + cosf(twopi * (float)i /
            (2.0f * FT4_NSPS))) / 2.0f;
        wave[FT4_NWAVE - FT4_NSPS + i] *= w;
    }
    synth_lcg = seed;
    for (n = 0; n < WSJTX_SYNTH_FT4N; n++) {
        int src = (n - shift) % WSJTX_SYNTH_FT4N;
        float v = 0.0f;

        if (src < 0)
            src += WSJTX_SYNTH_FT4N;
        if (src < FT4_NWAVE)
            v = sig * wave[src];
        if (!clean)
            v = (v + synth_noise()) * 100.0f;
        else if (fabsf(v) > peak)
            peak = fabsf(v);
        full[n] = v;
    }
    fac = clean ? 32766.9f / peak : 1.0f;
    for (n = 0; n < WSJTX_SYNTH_FT4N; n++)
        out[n] = (int16_t)synth_quant(full[n] * fac);
    free(dphi);
    free(ctabi);
    free(wave);
    free(full);
}

void wsjtx_synth_ft4mix(const int *itone1, float f1, float snr1,
    const int *itone2, float f2, float snr2, uint32_t seed,
    int16_t *out)
{
    int16_t *sa = (int16_t *)malloc(
        (size_t)WSJTX_SYNTH_FT4N * sizeof(int16_t));
    int16_t *sb = (int16_t *)malloc(
        (size_t)WSJTX_SYNTH_FT4N * sizeof(int16_t));
    int n;

    if (sa == NULL || sb == NULL) {
        memset(out, 0, (size_t)WSJTX_SYNTH_FT4N * sizeof(*out));
        free(sa);
        free(sb);
        return;
    }
    wsjtx_synth_ft4(itone1, f1, snr1, 0.0f, seed, sa);
    wsjtx_synth_ft4(itone2, f2, snr2, 0.0f,
        seed ^ 0x9e3779b9u, sb);
    for (n = 0; n < WSJTX_SYNTH_FT4N; n++)
        out[n] = (int16_t)(((int)sa[n] + (int)sb[n]) / 2);
    free(sa);
    free(sb);
}

static void synth_jt9w(const int *itone, float f0, float snrdb,
    float xdt, float drift, double dfmult, uint32_t seed,
    int16_t *out)
{
    double dt = 1.0 / SYNTH_RATE;
    double twopi = 8.0 * atan(1.0);
    double phi = 0.0;
    double baud = 12000.0 / WSJTX_SYNTH_JT9NSPS * dfmult;
    float sig = sqrtf(2.0f * 2500.0f / 6000.0f) *
        powf(10.0f, 0.05f * snrdb);
    double scale = SYNTH_RMS;
    int n, i, k, isym;

    if (snrdb >= 90.0f) {
        sig = 1.0;
        scale = 32767.0;
    }
    synth_lcg = seed;
    k = (int)((xdt + 1.0f) * SYNTH_RATE);
    for (n = 0; n < WSJTX_SYNTH_N; n++)
        out[n] = 0;
    for (i = 1; i <= WSJTX_SYNTH_N; i++) {
        double freq, dphi;
        float xphi, v;

        isym = (i - 1) / WSJTX_SYNTH_JT9NSPS + 1;
        if (isym > WSJTX_SYNTH_JT9NSYM)
            break;
        freq = f0 + drift * i * dt / 60.0 +
            itone[isym - 1] * baud;
        dphi = twopi * freq * dt;
        phi += dphi;
        if (phi > twopi)
            phi -= twopi;
        xphi = (float)phi;
        v = sig * sinf(xphi);
        if (snrdb < 90.0f)
            v += synth_noise();
        k++;
        if (k >= 1 && k <= WSJTX_SYNTH_N)
            out[k - 1] = (int16_t)synth_quant((float)(scale * v));
    }
}

void wsjtx_synth_jt9(const int *itone, float f0, float snrdb,
    float xdt, float drift, uint32_t seed, int16_t *out)
{
    synth_jt9w(itone, f0, snrdb, xdt, drift, 1.0, seed, out);
}

void wsjtx_synth_jt9w(const int *itone, float f0, float snrdb,
    float xdt, float drift, int nsub, uint32_t seed, int16_t *out)
{
    synth_jt9w(itone, f0, snrdb, xdt, drift,
        (double)(1 << nsub), seed, out);
}

void wsjtx_synth_jt9mix(const int *itone1, float f1, float snr1,
    const int *itone2, float f2, float snr2, uint32_t seed,
    int16_t *out)
{
    int16_t *sa = (int16_t *)malloc(
        (size_t)WSJTX_SYNTH_N * sizeof(int16_t));
    int16_t *sb = (int16_t *)malloc(
        (size_t)WSJTX_SYNTH_N * sizeof(int16_t));
    int n;

    if (sa == NULL || sb == NULL) {
        memset(out, 0, (size_t)WSJTX_SYNTH_N * sizeof(*out));
        free(sa);
        free(sb);
        return;
    }
    wsjtx_synth_jt9(itone1, f1, snr1, 0.0f, 0.0f, seed, sa);
    wsjtx_synth_jt9(itone2, f2, snr2, 0.0f, 0.0f,
        seed ^ 0x9e3779b9u, sb);
    for (n = 0; n < WSJTX_SYNTH_N; n++)
        out[n] = (int16_t)(((int)sa[n] + (int)sb[n]) / 2);
    free(sa);
    free(sb);
}

static int synth_fst4_nsps(int nsec)
{
    switch (nsec) {
    case 15:
        return 720;
    case 30:
        return 1680;
    case 60:
        return 3888;
    case 120:
        return 8200;
    case 300:
        return 21504;
    case 900:
        return 66560;
    case 1800:
        return 134400;
    default:
        return 0;
    }
}

void wsjtx_synth_fst4(const int *itone, int nsec, float f0,
    float snrdb, float xdt, uint32_t seed, int16_t *out)
{
    float pi = 4.0f * atanf(1.0f);
    float twopi = 2.0f * pi;
    float dt = 1.0f / SYNTH_RATE;
    float bt = 2.0f;
    float c = pi * sqrtf(2.0f / logf(2.0f));
    float sig = sqrtf(2.0f * 2500.0f / 6000.0f) *
        powf(10.0f, 0.05f * snrdb);
    int nsps = synth_fst4_nsps(nsec);
    int nmax = nsec * SYNTH_RATE;
    int nwave = WSJTX_SYNTH_FST4NSYM * nsps;
    float dphi_peak;
    float shift_t = xdt + (nsec == 15 ? 0.5f : 1.0f);
    int shift = (int)(shift_t * SYNTH_RATE +
        (shift_t >= 0.0f ? 0.5f : -0.5f));
    float *dphi = NULL, *ctabi = NULL, *wave = NULL;
    float phi = 0.0f, peak = 0.0f, fac;
    int clean = snrdb >= 90.0f;
    int i, j, k, n;

    if (nsps == 0)
        return;
    dphi_peak = twopi / (float)nsps;
    if (snrdb > 90.0f)
        sig = 1.0f;
    dphi = (float *)calloc(
        (size_t)(WSJTX_SYNTH_FST4NSYM + 2) * nsps,
        sizeof(float));
    ctabi = (float *)malloc((size_t)FST4_NTAB * sizeof(float));
    wave = (float *)malloc((size_t)nwave * sizeof(float));
    if (dphi == NULL || ctabi == NULL || wave == NULL) {
        memset(out, 0, (size_t)nmax * sizeof(*out));
        free(dphi);
        free(ctabi);
        free(wave);
        return;
    }
    for (i = 0; i < FST4_NTAB; i++)
        ctabi[i] = sinf((float)i * twopi / (float)FST4_NTAB);
    for (j = 0; j < WSJTX_SYNTH_FST4NSYM; j++) {
        int ib = j * nsps;

        for (i = 0; i < 3 * nsps; i++) {
            float tt = ((float)i + 1.0f - 1.5f * nsps) / nsps;

            dphi[ib + i] += dphi_peak *
                synth_gfsk(bt, tt, c) * (float)itone[j];
        }
    }
    for (i = 0; i < (WSJTX_SYNTH_FST4NSYM + 2) * nsps; i++)
        dphi[i] += twopi * f0 * dt;
    for (k = 0; k < nwave; k++) {
        int ti;

        j = nsps + k;
        ti = (int)((phi * (float)FST4_NTAB) / twopi) &
            (FST4_NTAB - 1);
        wave[k] = ctabi[ti];
        phi += dphi[j];
        if (phi > twopi)
            phi -= twopi;
    }
    for (i = 0; i < nsps / 4; i++) {
        float w = (1.0f - cosf(twopi * (float)i /
            (float)(nsps / 2))) / 2.0f;

        wave[i] *= w;
    }
    k = (WSJTX_SYNTH_FST4NSYM - 1) * nsps + 3 * nsps / 4;
    for (i = 0; i <= nsps / 4; i++) {
        float w = (1.0f + cosf(twopi * (float)i /
            (float)(nsps / 2))) / 2.0f;

        if (k + i < nwave)
            wave[k + i] *= w;
    }
    synth_lcg = seed;
    for (n = 0; n < nmax; n++) {
        int src = n - shift;
        float v = 0.0f;

        if (src >= 0 && src < nwave)
            v = sig * wave[src];
        if (!clean)
            v = (v + synth_noise()) * 100.0f;
        else if (fabsf(v) > peak)
            peak = fabsf(v);
        if (!clean)
            out[n] = (int16_t)synth_quant(v);
        else
            out[n] = 0;
    }
    if (clean) {
        fac = peak > 0.0f ? 32766.9f / peak : 0.0f;
        for (n = 0; n < nmax; n++) {
            int src = n - shift;
            float v = 0.0f;

            if (src >= 0 && src < nwave)
                v = sig * wave[src];
            out[n] = (int16_t)synth_quant(v * fac);
        }
    }
    free(dphi);
    free(ctabi);
    free(wave);
}

void wsjtx_synth_fst4mix(const int *itone1, int nsec, float f1,
    float snr1, const int *itone2, float f2, float snr2,
    uint32_t seed, int16_t *out)
{
    int nmax = nsec * SYNTH_RATE;
    int16_t *sa = (int16_t *)malloc((size_t)nmax * sizeof(*sa));
    int16_t *sb = (int16_t *)malloc((size_t)nmax * sizeof(*sb));
    int n;

    if (sa == NULL || sb == NULL) {
        memset(out, 0, (size_t)nmax * sizeof(*out));
        free(sa);
        free(sb);
        return;
    }
    wsjtx_synth_fst4(itone1, nsec, f1, snr1, 0.0f, seed, sa);
    wsjtx_synth_fst4(itone2, nsec, f2, snr2, 0.0f,
        seed ^ 0x9e3779b9u, sb);
    for (n = 0; n < nmax; n++)
        out[n] = (int16_t)(((int)sa[n] + (int)sb[n]) / 2);
    free(sa);
    free(sb);
}

static void synth_wspr_run(const int *itone, double f0,
    double df, double driftpermin, float snrdb, float start,
    uint32_t seed, int nsps, int nout, int16_t *out)
{
    double dt = 1.0 / SYNTH_RATE;
    double twopi = 8.0 * atan(1.0);
    double phi = 0.0;
    float sig = sqrtf(2.0f * 2500.0f / 6000.0f) *
        powf(10.0f, 0.05f * snrdb);
    double scale = SYNTH_RMS;
    int n, i, k, isym;

    if (snrdb >= 90.0f) {
        sig = 1.0;
        scale = 32767.0;
    }
    synth_lcg = seed;
    k = (int)(start * SYNTH_RATE);
    for (n = 0; n < nout; n++)
        out[n] = 0;
    for (i = 1; i <= WSJTX_SYNTH_WSPRNSYM * nsps; i++) {
        double freq, dphi;
        float xphi, v;

        isym = (i - 1) / nsps + 1;
        freq = f0 + ((double)itone[isym - 1] - 1.5) * df +
            (driftpermin / 60.0) * (i -
            WSJTX_SYNTH_WSPRNSYM * nsps / 2) * dt;
        dphi = twopi * freq * dt;
        phi += dphi;
        if (phi > twopi)
            phi -= twopi;
        xphi = (float)phi;
        v = sig * sinf(xphi);
        if (snrdb < 90.0f)
            v += synth_noise();
        k++;
        if (k >= 1 && k <= nout)
            out[k - 1] = (int16_t)synth_quant((float)(scale * v));
    }
}

void wsjtx_synth_wspr(const int *itone, float f0, float snrdb,
    float xdt, float drift, uint32_t seed, int16_t *out)
{
    synth_wspr_run(itone, f0, 375.0 / 256.0, drift, snrdb,
        xdt + 2.0f, seed, WSJTX_SYNTH_WSPRNSPS,
        WSJTX_SYNTH_WSPRN, out);
}

void wsjtx_synth_wspr15(const int *itone, float f0, float snrdb,
    float xdt, float drift, uint32_t seed, int16_t *out)
{
    synth_wspr_run(itone, 1612.5 + (f0 - 1500.0) / 8.0,
        375.0 / 256.0 / 8.0, drift / 64.0, snrdb,
        xdt + 16.0f, seed, 8 * WSJTX_SYNTH_WSPRNSPS,
        WSJTX_SYNTH_WSPR15N, out);
}

void wsjtx_synth_wsprmix(const int *itone1, float f1, float snr1,
    const int *itone2, float f2, float snr2, uint32_t seed,
    int16_t *out)
{
    int16_t *sa = (int16_t *)malloc(
        (size_t)WSJTX_SYNTH_WSPRN * sizeof(int16_t));
    int16_t *sb = (int16_t *)malloc(
        (size_t)WSJTX_SYNTH_WSPRN * sizeof(int16_t));
    int n;

    if (sa == NULL || sb == NULL) {
        memset(out, 0,
            (size_t)WSJTX_SYNTH_WSPRN * sizeof(*out));
        free(sa);
        free(sb);
        return;
    }
    wsjtx_synth_wspr(itone1, f1, snr1, 0.0f, 0.0f, seed,
        sa);
    wsjtx_synth_wspr(itone2, f2, snr2, 0.0f, 0.0f,
        seed ^ 0x9e3779b9u, sb);
    for (n = 0; n < WSJTX_SYNTH_WSPRN; n++)
        out[n] = (int16_t)(((int)sa[n] + (int)sb[n]) / 2);
    free(sa);
    free(sb);
}

void wsjtx_synth_jt4(const int *itone, int nsubmode, float f0,
    float snrdb, float xdt, float drift, uint32_t seed,
    int16_t *out)
{
    static const int nch[7] = { 1, 2, 4, 9, 18, 36, 72 };
    double dt = 1.0 / SYNTH_RATE;
    double twopi = 8.0 * atan(1.0);
    double phi = 0.0;
    double baud = 12000.0 / WSJTX_SYNTH_JT4NSPS;
    float sig = sqrtf(2.0f * 2500.0f / 6000.0f) *
        powf(10.0f, 0.05f * snrdb);
    double scale = SYNTH_RMS;
    double df;
    int n, i, k, isym;

    if (nsubmode < 0)
        nsubmode = 0;
    if (nsubmode > 6)
        nsubmode = 6;
    df = baud * nch[nsubmode];
    if (snrdb >= 90.0f) {
        sig = 1.0;
        scale = 32767.0;
    }
    synth_lcg = seed;
    k = (int)((xdt + 1.0f) * SYNTH_RATE);
    for (n = 0; n < WSJTX_SYNTH_N; n++)
        out[n] = 0;
    /* The symbol index counts from 1 like the simulator,
     * leaving the first symbol one sample short. */
    for (i = 1; i <= WSJTX_SYNTH_N; i++) {
        double freq, dphi;
        float xphi, v;

        isym = i / WSJTX_SYNTH_JT4NSPS + 1;
        if (isym > WSJTX_SYNTH_JT4NSYM)
            break;
        freq = f0 + drift * i * dt / 60.0 +
            itone[isym - 1] * df;
        dphi = twopi * freq * dt;
        phi += dphi;
        if (phi > twopi)
            phi -= twopi;
        xphi = (float)phi;
        v = sig * sinf(xphi);
        if (snrdb < 90.0f)
            v += synth_noise();
        k++;
        if (k >= 1 && k <= WSJTX_SYNTH_N)
            out[k - 1] = (int16_t)synth_quant((float)(scale * v));
    }
}

void wsjtx_synth_msk144(const int *itone, int nframes, float f0,
    float snrdb, float xdt, uint32_t seed, int16_t *out)
{
    double dt = 1.0 / SYNTH_RATE;
    double twopi = 8.0 * atan(1.0);
    double phi = 0.0;
    float sig = sqrtf(2.0f * 2500.0f / 6000.0f) *
        powf(10.0f, 0.05f * snrdb);
    double scale = SYNTH_RMS;
    int nbits = nframes * WSJTX_SYNTH_MSK144NSYM;
    int n, i, k, isym;

    if (snrdb >= 90.0f) {
        sig = 1.0;
        scale = 32767.0;
    }
    synth_lcg = seed;
    k = (int)((xdt + 1.0f) * SYNTH_RATE);
    for (n = 0; n < WSJTX_SYNTH_MSK144N; n++)
        out[n] = 0;
    for (i = 1; i <= WSJTX_SYNTH_MSK144N; i++) {
        double freq, dphi;
        float xphi, v;

        isym = i / WSJTX_SYNTH_MSK144NSPS + 1;
        if (isym > nbits)
            break;
        freq = f0 + (itone[(isym - 1) % WSJTX_SYNTH_MSK144NSYM] ?
            500.0 : -500.0);
        dphi = twopi * freq * dt;
        phi += dphi;
        if (phi > twopi)
            phi -= twopi;
        xphi = (float)phi;
        v = sig * sinf(xphi);
        if (snrdb < 90.0f)
            v += synth_noise();
        k++;
        if (k >= 1 && k <= WSJTX_SYNTH_MSK144N)
            out[k - 1] = (int16_t)synth_quant((float)(scale * v));
    }
}

void wsjtx_synth_echo(const int *itone, float f0, float fdop,
    float snrdb, int ndf, float fspread, uint32_t seed,
    int16_t *out)
{
    double twopi = 8.0 * atan(1.0);
    double dt = 1.0 / SYNTH_RATE;
    double phi = 0.0;
    float sig = sqrtf(2.0f * 2500.0f / 6000.0f) *
        powf(10.0f, 0.05f * snrdb);
    int n, j;

    if (snrdb >= 90.0f)
        sig = 1.0f;
    synth_lcg = seed;
    n = 0;
    for (j = 0; j < 6; j++) {
        double freq = (double)f0 + (double)fdop +
            (double)(itone[j] * ndf);
        double dphi = twopi * freq * dt;
        int i;

        for (i = 0; i < WSJTX_SYNTH_ECHONSPS; i++) {
            float xphi, v;

            phi += dphi;
            if (phi > twopi)
                phi -= twopi;
            xphi = (float)phi;
            v = sig * sinf(xphi);
            if (snrdb < 90.0f) {
                v += synth_noise();
                out[n++] =
                    (int16_t)synth_quant(100.0f * v);
            } else {
                out[n++] =
                    (int16_t)synth_quant(32767.0f * v);
            }
        }
    }
    {
        int32_t ndop = (int32_t)(fdop >= 0.0f ? fdop + 0.5f :
            fdop - 0.5f);
        int32_t ndopaudio = 0;
        int32_t nfrit = 0;
        float f1 = f0 + fdop;
        float fs = fspread;
        int32_t nd = ndf;
        int i;

        memcpy(out, &ndop, 4);
        memcpy(out + 2, &ndopaudio, 4);
        memcpy(out + 4, &nfrit, 4);
        memcpy(out + 6, &f1, 4);
        memcpy(out + 8, &fs, 4);
        memcpy(out + 10, &nd, 4);
        for (i = 0; i < 6; i++)
            ((uint8_t *)out)[24 + i] = (uint8_t)itone[i];
    }
}

void wsjtx_synth_jtty(const int *itone, int nsym, int nsps,
    float f0, float snrdb, float xdt, uint32_t seed,
    int16_t *out, int nout)
{
    float pi = 4.0f * atanf(1.0f);
    float twopi = 2.0f * pi;
    float dt = 1.0f / SYNTH_RATE;
    float bt = 2.0f;
    float c = pi * sqrtf(2.0f / logf(2.0f));
    float dphi_peak = twopi * (SYNTH_RATE / (float)nsps) * dt;
    float sig = sqrtf(2.0f * 2500.0f / 6000.0f) *
        powf(10.0f, 0.05f * snrdb);
    float *dphi = (float *)calloc((size_t)(nsym + 2) * nsps,
        sizeof(float));
    float *wave = (float *)malloc((size_t)nsym * nsps *
        sizeof(float));
    float *full = (float *)malloc((size_t)nout *
        sizeof(float));
    int shift = (int)(xdt * SYNTH_RATE +
        (xdt >= 0.0f ? 0.5f : -0.5f));
    int nramp = nsps / 8;
    float phi = 0.0f;
    float peak = 0.0f;
    float fac;
    int clean = snrdb >= 90.0f;
    int i, j, n;

    if (snrdb > 90.0f)
        sig = 1.0f;
    if (dphi == NULL || wave == NULL || full == NULL) {
        memset(out, 0, (size_t)nout * sizeof(*out));
        free(dphi);
        free(wave);
        free(full);
        return;
    }
    for (j = 0; j < nsym; j++) {
        int ib = j * nsps;

        for (i = 0; i < 3 * nsps; i++) {
            float tt = ((float)i + 1.0f - 1.5f * nsps) /
                (float)nsps;

            dphi[ib + i] += dphi_peak *
                synth_gfsk(bt, tt, c) * (float)itone[j];
        }
    }
    for (i = 0; i < 2 * nsps; i++) {
        float tt = ((float)(nsps + i) + 1.0f -
            1.5f * nsps) / (float)nsps;

        dphi[i] += dphi_peak * synth_gfsk(bt, tt, c) *
            (float)itone[0];
    }
    for (i = 0; i < 2 * nsps; i++) {
        float tt = ((float)i + 1.0f - 1.5f * nsps) /
            (float)nsps;

        dphi[nsym * nsps + i] += dphi_peak *
            synth_gfsk(bt, tt, c) * (float)itone[nsym - 1];
    }
    for (i = 0; i < (nsym + 2) * nsps; i++)
        dphi[i] += twopi * f0 * dt;
    for (n = 0; n < nsym * nsps; n++) {
        j = nsps + n;
        wave[n] = sinf(phi);
        phi = fmodf(phi + dphi[j], twopi);
        if (phi < 0.0f)
            phi += twopi;
    }
    for (i = 0; i < nramp; i++) {
        float w = (1.0f - cosf(twopi * (float)i /
            (2.0f * (float)nramp))) / 2.0f;

        wave[i] *= w;
        w = (1.0f + cosf(twopi * (float)i /
            (2.0f * (float)nramp))) / 2.0f;
        wave[nsym * nsps - nramp + i] *= w;
    }
    synth_lcg = seed;
    for (n = 0; n < nout; n++) {
        int src = n - shift;
        float v = 0.0f;

        if (src >= 0 && src < nsym * nsps)
            v = sig * wave[src];
        if (!clean)
            v = (v + synth_noise()) * 100.0f;
        else if (fabsf(v) > peak)
            peak = fabsf(v);
        full[n] = v;
    }
    fac = clean ? 32766.9f / peak : 1.0f;
    for (n = 0; n < nout; n++)
        out[n] = (int16_t)synth_quant(full[n] * fac);
    free(dphi);
    free(wave);
    free(full);
}

void wsjtx_synth_jttybb(const int *itone, int nsym, int nss,
    float snrdb, float xdt, uint32_t seed,
    wsjtx_complex_f *out, int nout)
{
    float pi = 4.0f * atanf(1.0f);
    float twopi = 2.0f * pi;
    float dt = 1.0f / 6000.0f;
    float bt = 2.0f;
    float c = pi * sqrtf(2.0f / logf(2.0f));
    float dphi_peak = twopi * (6000.0f / (float)nss) * dt;
    float sig = sqrtf(2.0f * 2500.0f / 6000.0f) *
        powf(10.0f, 0.05f * snrdb);
    float *dphi = (float *)calloc((size_t)(nsym + 2) * nss,
        sizeof(float));
    wsjtx_complex_f *wave = (wsjtx_complex_f *)malloc(
        (size_t)nsym * nss * sizeof(*wave));
    float t = xdt * 6000.0f;
    int shift = (int)floorf(t);
    float frac = t - (float)shift;
    int nramp = nss / 8;
    float phi = 0.0f;
    float peak = 0.0f;
    float fac;
    int clean = snrdb >= 90.0f;
    int i, j, n;

    if (snrdb > 90.0f)
        sig = 1.0f;
    if (dphi == NULL || wave == NULL) {
        memset(out, 0, (size_t)nout * sizeof(*out));
        free(dphi);
        free(wave);
        return;
    }
    for (j = 0; j < nsym; j++) {
        int ib = j * nss;

        for (i = 0; i < 3 * nss; i++) {
            float tt = ((float)i - frac + 1.0f -
                1.5f * nss) / (float)nss;

            dphi[ib + i] += dphi_peak *
                synth_gfsk(bt, tt, c) * (float)itone[j];
        }
    }
    for (i = 0; i < 2 * nss; i++) {
        float tt = ((float)(nss + i) - frac + 1.0f -
            1.5f * nss) / (float)nss;

        dphi[i] += dphi_peak * synth_gfsk(bt, tt, c) *
            (float)itone[0];
    }
    for (i = 0; i < 2 * nss; i++) {
        float tt = ((float)i - frac + 1.0f - 1.5f * nss) /
            (float)nss;

        dphi[nsym * nss + i] += dphi_peak *
            synth_gfsk(bt, tt, c) * (float)itone[nsym - 1];
    }
    for (n = 0; n < nsym * nss; n++) {
        j = nss + n;
        wave[n].re = cosf(phi);
        wave[n].im = sinf(phi);
        phi = fmodf(phi + dphi[j], twopi);
        if (phi < 0.0f)
            phi += twopi;
    }
    for (i = 0; i < nramp; i++) {
        float w = (1.0f - cosf(twopi * (float)i /
            (2.0f * (float)nramp))) / 2.0f;

        wave[i].re *= w;
        wave[i].im *= w;
        w = (1.0f + cosf(twopi * (float)i /
            (2.0f * (float)nramp))) / 2.0f;
        wave[nsym * nss - nramp + i].re *= w;
        wave[nsym * nss - nramp + i].im *= w;
    }
    synth_lcg = seed;
    for (n = 0; n < nout; n++) {
        int src = n - shift;
        float vr = 0.0f;
        float vi = 0.0f;

        if (src >= 0 && src < nsym * nss) {
            vr = sig * wave[src].re;
            vi = sig * wave[src].im;
        }
        if (!clean) {
            float inv = 1.0f / sqrtf(2.0f);

            vr = (vr + synth_noise() * inv) * 100.0f;
            vi = (vi + synth_noise() * inv) * 100.0f;
        } else {
            float m = sqrtf(vr * vr + vi * vi);

            if (m > peak)
                peak = m;
        }
        out[n].re = vr;
        out[n].im = vi;
    }
    fac = clean && peak > 0.0f ? 1.0f / peak : 1.0f;
    if (fac != 1.0f) {
        for (n = 0; n < nout; n++) {
            out[n].re *= fac;
            out[n].im *= fac;
        }
    }
    free(dphi);
    free(wave);
}

void wsjtx_synth_jttymix(const int **tones, const int *nsyms,
    int nsegs, int nsps, const float *f0, const float *snrdb,
    const float *xdt, uint32_t seed, int16_t *out, int nout)
{
    int32_t *acc = (int32_t *)calloc((size_t)nout,
        sizeof(int32_t));
    int16_t *tmp = (int16_t *)malloc((size_t)nout *
        sizeof(int16_t));
    int k, n;

    if (nsegs <= 0) {
        free(acc);
        free(tmp);
        wsjtx_synth_noisen(seed, out, nout);
        return;
    }
    if (acc == NULL || tmp == NULL) {
        memset(out, 0, (size_t)nout * sizeof(*out));
        free(acc);
        free(tmp);
        return;
    }
    for (k = 0; k < nsegs; k++) {
        wsjtx_synth_jtty(tones[k], nsyms[k], nsps, f0[k],
            snrdb[k], xdt[k], seed + (uint32_t)k * 0x9e3779b9u,
            tmp, nout);
        for (n = 0; n < nout; n++)
            acc[n] += tmp[n];
    }
    for (n = 0; n < nout; n++) {
        int v = acc[n] < -32768 ? -32768 :
            acc[n] > 32767 ? 32767 : acc[n];

        out[n] = (int16_t)v;
    }
    free(acc);
    free(tmp);
}

void wsjtx_synth_msk40(const int *itone, int nframes, float f0,
    float snrdb, float xdt, uint32_t seed, int16_t *out)
{
    double dt = 1.0 / SYNTH_RATE;
    double twopi = 8.0 * atan(1.0);
    double phi = 0.0;
    float sig = sqrtf(2.0f * 2500.0f / 6000.0f) *
        powf(10.0f, 0.05f * snrdb);
    double scale = SYNTH_RMS;
    int nbits = nframes * WSJTX_SYNTH_MSK40NSYM;
    int n, i, k, isym;

    if (snrdb >= 90.0f) {
        sig = 1.0;
        scale = 32767.0;
    }
    synth_lcg = seed;
    k = (int)((xdt + 1.0f) * SYNTH_RATE);
    for (n = 0; n < WSJTX_SYNTH_MSK144N; n++)
        out[n] = 0;
    for (i = 1; i <= WSJTX_SYNTH_MSK144N; i++) {
        double freq, dphi;
        float xphi, v;

        isym = i / WSJTX_SYNTH_MSK144NSPS + 1;
        if (isym > nbits)
            break;
        freq = f0 + (itone[(isym - 1) % WSJTX_SYNTH_MSK40NSYM] ?
            500.0 : -500.0);
        dphi = twopi * freq * dt;
        phi += dphi;
        if (phi > twopi)
            phi -= twopi;
        xphi = (float)phi;
        v = sig * sinf(xphi);
        if (snrdb < 90.0f)
            v += synth_noise();
        k++;
        if (k >= 1 && k <= WSJTX_SYNTH_MSK144N)
            out[k - 1] = (int16_t)synth_quant((float)(scale * v));
    }
}

static int synth_js8_params(int nsubmode, int *nsps, float *astart)
{
    switch (nsubmode) {
    case 0:
        *nsps = 1920;
        *astart = 0.5f;
        return 1;
    case 1:
        *nsps = 1200;
        *astart = 0.2f;
        return 1;
    case 2:
        *nsps = 600;
        *astart = 0.1f;
        return 1;
    case 4:
        *nsps = 3840;
        *astart = 0.5f;
        return 1;
    case 8:
        *nsps = 384;
        *astart = 0.1f;
        return 1;
    default:
        return 0;
    }
}

void wsjtx_synth_js8(const int *itone, int nsubmode, float f0,
    float snrdb, float xdt, uint32_t seed, int16_t *out, int nout)
{
    double dt = 1.0 / SYNTH_RATE;
    double twopi = 8.0 * atan(1.0);
    double phi = 0.0;
    float sig = sqrtf(2.0f * 2500.0f / 6000.0f) *
        powf(10.0f, 0.05f * snrdb);
    double scale = SYNTH_RMS;
    double baud;
    float astart;
    int nsps;
    int n, i, k, isym;

    if (!synth_js8_params(nsubmode, &nsps, &astart) || nout <= 0)
        return;
    baud = 12000.0 / nsps;
    if (snrdb >= 90.0f) {
        sig = 1.0f;
        scale = 32767.0;
    }
    synth_lcg = seed;
    k = (int)((xdt + astart) * SYNTH_RATE);
    for (n = 0; n < nout; n++)
        out[n] = 0;
    for (i = 1; i <= WSJTX_SYNTH_JS8NSYM * nsps; i++) {
        double freq, dphi;
        float xphi, v;

        isym = (i - 1) / nsps + 1;
        if (isym > WSJTX_SYNTH_JS8NSYM)
            break;
        freq = f0 + itone[isym - 1] * baud;
        dphi = twopi * freq * dt;
        phi += dphi;
        if (phi > twopi)
            phi -= twopi;
        xphi = (float)phi;
        v = sig * sinf(xphi);
        if (snrdb < 90.0f)
            v += synth_noise();
        k++;
        if (k >= 1 && k <= nout)
            out[k - 1] = (int16_t)synth_quant((float)(scale * v));
    }
}

void wsjtx_synth_js8mix(const int *itone1, int nsubmode, float f1,
    float snr1, const int *itone2, float f2, float snr2,
    uint32_t seed, int16_t *out, int nout)
{
    int16_t *sa = (int16_t *)malloc((size_t)nout * sizeof(int16_t));
    int16_t *sb = (int16_t *)malloc((size_t)nout * sizeof(int16_t));
    int n;

    if (sa == NULL || sb == NULL) {
        memset(out, 0, (size_t)nout * sizeof(*out));
        free(sa);
        free(sb);
        return;
    }
    wsjtx_synth_js8(itone1, nsubmode, f1, snr1, 0.0f, seed, sa,
        nout);
    wsjtx_synth_js8(itone2, nsubmode, f2, snr2, 0.0f,
        seed ^ 0x9e3779b9u, sb, nout);
    for (n = 0; n < nout; n++)
        out[n] = (int16_t)(((int)sa[n] + (int)sb[n]) / 2);
    free(sa);
    free(sb);
}
