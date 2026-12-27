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

    if (t->mode == 3 || t->mode == 4) {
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
        } else {
            wsjtx_mod_fsk_tx(tones, t->nsym, t->nsps,
                12000.0, t->spacing, (double)t->f0,
                (wsjtx_complex_f *)buf);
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
