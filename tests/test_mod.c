/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/mod.h>
#include <wsjtx/jt77code.h>
#include <wsjtx/ft8code.h>
#include <wsjtx/ft4code.h>
#include <wsjtx/fst4code.h>
#include <wsjtx/jttycode.h>
#include <wsjtx/jttyfec.h>
#include <wsjtx/ft8slot.h>
#include <wsjtx/ft4slot.h>
#include <wsjtx/fst4slot.h>
#include <wsjtx/jttyslot.h>
#include <wsjtx/jt65code.h>
#include <wsjtx/jt65sync.h>
#include <wsjtx/jt65slot.h>
#include <wsjtx/jt9code.h>
#include <wsjtx/jt9slot.h>
#include <wsjtx/jt4code.h>
#include <wsjtx/jt4slot.h>
#include <wsjtx/q65code.h>
#include <wsjtx/q65slot.h>
#include <wsjtx/msk144code.h>
#include <wsjtx/msk144slot.h>
#include <wsjtx/wsprcode.h>
#include <wsjtx/wsprsync.h>
#include <wsjtx/wsprslot.h>
#include <wsjtx/echocode.h>
#include <wsjtx/echodecode.h>
#include "mod_vectors.inc"
#include "synth.h"

/* Waveform tolerances. GCC measures bit-exact
 * against the oracle and MSVC within 4.1e-9; the
 * slack is libm headroom. */
#define MOD_SAMP_TOL 1e-6f
#define MOD_STAT_TOL 1e-6f
#define MOD_PULSE_TOL 1e-6f

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

static int closef(float a, float b, float tol)
{
    float d = a - b;

    if (d < 0.0f)
        d = -d;
    return d <= tol;
}

/* Bit-exact mirrors of the synth quantizer and LCG
 * noise, for sample comparisons against renders. */

static int trip_quant(float x)
{
    float r = x >= 0.0f ? x + 0.5f : x - 0.5f;

    if (r > 32767.0f)
        r = 32767.0f;
    if (r < -32768.0f)
        r = -32768.0f;
    return (int)r;
}

static uint32_t trip_lcg;

static float trip_noise(void)
{
    uint32_t a, b;

    trip_lcg = 1664525u * trip_lcg + 1013904223u;
    a = trip_lcg >> 16;
    trip_lcg = 1664525u * trip_lcg + 1013904223u;
    b = trip_lcg >> 16;
    return ((int)a + (int)b - 65535) * 0.05f /
        1337.523f;
}

static float trip_sig(float snrdb)
{
    return sqrtf(2.0f * 2500.0f / 6000.0f) *
        powf(10.0f, 0.05f * snrdb);
}

/* Full-scale quantize of a lib paint, mirroring the
 * synth signal-only branch. */

static void trip_clean(const wsjtx_complex_f *wave,
    int n, int shift, int16_t *pcm, int npcm)
{
    int i;

    for (i = 0; i < npcm; i++)
        pcm[i] = 0;
    for (i = 0; i < n; i++)
        pcm[shift + i] = (int16_t)trip_quant(
            (float)(32767.0 * (double)wave[i].im));
}

/* Honest-level paint over LCG noise, mirroring the
 * synth noisy branch. */

static void trip_noisy(const wsjtx_complex_f *wave,
    int n, int shift, float snrdb, uint32_t seed,
    int16_t *pcm, int npcm)
{
    float sig = trip_sig(snrdb);
    int i;

    for (i = 0; i < npcm; i++)
        pcm[i] = 0;
    trip_lcg = seed;
    for (i = 0; i < n; i++) {
        float v = sig * wave[i].im + trip_noise();

        pcm[shift + i] =
            (int16_t)trip_quant(100.0f * v);
    }
}



struct trip_cap {
    int ndec;
    char msg[81];
};

static void trip8_cb(void *ctx, float sync, int nsnr,
    float xdt, float f1, const char msg[38], int nap,
    float qual)
{
    struct trip_cap *c = ctx;

    (void)sync;
    (void)nsnr;
    (void)xdt;
    (void)f1;
    (void)nap;
    (void)qual;
    if (c->ndec == 0)
        memcpy(c->msg, msg, 38);
    c->ndec++;
}

static void trip4_cb(void *ctx, float sync, int nsnr,
    float xdt, float f1, const char msg37[38], int nap,
    float qual)
{
    trip8_cb(ctx, sync, nsnr, xdt, f1, msg37, nap, qual);
}

static void tripf4_cb(void *ctx, int nutc, float sync,
    int nsnr, float xdt, float freq, const char msg[38],
    int nap, float qual, int ntrperiod, float fmid,
    float w50)
{
    (void)nutc;
    (void)ntrperiod;
    (void)fmid;
    (void)w50;
    trip8_cb(ctx, sync, nsnr, xdt, freq, msg, nap, qual);
}

static void trip9_cb(void *ctx, float sync, int snr,
    float dt, float freq, int drift,
    const char decoded[23])
{
    struct trip_cap *c = ctx;

    (void)sync;
    (void)snr;
    (void)dt;
    (void)freq;
    (void)drift;
    if (c->ndec == 0)
        memcpy(c->msg, decoded, 23);
    c->ndec++;
}

static void trip44_cb(void *ctx, int snr, float dt,
    int freq, int have_sync, char sync, int is_deep,
    const char decoded[23], float qual, int ich,
    int is_average, int ave)
{
    struct trip_cap *c = ctx;

    (void)snr;
    (void)dt;
    (void)freq;
    (void)have_sync;
    (void)sync;
    (void)is_deep;
    (void)qual;
    (void)ich;
    (void)is_average;
    (void)ave;
    if (c->ndec == 0)
        memcpy(c->msg, decoded, 23);
    c->ndec++;
}

static void trip65_cb(void *ctx, int nutc, float snr1,
    int nsnr, float dt, float freq, float snr2,
    const char decoded[38], int idec, int nused,
    int ntrperiod)
{
    struct trip_cap *c = ctx;

    (void)nutc;
    (void)snr1;
    (void)nsnr;
    (void)dt;
    (void)freq;
    (void)snr2;
    (void)idec;
    (void)nused;
    (void)ntrperiod;
    if (c->ndec == 0)
        memcpy(c->msg, decoded, 38);
    c->ndec++;
}

static void tripw_cb(void *ctx, float sync, float snr,
    float dt, double freq, const char *message,
    float drift, int ipass, int blocksize,
    int jitter, int decodetype, int nhardmin,
    unsigned int cycles, unsigned int metric)
{
    struct trip_cap *c = ctx;

    (void)sync;
    (void)snr;
    (void)dt;
    (void)freq;
    (void)drift;
    (void)ipass;
    (void)blocksize;
    (void)jitter;
    (void)decodetype;
    (void)nhardmin;
    (void)cycles;
    (void)metric;
    if (c->ndec == 0) {
        size_t n = strlen(message);

        if (n > 80)
            n = 80;
        memcpy(c->msg, message, n);
        c->msg[n] = '\0';
    }
    c->ndec++;
}

static void tripj_cb(void *ctx, int64_t message_id,
    float f1, float start_tsync, int snr, int complete,
    int terminal, const char decoded[81])
{
    struct trip_cap *c = ctx;

    (void)message_id;
    (void)f1;
    (void)start_tsync;
    (void)snr;
    (void)complete;
    if (terminal == WSJTX_JTTYSLOT_COMPLETE &&
        c->ndec == 0)
        memcpy(c->msg, decoded, 81);
    if (terminal == WSJTX_JTTYSLOT_COMPLETE)
        c->ndec++;
}

static void trip_place(float *wave, int nwave, int shift,
    int16_t *pcm)
{
    int i;

    for (i = 0; i < nwave; i++) {
        int v = pcm[shift + i] +
            (int)(wave[i] * 4000.0f);

        if (v < -32768)
            v = -32768;
        if (v > 32767)
            v = 32767;
        pcm[shift + i] = (int16_t)v;
    }
}

static int encode_tones(wsjtx_jt77code_t *jc,
    wsjtx_ft8code_t *c8, wsjtx_ft4code_t *c4,
    wsjtx_fst4code_t *f4, const struct mod_case *t,
    int *tones)
{
    static const int fskpat[8] =
        { 0, 1, 2, 3, 2, 1, 0, 3 };
    char c77[77];
    int i3, n3;
    int i;

    if (t->mode >= 3 && t->mode <= 6) {
        for (i = 0; i < t->nsym; i++)
            tones[i] = fskpat[i];
        return 0;
    }
    wsjtx_jt77code_pack77(jc, t->msg, &i3, &n3, c77);
    if (t->mode == 0) {
        int codeword[174];

        wsjtx_ft8code_encode(c8, c77, tones, codeword);
    } else if (t->mode == 1) {
        int codeword[174];

        wsjtx_ft4code_encode(c4, c77, tones, codeword);
    } else if (t->mode == 2) {
        int codeword[240];
        int8_t msgbits[101];
        int iwspr = 0;

        wsjtx_fst4code_encode(f4, c77, i3, n3, tones,
            codeword, msgbits, &iwspr);
    } else {
        return -1;
    }
    return 0;
}

int main(void)
{
    wsjtx_mod_t *m = wsjtx_mod_alloc();
    wsjtx_jt77code_t *jc = wsjtx_jt77code_alloc();
    wsjtx_ft8code_t *c8 = wsjtx_ft8code_alloc();
    wsjtx_ft4code_t *c4 = wsjtx_ft4code_alloc();
    wsjtx_fst4code_t *f4 = wsjtx_fst4code_alloc();
    wsjtx_jttycode_t *jcj = wsjtx_jttycode_alloc();
    size_t v, n;
    char label[64];
    int tones[160];

    if (m == NULL || jc == NULL || c8 == NULL ||
        c4 == NULL || f4 == NULL || jcj == NULL) {
        printf("FAIL alloc\n");
        return 1;
    }
    n = sizeof(mod_cases) / sizeof(mod_cases[0]);
    for (v = 0; v < n; v++) {
        const struct mod_case *t = &mod_cases[v];
        float *buf;
        double se = 0.0;
        float peak = 0.0f;
        int count;
        int i, ok;

        if (encode_tones(jc, c8, c4, f4, t, tones) != 0) {
            snprintf(label, sizeof(label), "%s encode",
                t->name);
            check(label, 0);
            continue;
        }
        count = t->cmplx ? 2 * t->n : t->n;
        buf = malloc((size_t)count * sizeof(float));
        if (buf == NULL) {
            printf("FAIL alloc\n");
            return 1;
        }
        if (t->mode == 0) {
            wsjtx_mod_ft8wave(m, tones, t->nsym, t->nsps,
                t->fsample, t->f0,
                t->cmplx ? (wsjtx_complex_f *)buf : NULL,
                t->cmplx ? NULL : buf, t->n);
        } else if (t->mode == 1) {
            wsjtx_mod_ft4wave(m, tones, t->nsym, t->nsps,
                t->fsample, t->f0,
                t->cmplx ? (wsjtx_complex_f *)buf : NULL,
                t->cmplx ? NULL : buf);
        } else if (t->mode == 2) {
            wsjtx_mod_fst4wave(m, tones, t->nsym,
                t->nsps, t->fsample, t->hmod, t->f0,
                t->shape,
                t->cmplx ? (wsjtx_complex_f *)buf : NULL,
                t->cmplx ? NULL : buf);
        } else if (t->mode == 3) {
            wsjtx_mod_fsk(tones, t->nsym, t->nsps,
                12000.0, t->spacing, (double)t->f0,
                t->cmplx ? (wsjtx_complex_f *)buf : NULL,
                t->cmplx ? NULL : buf);
        } else if (t->mode == 4) {
            wsjtx_mod_fsk_tx(tones, t->nsym, t->nsps,
                12000.0, t->spacing, (double)t->f0,
                (wsjtx_complex_f *)buf);
        } else if (t->mode == 5) {
            wsjtx_mod_fsk_q(tones, t->nsym, t->nsps,
                12000.0, t->spacing, (double)t->f0,
                (wsjtx_complex_f *)buf);
        } else {
            int got = wsjtx_mod_fsk_frac(tones, t->nsym,
                t->sps, 12000.0, t->spacing,
                (double)t->f0,
                (wsjtx_complex_f *)buf);

            snprintf(label, sizeof(label), "%s count",
                t->name);
            check(label, got == t->n);
        }
        if (t->cmplx) {
            for (i = 0; i < t->n; i++) {
                double mag = sqrt((double)buf[2 * i] *
                    (double)buf[2 * i] +
                    (double)buf[2 * i + 1] *
                    (double)buf[2 * i + 1]);

                se += mag * mag;
                if (mag > peak)
                    peak = (float)mag;
            }
        } else {
            for (i = 0; i < t->n; i++) {
                float a = buf[i] < 0.0f ? -buf[i] :
                    buf[i];

                se += (double)buf[i] * (double)buf[i];
                if (a > peak)
                    peak = a;
            }
        }
        snprintf(label, sizeof(label), "%s rms", t->name);
        check(label, closef((float)sqrt(se / (double)t->n),
            t->rms, MOD_STAT_TOL));
        snprintf(label, sizeof(label), "%s peak",
            t->name);
        check(label, closef(peak, t->peak, MOD_STAT_TOL));
        ok = 1;
        {
            float worst = 0.0f;

            for (i = 0; i < 8; i++) {
                float dh = buf[i] - t->head[i];
                float dtl = buf[count - 8 + i] -
                    t->tail[i];

                if (dh < 0.0f)
                    dh = -dh;
                if (dtl < 0.0f)
                    dtl = -dtl;
                if (dh > worst)
                    worst = dh;
                if (dtl > worst)
                    worst = dtl;
                if (!closef(buf[i], t->head[i],
                    MOD_SAMP_TOL))
                    ok = 0;
                if (!closef(buf[count - 8 + i],
                    t->tail[i], MOD_SAMP_TOL))
                    ok = 0;
            }
            snprintf(label, sizeof(label), "%s ends",
                t->name);
            if (!ok) {
                printf("  %s worst end diff %.3g\n",
                    t->name, worst);
            }
        }
        check(label, ok);
        free(buf);
    }
    n = sizeof(mod_jcases) / sizeof(mod_jcases[0]);
    for (v = 0; v < n; v++) {
        const struct mod_jcase *t = &mod_jcases[v];
        int jtones[59];
        float *buf;
        double se = 0.0;
        float peak = 0.0f;
        int count;
        int i, ok;

        if (t->mode == 5) {
            char mbuf[82];
            char frames[16][35];
            int starts[16];
            int payload[34];

            memcpy(mbuf, t->msg, strlen(t->msg) + 1);
            if (wsjtx_jttycode_pack(jcj, mbuf, 0, 1,
                frames, starts) < 1) {
                snprintf(label, sizeof(label), "%s pack",
                    t->name);
                check(label, 0);
                continue;
            }
            for (i = 0; i < 34; i++)
                payload[i] = frames[0][i] - '0';
            wsjtx_jttyfec_frame(payload, jtones);
        } else {
            for (i = 0; i < 59; i++)
                jtones[i] = i % 4;
        }
        count = t->cmplx ? 2 * t->n : t->n;
        buf = malloc((size_t)count * sizeof(float));
        if (buf == NULL) {
            printf("FAIL alloc\n");
            return 1;
        }
        wsjtx_mod_jttywave(m, jtones, 59, t->nss, t->f1,
            t->cmplx ? (wsjtx_complex_f *)buf : NULL,
            t->cmplx ? NULL : buf);
        if (t->cmplx) {
            for (i = 0; i < t->n; i++) {
                double mag = sqrt((double)buf[2 * i] *
                    (double)buf[2 * i] +
                    (double)buf[2 * i + 1] *
                    (double)buf[2 * i + 1]);

                se += mag * mag;
                if (mag > peak)
                    peak = (float)mag;
            }
        } else {
            for (i = 0; i < t->n; i++) {
                float a = buf[i] < 0.0f ? -buf[i] :
                    buf[i];

                se += (double)buf[i] * (double)buf[i];
                if (a > peak)
                    peak = a;
            }
        }
        snprintf(label, sizeof(label), "%s rms",
            t->name);
        check(label, closef(
            (float)sqrt(se / (double)t->n), t->rms,
            MOD_STAT_TOL));
        snprintf(label, sizeof(label), "%s peak",
            t->name);
        check(label, closef(peak, t->peak,
            MOD_STAT_TOL));
        ok = 1;
        for (i = 0; i < 8; i++) {
            if (!closef(buf[i], t->head[i],
                MOD_SAMP_TOL))
                ok = 0;
            if (!closef(buf[count - 8 + i], t->tail[i],
                MOD_SAMP_TOL))
                ok = 0;
        }
        snprintf(label, sizeof(label), "%s ends",
            t->name);
        check(label, ok);
        free(buf);
    }
    n = sizeof(mod_pulses) / sizeof(mod_pulses[0]);
    for (v = 0; v < n; v++) {
        float got = wsjtx_mod_gfsk_pulse(mod_pulses[v].bt,
            mod_pulses[v].t);

        snprintf(label, sizeof(label), "pulse %d",
            (int)v);
        check(label, closef(got, mod_pulses[v].v,
            MOD_PULSE_TOL));
    }
    {
        wsjtx_ft8slot_t *slot = wsjtx_ft8slot_alloc();
        wsjtx_ft8slot_opts_t opts;
        static int tones8[79];
        static float wave[79 * 1920];
        static int16_t pcm8[180000];
        struct trip_cap cap;
        char c77[77];
        int i3, n3;
        int codeword[174];

        memset(&cap, 0, sizeof(cap));
        wsjtx_synth_noisen(4242u, pcm8, 180000);
        wsjtx_jt77code_pack77(jc, "CQ K1ABC FN42", &i3,
            &n3, c77);
        wsjtx_ft8code_encode(c8, c77, tones8, codeword);
        wsjtx_mod_ft8wave(m, tones8, 79, 1920, 12000.0f,
            1500.0f, NULL, wave, 79 * 1920);
        trip_place(wave, 79 * 1920, 6000, pcm8);
        memset(&opts, 0, sizeof(opts));
        opts.ndepth = 2;
        opts.nfa = 100;
        opts.nfb = 3000;
        opts.napwid = 20;
        check("trip ft8 rc", slot != NULL &&
            wsjtx_ft8slot_decode(slot, pcm8, &opts,
                trip8_cb, NULL, &cap) == 0);
        check("trip ft8 text", cap.ndec == 1 &&
            strncmp(cap.msg, "CQ K1ABC FN42", 12) == 0);
        wsjtx_ft8slot_free(slot);
    }
    {
        wsjtx_ft4slot_t *slot = wsjtx_ft4slot_alloc();
        wsjtx_ft4slot_opts_t o;
        static int tones4[103];
        static float wave[105 * 576];
        static int16_t pcm4[WSJTX_FT4SLOT_NMAX];
        struct trip_cap cap;
        char c77[77];
        int i3, n3;
        int codeword[174];

        memset(&cap, 0, sizeof(cap));
        wsjtx_synth_noisen(4242u, pcm4,
            WSJTX_FT4SLOT_NMAX);
        wsjtx_jt77code_pack77(jc, "K1ABC W9XYZ R-09",
            &i3, &n3, c77);
        wsjtx_ft4code_encode(c4, c77, tones4, codeword);
        wsjtx_mod_ft4wave(m, tones4, 103, 576, 12000.0f,
            1500.0f, NULL, wave);
        trip_place(wave, 105 * 576, 6000, pcm4);
        memset(&o, 0, sizeof(o));
        o.ndepth = 2;
        o.nfa = 100;
        o.nfb = 3000;
        check("trip ft4 text",
            slot != NULL &&
            wsjtx_ft4slot_decode(slot, pcm4, &o, trip4_cb,
                NULL, &cap) == 1 &&
            cap.ndec == 1 &&
            strncmp(cap.msg, "K1ABC W9XYZ R-09", 14) == 0);
        wsjtx_ft4slot_free(slot);
    }
    {
        wsjtx_fst4slot_t *slot = wsjtx_fst4slot_alloc();
        wsjtx_fst4slot_opts_t opts;
        static int tonesf4[160];
        static float wave[160 * 720 + 1];
        static int16_t pcmf[15 * 12000];
        struct trip_cap cap;
        char c77[77];
        int i3, n3;
        int codeword[240];
        int8_t msgbits[101];
        int iwspr = 0;

        memset(&cap, 0, sizeof(cap));
        wsjtx_synth_noisen(4242u, pcmf, 15 * 12000);
        wsjtx_jt77code_pack77(jc, "CQ K1ABC FN42", &i3,
            &n3, c77);
        wsjtx_fst4code_encode(f4, c77, i3, n3, tonesf4,
            codeword, msgbits, &iwspr);
        wsjtx_mod_fst4wave(m, tonesf4, 160, 720, 12000.0f,
            1, 1525.0f, 1, NULL, wave);
        trip_place(wave, 160 * 720 + 1, 6000, pcmf);
        memset(&opts, 0, sizeof(opts));
        opts.ndepth = 2;
        opts.nexp = 768;
        opts.nutc = 123456;
        opts.ntrperiod = 15;
        opts.nfa = 1400;
        opts.nfb = 1600;
        opts.nfqso = 1500;
        opts.ntol = 10;
        check("trip fst4 rc", slot != NULL &&
            wsjtx_fst4slot_decode(slot, pcmf, &opts,
                tripf4_cb, NULL, &cap) == 0);
        check("trip fst4 text", cap.ndec == 1 &&
            strncmp(cap.msg, "CQ K1ABC FN42", 12) == 0);
        wsjtx_fst4slot_free(slot);
    }
    {
        wsjtx_fst4slot_t *slot = wsjtx_fst4slot_alloc();
        wsjtx_fst4slot_opts_t opts;
        static int tonesw[160];
        static float wavew[160 * 8200 + 1];
        static int16_t pcmw[120 * 12000];
        struct trip_cap cap;
        char c77[77];
        int i3, n3;
        int codeword[240];
        int8_t msgbits[101];
        int iwspr = 0;

        memset(&cap, 0, sizeof(cap));
        wsjtx_synth_noisen(4242u, pcmw, 120 * 12000);
        wsjtx_jt77code_pack77(jc, "K1ABC FN42 33", &i3,
            &n3, c77);
        check("trip fst4w pack", i3 == 0 && n3 == 6);
        wsjtx_fst4code_encode(f4, c77, i3, n3, tonesw,
            codeword, msgbits, &iwspr);
        check("trip fst4w wpath", iwspr == 1);
        wsjtx_mod_fst4wave(m, tonesw, 160, 8200,
            12000.0f, 1, 1500.0f, 1, NULL, wavew);
        trip_place(wavew, 160 * 8200 + 1, 12000, pcmw);
        memset(&opts, 0, sizeof(opts));
        opts.ndepth = 2;
        opts.nexp = 768;
        opts.nutc = 123456;
        opts.ntrperiod = 120;
        opts.nfa = 1400;
        opts.nfb = 1600;
        opts.nfqso = 1500;
        opts.ntol = 10;
        opts.iwspr = 1;
        opts.mycall = "KA1ABC";
        opts.hiscall = "WB9XYZ";
        check("trip fst4w rc", slot != NULL &&
            wsjtx_fst4slot_decode(slot, pcmw, &opts,
                tripf4_cb, NULL, &cap) == 0);
        check("trip fst4w text", cap.ndec == 1 &&
            strncmp(cap.msg, "K1ABC FN42 33", 12) == 0);
        wsjtx_fst4slot_free(slot);
    }
    {
        wsjtx_jttyslot_t *slot = wsjtx_jttyslot_alloc();
        wsjtx_jttyslot_opts_t opts;
        static int payload[34];
        static int full[59];
        static float wave6[59 * 160];
        static int16_t pcmj[47200];
        struct trip_cap cap;
        char mbuf[82];
        char frames[16][35];
        int starts[16];
        int i;

        memset(&cap, 0, sizeof(cap));
        wsjtx_synth_noisen(4242u, pcmj, 47200);
        memcpy(mbuf, "CQ K1ABC CQ", 12);
        check("trip jtty pack",
            wsjtx_jttycode_pack(jcj, mbuf, 0, 1, frames,
                starts) == 1);
        for (i = 0; i < 34; i++)
            payload[i] = frames[0][i] - '0';
        wsjtx_jttyfec_frame(payload, full);
        wsjtx_mod_jttywave(m, full, 59, 160, 1500.0f,
            NULL, wave6);
        for (i = 0; i < 59 * 160; i++) {
            float lo = wave6[i];
            float hi = wave6[i + 1 < 59 * 160 ? i + 1 :
                i];
            int a = pcmj[1200 + 2 * i] +
                (int)(lo * 4000.0f);
            int b = pcmj[1200 + 2 * i + 1] +
                (int)((lo + hi) * 2000.0f);

            if (a < -32768)
                a = -32768;
            if (a > 32767)
                a = 32767;
            if (b < -32768)
                b = -32768;
            if (b > 32767)
                b = 32767;
            pcmj[1200 + 2 * i] = (int16_t)a;
            pcmj[1200 + 2 * i + 1] = (int16_t)b;
        }
        memset(&opts, 0, sizeof(opts));
        opts.nsps = 320;
        opts.nfa = 200;
        opts.nfb = 2800;
        opts.f0 = 1500.0f;
        opts.ftol = 100.0f;
        opts.smin = 4.6f;
        check("trip jtty rc", slot != NULL &&
            wsjtx_jttyslot_decode(slot, pcmj, 47200,
                &opts, tripj_cb, &cap) == 0);
        check("trip jtty text", cap.ndec == 1 &&
            strcmp(cap.msg, "CQ K1ABC CQ") == 0);
        wsjtx_jttyslot_free(slot);
    }
    {
        wsjtx_jt65code_t *code65 = wsjtx_jt65code_alloc();
        char msgsent[23];
        int itone[126];
        int itype = -1;
        int i, ok;

        check("gen65 alloc", code65 != NULL);
        if (code65 != NULL) {
            wsjtx_jt65code_gen(code65,
                mod_gen65_single.msg, 0, msgsent,
                itone, &itype);
            check("gen65 itype",
                itype == mod_gen65_single.itype);
            check("gen65 sent",
                memcmp(msgsent, mod_gen65_single.sent,
                22) == 0);
            ok = 1;
            for (i = 0; i < 126; i++) {
                if (itone[i] !=
                    mod_gen65_single.itone[i])
                    ok = 0;
            }
            check("gen65 tones", ok);
            for (i = 0; i < 126; i++)
                itone[i] = -999;
            wsjtx_jt65code_gen(code65,
                mod_gen65_single.msg, 1, msgsent,
                itone, &itype);
            ok = 1;
            for (i = 0; i < 126; i++) {
                if (itone[i] != -999)
                    ok = 0;
            }
            check("gen65 ichk", ok);
            wsjtx_jt65code_gen(code65, "@1500", 0,
                msgsent, itone, &itype);
            check("gen65 at", itone[0] == 1500);
            wsjtx_jt65code_gen(code65, "@ZZZ", 0,
                msgsent, itone, &itype);
            check("gen65 atbad", itone[0] == 1000);
            wsjtx_jt65code_gen(code65, "RRR", 0,
                msgsent, itone, &itype);
            ok = itype == 7;
            for (i = 0; i < 126 && ok; i++) {
                if (itone[i] !=
                    ((i / 4) & 1 ? 30 : 0))
                    ok = 0;
            }
            check("gen65 shorthand", ok &&
                memcmp(msgsent, "RRR", 3) == 0);
            wsjtx_jt65code_gen(code65, "@-500", 0,
                msgsent, itone, &itype);
            check("gen65 atneg", itone[0] == -500);
            wsjtx_jt65code_gen(code65, "@12X", 0,
                msgsent, itone, &itype);
            check("gen65 atjunk", itone[0] == 1000);
            wsjtx_jt65code_gen(code65, "@ 99", 0,
                msgsent, itone, &itype);
            check("gen65 atblank", itone[0] == 99);
            wsjtx_jt65code_gen(code65, "  K1ABC W9XYZ",
                0, msgsent, itone, &itype);
            check("gen65 blanks", itype == 6 &&
                memcmp(msgsent, "1ABC W9XYZ",
                10) == 0);
            {
                static int plain[126], flip[126];
                int itype2 = -1;

                wsjtx_jt65code_gen(code65,
                    "KA1ABC WB9XYZ EN34", 0, msgsent,
                    plain, &itype);
                wsjtx_jt65code_gen(code65,
                    "KA1ABC WB9XYZ OOO", 0, msgsent,
                    flip, &itype2);
                ok = itype == 1 && itype2 == 1;
                for (i = 0; i < 126 && ok; i++) {
                    if ((flip[i] == 0) ==
                        (plain[i] == 0))
                        ok = 0;
                }
                check("gen65 ooo", ok);
            }
            wsjtx_jt65code_free(code65);
        }
    }
    {
        static wsjtx_complex_f cout[8];
        static const int tones8[2] = { 0, 1 };

        wsjtx_mod_fsk(NULL, 2, 4, 12000.0, 100.0,
            1500.0, cout, NULL);
        wsjtx_mod_fsk(tones8, 0, 4, 12000.0, 100.0,
            1500.0, cout, NULL);
        wsjtx_mod_fsk(tones8, 2, 0, 12000.0, 100.0,
            1500.0, cout, NULL);
        wsjtx_mod_fsk(tones8, 2, 4, 12000.0, 100.0,
            1500.0, NULL, NULL);
        wsjtx_mod_fsk_tx(NULL, 2, 4, 12000.0, 100.0,
            1500.0, cout);
        wsjtx_mod_fsk_tx(tones8, 0, 4, 12000.0,
            100.0, 1500.0, cout);
        wsjtx_mod_fsk_tx(tones8, 2, 0, 12000.0,
            100.0, 1500.0, cout);
        wsjtx_mod_fsk_q(NULL, 2, 4, 12000.0, 100.0,
            1500.0, cout);
        wsjtx_mod_fsk_q(tones8, 0, 4, 12000.0,
            100.0, 1500.0, cout);
        wsjtx_mod_fsk_q(tones8, 2, 0, 12000.0,
            100.0, 1500.0, cout);
        check("trip guards",
            wsjtx_mod_fsk_frac(NULL, 2, 4458.0,
            12000.0, 100.0, 1500.0, cout) == 0 &&
            wsjtx_mod_fsk_frac(tones8, 0, 4458.0,
            12000.0, 100.0, 1500.0, cout) == 0 &&
            wsjtx_mod_fsk_frac(tones8, 2, 0.0,
            12000.0, 100.0, 1500.0, cout) == 0);
        wsjtx_mod_ft8wave(NULL, tones8, 2, 4,
            12000.0f, 1500.0f, NULL, (float *)cout,
            8);
        wsjtx_mod_ft8wave(m, NULL, 2, 4, 12000.0f,
            1500.0f, NULL, (float *)cout, 8);
        wsjtx_mod_ft8wave(m, tones8, 0, 4, 12000.0f,
            1500.0f, NULL, (float *)cout, 8);
        wsjtx_mod_ft8wave(m, tones8, 2, 0, 12000.0f,
            1500.0f, NULL, (float *)cout, 8);
        wsjtx_mod_ft8wave(m, tones8, 2, 4, 12000.0f,
            1500.0f, NULL, NULL, 8);
        wsjtx_mod_ft8wave(m, tones8, 2, 4, 12000.0f,
            1500.0f, NULL, (float *)cout, 0);
        wsjtx_mod_ft4wave(m, NULL, 2, 4, 12000.0f,
            1500.0f, NULL, (float *)cout);
        wsjtx_mod_ft4wave(m, tones8, 2, 4, 12000.0f,
            1500.0f, NULL, NULL);
        wsjtx_mod_ft4wave(m, tones8, 0, 4, 12000.0f,
            1500.0f, NULL, (float *)cout);
        wsjtx_mod_ft4wave(m, tones8, 2, 0, 12000.0f,
            1500.0f, NULL, (float *)cout);
        wsjtx_mod_fst4wave(NULL, tones8, 2, 4,
            12000.0f, 1, 1500.0f, 1, NULL,
            (float *)cout);
        wsjtx_mod_fst4wave(m, NULL, 2, 4, 12000.0f,
            1, 1500.0f, 1, NULL, (float *)cout);
        wsjtx_mod_fst4wave(m, tones8, 2, 4, 12000.0f,
            1, 1500.0f, 1, NULL, NULL);
        wsjtx_mod_fst4wave(m, tones8, 0, 4, 12000.0f,
            1, 1500.0f, 1, NULL, (float *)cout);
        wsjtx_mod_fst4wave(m, tones8, 2, 0, 12000.0f,
            1, 1500.0f, 1, NULL, (float *)cout);
    }
    {
        static float full[79 * 1920];
        static float part[79 * 1920];
        static int itone79[79];
        char c77[77];
        int codeword[174];
        int i3, n3;

        wsjtx_jt77code_pack77(jc, "CQ K1ABC FN42",
            &i3, &n3, c77);
        wsjtx_ft8code_encode(c8, c77, itone79,
            codeword);
        wsjtx_mod_ft8wave(m, itone79, 79, 1920,
            12000.0f, 1500.0f, NULL, full,
            79 * 1920);
        wsjtx_mod_ft8wave(m, itone79, 79, 1920,
            12000.0f, 1500.0f, NULL, part,
            79 * 1920 + 100);
        check("trip ft8 clamp",
            memcmp(full, part, sizeof(full)) == 0);
        wsjtx_mod_ft8wave(m, itone79, 79, 1920,
            12000.0f, 1500.0f, NULL, part,
            79 * 1920 / 2);
        check("trip ft8 short",
            memcmp(full + 240, part + 240,
            sizeof(full) / 2 -
            240 * sizeof(float)) == 0);
    }
    {
        wsjtx_jt65code_t *code65 =
            wsjtx_jt65code_alloc();
        wsjtx_jt65sync_t *sync = wsjtx_jt65sync_alloc();
        wsjtx_jt65slot_t *slot = wsjtx_jt65slot_alloc();
        static int itone[126];
        static wsjtx_complex_f wave[126 * 4460];
        static int16_t mine[WSJTX_SYNTH_N];
        static int16_t want[WSJTX_SYNTH_N];
        static float edd[WSJTX_SYNTH_N];
        wsjtx_jt65sync_pattern_t pat;
        wsjtx_jt65sync_cand_t ca[300];
        wsjtx_jt65slot_one_t one;
        char msgsent[23];
        float ratio = 2500.0f / (12000 / 2.0f);
        float sig = sqrtf(2.0f * ratio) *
            powf(10.0f, 0.05f * -15.0f);
        int itype = -1;
        int nsamp, ncand, i;

        check("trip jt65 alloc",
            code65 != NULL && sync != NULL &&
            slot != NULL);
        if (code65 == NULL || sync == NULL ||
            slot == NULL) {
            check("trip jt65 exact", 0);
            check("trip jt65 sync", 0);
            check("trip jt65 text", 0);
            wsjtx_jt65code_free(code65);
            wsjtx_jt65sync_free(sync);
            wsjtx_jt65slot_free(slot);
        } else {
            wsjtx_jt65code_gen(code65,
                "KA1ABC WB9XYZ EN34", 0, msgsent,
                itone, &itype);
            nsamp = wsjtx_mod_fsk_frac(itone, 126,
                12000.0 / (11025.0 / 4096.0),
                12000.0, 11025.0 / 4096.0, 1500.0,
                wave);
            for (i = 0; i < WSJTX_SYNTH_N; i++)
                mine[i] = 0;
            trip_lcg = 999u;
            for (i = 0; i < nsamp; i++) {
                float vv = sig * wave[i].im +
                    trip_noise();

                mine[12000 + i] =
                    (int16_t)trip_quant(100.0f * vv);
            }
            wsjtx_synth_jt65(code65,
                "KA1ABC WB9XYZ EN34", 1500.0f,
                -15.0f, 0.0f, 0.0f, 999u, 1, want);
            check("trip jt65 exact",
                memcmp(mine, want,
                sizeof(mine)) == 0);
            for (i = 0; i < WSJTX_SYNTH_N; i++)
                edd[i] = (float)mine[i];
            wsjtx_jt65sync_setup(&pat);
            wsjtx_jt65sync_symspec(sync, edd,
                WSJTX_SYNTH_N);
            ncand = wsjtx_jt65sync_search(sync, &pat,
                200, 4000, 2.5f, 0, 0, ca, 300);
            {
                int best = -1;

                for (i = 0; i < ncand; i++) {
                    if (fabsf(ca[i].freq - 1500.0f) <
                        10.0f && (best < 0 ||
                        ca[i].sync > ca[best].sync))
                        best = i;
                }
                check("trip jt65 sync", best >= 0);
                if (best >= 0) {
                    wsjtx_jt65slot_oneshot(slot, edd,
                        WSJTX_SYNTH_N,
                        wsjtx_jt65sync_ref(sync),
                        ca[best].freq, ca[best].dt,
                        1, 1, 1000, 10, 0.0f, 0,
                        600, NULL, NULL, &one);
                    check("trip jt65 text",
                        one.dec.nft == 1 &&
                        memcmp(one.dec.decoded,
                        "KA1ABC WB9XYZ EN34",
                        18) == 0);
                } else {
                    check("trip jt65 text", 0);
                }
            }
            wsjtx_jt65code_free(code65);
            wsjtx_jt65sync_free(sync);
            wsjtx_jt65slot_free(slot);
        }
    }
    {
        wsjtx_jt65code_t *code65 =
            wsjtx_jt65code_alloc();
        wsjtx_jt9slot_t *slot = wsjtx_jt9slot_alloc();
        wsjtx_jt9slot_opts_t opts;
        static int itone[85];
        static wsjtx_complex_f wave[85 * 6912];
        static int16_t mine[WSJTX_SYNTH_N];
        static int16_t want[WSJTX_SYNTH_N];
        struct trip_cap cap;
        char msgsent[23];
        int itype = -1;

        memset(&cap, 0, sizeof(cap));
        check("trip jt9 alloc",
            code65 != NULL && slot != NULL);
        if (code65 == NULL || slot == NULL) {
            check("trip jt9 exact", 0);
            check("trip jt9 text", 0);
        } else {
            wsjtx_jt9code_gen9(code65,
                "KA1ABC WB9XYZ EN34", 0, msgsent,
                itone, &itype);
            wsjtx_mod_fsk_tx(itone, 85, 6912,
                12000.0, 12000.0 / 6912.0, 1400.0,
                wave);
            trip_clean(wave, 85 * 6912, 12000,
                mine, WSJTX_SYNTH_N);
            wsjtx_synth_jt9(itone, 1400.0f, 100.0f,
                0.0f, 0.0f, 7u, want);
            check("trip jt9 exact",
                memcmp(mine, want,
                sizeof(mine)) == 0);
            trip_noisy(wave, 85 * 6912, 12000,
                -15.0f, 7u, mine, WSJTX_SYNTH_N);
            memset(&opts, 0, sizeof(opts));
            opts.nfqso = 1500;
            opts.ntol = 20;
            opts.nfa = 200;
            opts.nfsplit = 2700;
            opts.nfb = 4000;
            opts.ndepth = 1;
            opts.nmode = 9;
            check("trip jt9 rc",
                wsjtx_jt9slot_decode(slot, mine,
                WSJTX_SYNTH_N, &opts, trip9_cb,
                &cap) == 0);
            check("trip jt9 text", cap.ndec == 1 &&
                memcmp(cap.msg,
                "KA1ABC WB9XYZ EN34", 18) == 0);
        }
        wsjtx_jt65code_free(code65);
        wsjtx_jt9slot_free(slot);
    }
    {
        wsjtx_jt65code_t *code65 =
            wsjtx_jt65code_alloc();
        wsjtx_jt4slot_t *slot = wsjtx_jt4slot_alloc();
        wsjtx_jt4slot_opts_t opts;
        static int itone[206];
        static wsjtx_complex_f wave[206 * 2742];
        static int16_t mine[WSJTX_SYNTH_N];
        static int16_t want[WSJTX_SYNTH_N];
        struct trip_cap cap;
        char msgsent[23];
        int itype = -1;

        memset(&cap, 0, sizeof(cap));
        check("trip jt4 alloc",
            code65 != NULL && slot != NULL);
        if (code65 == NULL || slot == NULL) {
            check("trip jt4 exact", 0);
            check("trip jt4 text", 0);
        } else {
            wsjtx_jt4code_gen4(code65,
                "KA1ABC WB9XYZ EN34", 0, msgsent,
                itone, &itype);
            wsjtx_mod_fsk_q(itone, 206, 2742,
                12000.0, 12000.0 / 2742.0, 1500.0,
                wave);
            trip_clean(wave, 206 * 2742 - 1, 12000,
                mine, WSJTX_SYNTH_N);
            wsjtx_synth_jt4(itone, 0, 1500.0f,
                100.0f, 0.0f, 0.0f, 7u, want);
            check("trip jt4 exact",
                memcmp(mine, want,
                sizeof(mine)) == 0);
            trip_noisy(wave, 206 * 2742 - 1, 12000,
                0.0f, 7u, mine, WSJTX_SYNTH_N);
            memset(&opts, 0, sizeof(opts));
            opts.nfqso = 1500;
            opts.ntol = 100;
            opts.minsync = 1;
            opts.ndepth = 1;
            opts.nutc = 1200;
            opts.mycall = "KA1ABC";
            opts.hiscall = "WB9XYZ";
            opts.hisgrid = "EN34";
            check("trip jt4 rc",
                wsjtx_jt4slot_decode(slot, mine,
                WSJTX_SYNTH_N, &opts, trip44_cb,
                &cap, NULL, NULL) == 0);
            check("trip jt4 text", cap.ndec == 1 &&
                memcmp(cap.msg,
                "KA1ABC WB9XYZ EN34", 18) == 0);
        }
        wsjtx_jt65code_free(code65);
        wsjtx_jt4slot_free(slot);
    }
    {
        wsjtx_q65code_t *qc = wsjtx_q65code_alloc();
        wsjtx_q65slot_t *slot = wsjtx_q65slot_alloc();
        wsjtx_q65slot_opts_t opts;
        static int itone[85];
        static wsjtx_complex_f wave[85 * 3600];
        static int16_t mine[30 * 12000];
        static int16_t want[30 * 12000];
        struct trip_cap cap;
        char c77[77];
        int i3 = -1, n3 = -1;

        memset(&cap, 0, sizeof(cap));
        check("trip q65 alloc",
            qc != NULL && slot != NULL);
        if (qc == NULL || slot == NULL) {
            check("trip q65 exact", 0);
            check("trip q65 text", 0);
        } else {
            wsjtx_jt77code_pack77(jc, "CQ K1ABC FN42",
                &i3, &n3, c77);
            wsjtx_q65code_encode(qc, c77, itone,
                NULL, NULL);
            wsjtx_mod_fsk_q(itone, 85, 3600,
                12000.0, 12000.0 / 3600.0, 1500.0,
                wave);
            trip_clean(wave, 85 * 3600 - 1, 6000,
                mine, 30 * 12000);
            wsjtx_synth_q65(itone, 30, 1, 1500.0f,
                100.0f, 0.0f, 0.0f, 0, 7u, want);
            check("trip q65 exact",
                memcmp(mine, want,
                sizeof(mine)) == 0);
            trip_noisy(wave, 85 * 3600 - 1, 6000,
                -10.0f, 7u, mine, 30 * 12000);
            memset(&opts, 0, sizeof(opts));
            opts.ntrperiod = 30;
            opts.nfqso = 1500;
            opts.ntol = 100;
            opts.ndepth = 1;
            opts.nfa = 200;
            opts.nfb = 4000;
            opts.clearave = 1;
            opts.mycall = "K1ABC";
            opts.hiscall = "W9XYZ";
            opts.hisgrid = "FN42";
            check("trip q65 rc",
                wsjtx_q65slot_decode(slot, mine,
                30 * 12000, &opts, trip65_cb, NULL,
                &cap) == 0);
            check("trip q65 text", cap.ndec == 1 &&
                memcmp(cap.msg, "CQ K1ABC FN42",
                12) == 0);
        }
        wsjtx_q65code_free(qc);
        wsjtx_q65slot_free(slot);
    }
    {
        wsjtx_msk144code_t *mc =
            wsjtx_msk144code_alloc();
        wsjtx_msk144slot_t *slot =
            wsjtx_msk144slot_alloc();
        static int itone[144];
        static int frames[8 * 144];
        static wsjtx_complex_f wave[8 * 144 * 6];
        static int16_t mine[WSJTX_SYNTH_MSK144N];
        static int16_t want[WSJTX_SYNTH_MSK144N];
        char msgsent[38];
        int itype = -1;
        int i, k, found;

        check("trip msk alloc",
            mc != NULL && slot != NULL);
        if (mc == NULL || slot == NULL) {
            check("trip msk exact", 0);
            check("trip msk text", 0);
        } else {
            wsjtx_msk144code_genmsk(mc, jc,
                "KA1ABC WB9XYZ EN37", 0, msgsent,
                itone, &itype);
            for (i = 0; i < 8 * 144; i++)
                frames[i] = itone[i % 144];
            wsjtx_mod_fsk_q(frames, 8 * 144, 6,
                12000.0, 1000.0, 1000.0, wave);
            trip_clean(wave, 8 * 144 * 6 - 1, 12000,
                mine, WSJTX_SYNTH_MSK144N);
            wsjtx_synth_msk144(itone, 8, 1500.0f,
                100.0f, 0.0f, 7u, want);
            check("trip msk exact",
                memcmp(mine, want,
                sizeof(mine)) == 0);
            trip_noisy(wave, 8 * 144 * 6 - 1, 12000,
                10.0f, 7u, mine,
                WSJTX_SYNTH_MSK144N);
            found = 0;
            for (k = 0; k < 6 && !found; k++) {
                char line[WSJTX_MSK144SLOT_LINE_LEN];
                float tsec = (float)(k * 3584) /
                    12000.0f;

                wsjtx_msk144slot_decode(slot, jc,
                    mine + k * 3584, 120000, tsec,
                    100, 1500, 2, "KA1ABC",
                    "WB9XYZ", 0, 0, 1, line);
                if (strstr(line,
                    "KA1ABC WB9XYZ EN37") != NULL)
                    found = 1;
            }
            check("trip msk text", found);
        }
        wsjtx_msk144code_free(mc);
        wsjtx_msk144slot_free(slot);
    }
    {
        wsjtx_wsprsync_t *sc = wsjtx_wsprsync_alloc();
        wsjtx_wsprslot_t *slot = wsjtx_wsprslot_alloc();
        wsjtx_wsprslot_opts_t opts;
        static int itone[162];
        static wsjtx_complex_f wave[162 * 8192];
        static int16_t mine[WSJTX_SYNTH_WSPRN];
        static int16_t want[WSJTX_SYNTH_WSPRN];
        static float idat[WSJTX_WSPR_NFFT2];
        static float qdat[WSJTX_WSPR_NFFT2];
        struct trip_cap cap;
        int i, npoints, worst;

        memset(&cap, 0, sizeof(cap));
        check("trip wspr alloc",
            sc != NULL && slot != NULL);
        if (sc == NULL || slot == NULL) {
            check("trip wspr near", 0);
            check("trip wspr text", 0);
        } else {
            /* The (tone - 1.5) centering folds into
             * f0 here, a different rounding tree
             * than the synth, so samples agree to
             * a quantizer step rather than bit
             * for bit. */
            double df = 375.0 / 256.0;

            check("trip wspr tones",
                wsjtx_wsprcode_channel_symbols(
                "K1ABC FN42 33", itone) != 0);
            wsjtx_mod_fsk_tx(itone, 162, 8192,
                12000.0, df, 1540.0 - 1.5 * df,
                wave);
            trip_clean(wave, 162 * 8192, 24000,
                mine, WSJTX_SYNTH_WSPRN);
            wsjtx_synth_wspr(itone, 1540.0f, 100.0f,
                0.0f, 0.0f, 11u, want);
            worst = 0;
            for (i = 0; i < WSJTX_SYNTH_WSPRN; i++) {
                int d = (int)mine[i] - (int)want[i];

                if (d < 0)
                    d = -d;
                if (d > worst)
                    worst = d;
            }
            check("trip wspr near", worst <= 1);
            trip_noisy(wave, 162 * 8192, 24000,
                -5.0f, 11u, mine,
                WSJTX_SYNTH_WSPRN);
            npoints = wsjtx_wsprsync_condition(sc,
                mine, idat, qdat);
            memset(&opts, 0, sizeof(opts));
            opts.fmin = -110.0f;
            opts.fmax = 110.0f;
            opts.npasses = 3;
            opts.subtraction = 1;
            opts.ndepth = -1;
            opts.maxcycles = 10000u;
            opts.bias = 0.45f;
            wsjtx_wsprslot_decode(slot, idat, qdat,
                npoints, &opts, tripw_cb, &cap);
            check("trip wspr text", cap.ndec == 1 &&
                strcmp(cap.msg,
                "K1ABC FN42 33") == 0);
        }
        wsjtx_wsprsync_free(sc);
        wsjtx_wsprslot_free(slot);
    }
    {
        wsjtx_echodecode_t *dec =
            wsjtx_echodecode_alloc();
        static int itone[6];
        static wsjtx_complex_f wave[6 * 4096];
        static int16_t mine[WSJTX_SYNTH_ECHON];
        static int16_t want[WSJTX_SYNTH_ECHON];
        wsjtx_echoparam_t p;
        char rxcall[7];
        int i;

        check("trip echo alloc", dec != NULL);
        if (dec == NULL) {
            check("trip echo exact", 0);
            check("trip echo text", 0);
        } else {
            wsjtx_echocode_gen("K1JT", itone);
            wsjtx_mod_fsk_tx(itone, 6, 4096,
                12000.0, 10.0, 1500.0, wave);
            trip_clean(wave, 6 * 4096, 0, mine,
                WSJTX_SYNTH_ECHON);
            wsjtx_synth_echo(itone, 1500.0f, 0.0f,
                100.0f, 10, 0.0f, 7u, want);
            check("trip echo exact", memcmp(mine + 15,
                want + 15, sizeof(mine) -
                15 * sizeof(int16_t)) == 0);
            trip_noisy(wave, 6 * 4096, 0, 10.0f, 7u,
                mine, WSJTX_SYNTH_ECHON);
            memset(&p, 0, sizeof(p));
            p.f1 = 1500.0f;
            p.ndf = 10;
            for (i = 0; i < 6; i++)
                p.itone[i] = itone[i];
            wsjtx_echocode_save(&p, mine);
            wsjtx_echodecode_run(dec, mine, 0,
                rxcall);
            check("trip echo text",
                memcmp(rxcall, "K1JT  ", 6) == 0);
            wsjtx_echodecode_free(dec);
        }
    }
    wsjtx_mod_free(m);
    wsjtx_jt77code_free(jc);
    wsjtx_ft8code_free(c8);
    wsjtx_ft4code_free(c4);
    wsjtx_fst4code_free(f4);
    wsjtx_jttycode_free(jcj);
    if (fails != 0)
        return 1;
    printf("mod: all ok\n");
    return 0;
}
