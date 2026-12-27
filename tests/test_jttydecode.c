/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/jttycode.h>
#include <wsjtx/jttydecode.h>
#include <wsjtx/jttysync.h>
#include "jttydecode_vectors.inc"
#include "jttysync_tones.inc"
#include "synth.h"

#define DEC_NCHUNK ((59 * 384 * 5) / 4)

/* Frame SNR tolerance. Analytic-lib diffs measure
 * under 2.0e-4; TBCC decisions stay exact. */
#define DEC_SNR_TOL 1e-3f

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

static int close_absf(float a, float b, float tol)
{
    float d = a - b;

    if (d < 0.0f)
        d = -d;
    return d <= tol;
}

static void render_case(const struct jttydecode_case *t,
    int16_t *pcm)
{
    if (t->toneset == 3) {
        wsjtx_synth_noisen(t->seed, pcm, DEC_NCHUNK);
        return;
    }
    {
        const int *tones = jttysync_tones1;

        if (t->toneset == 1)
            tones = jttysync_tones2;
        else if (t->toneset == 2)
            tones = jttydecode_badcode;
        wsjtx_synth_jtty(tones, 59, 384, t->f0, t->snrdb,
            t->xdt, t->seed, pcm, DEC_NCHUNK);
    }
}

int main(void)
{
    wsjtx_jttysync_t *sync;
    wsjtx_jttydecode_t *dec;
    wsjtx_jttycode_t *code;
    int16_t *pcm;
    size_t v, n;
    char label[64];

    pcm = malloc(DEC_NCHUNK * sizeof(int16_t));
    sync = wsjtx_jttysync_alloc(384, DEC_NCHUNK);
    dec = wsjtx_jttydecode_alloc(192, DEC_NCHUNK / 2);
    code = wsjtx_jttycode_alloc();
    if (pcm == NULL || sync == NULL || dec == NULL ||
        code == NULL) {
        printf("FAIL alloc\n");
        return 1;
    }
    n = sizeof(jttydecode_cases) / sizeof(jttydecode_cases[0]);
    for (v = 0; v < n; v++) {
        const struct jttydecode_case *t = &jttydecode_cases[v];
        wsjtx_jttyframe_t frame;
        int ok;
        int i;

        render_case(t, pcm);
        wsjtx_jttysync_load(sync, pcm, 200, 2800, 1500.0f,
            50.0f);
        ok = wsjtx_jttydecode_decode(dec, code,
            wsjtx_jttysync_base(sync), t->f1, t->cxdt,
            t->nsync, t->pt, t->pa, t->gate_snr, &frame);
        snprintf(label, sizeof(label), "%s success", t->name);
        check(label, ok == t->success);
        if (!t->success) {
            snprintf(label, sizeof(label), "%s zero",
                t->name);
            ok = frame.decoded[0] == '\0' &&
                frame.trailing_sep == 0 &&
                frame.is_last_frame == 0 &&
                frame.nsymerrs == 0;
            for (i = 0; i < 46; i++)
                ok = ok && frame.tones[i] == 0 &&
                    frame.rx[i] == 0;
            for (i = 0; i < 34; i++)
                ok = ok && frame.payload[i] == 0;
            check(label, ok);
            snprintf(label, sizeof(label), "%s gatesnr",
                t->name);
            check(label, frame.snrdb == t->gate_snr);
            continue;
        }
        snprintf(label, sizeof(label), "%s text", t->name);
        check(label, strcmp(frame.decoded, t->decoded) == 0);
        snprintf(label, sizeof(label), "%s flags", t->name);
        check(label, frame.trailing_sep == t->trailing &&
            frame.is_last_frame == t->is_last);
        snprintf(label, sizeof(label), "%s tones", t->name);
        ok = 1;
        for (i = 0; i < 46; i++)
            ok = ok && frame.tones[i] == t->tones[i];
        check(label, ok);
        snprintf(label, sizeof(label), "%s rx", t->name);
        ok = 1;
        for (i = 0; i < 46; i++)
            ok = ok && frame.rx[i] == t->rx[i];
        check(label, ok);
        snprintf(label, sizeof(label), "%s payload",
            t->name);
        ok = 1;
        for (i = 0; i < 34; i++)
            ok = ok && frame.payload[i] == t->payload[i] - '0';
        check(label, ok);
        snprintf(label, sizeof(label), "%s nerr", t->name);
        check(label, frame.nsymerrs == t->nsymerrs);
        snprintf(label, sizeof(label), "%s snr", t->name);
        check(label, close_absf(frame.snrdb, t->snr,
            DEC_SNR_TOL));
    }
    wsjtx_jttycode_free(code);
    wsjtx_jttydecode_free(dec);
    wsjtx_jttysync_free(sync);
    free(pcm);
    if (fails == 0)
        printf("all ok\n");
    return fails != 0;
}
