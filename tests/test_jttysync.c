/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/jttysync.h>
#include "jttysync_tones.inc"
#include "jttysync_vectors.inc"
#include "synth.h"

#define SY_NCHUNK ((59 * 384 * 5) / 4)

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

static int16_t *pcm;
static int16_t *mix;

static void render_case(const char *name)
{
    if (strcmp(name, "strong") == 0) {
        wsjtx_synth_jtty(jttysync_tones1, 59, 384, 1500.0f,
            10.0f, 0.1f, 7u, pcm, SY_NCHUNK);
    } else if (strcmp(name, "weak") == 0) {
        wsjtx_synth_jtty(jttysync_tones1, 59, 384, 1500.0f,
            -15.0f, 0.1f, 7u, pcm, SY_NCHUNK);
    } else if (strcmp(name, "noise") == 0 ||
        strcmp(name, "narrow") == 0) {
        wsjtx_synth_noisen(7u, pcm, SY_NCHUNK);
    } else if (strcmp(name, "offset") == 0) {
        wsjtx_synth_jtty(jttysync_tones1, 59, 384, 1560.0f,
            5.0f, 0.2f, 7u, pcm, SY_NCHUNK);
    } else if (strcmp(name, "dual") == 0) {
        int n;

        wsjtx_synth_jtty(jttysync_tones1, 59, 384, 1500.0f,
            10.0f, 0.05f, 7u, pcm, SY_NCHUNK);
        wsjtx_synth_jtty(jttysync_tones2, 118, 384, 2100.0f,
            5.0f, 0.3f, 11u, mix, SY_NCHUNK);
        for (n = 0; n < SY_NCHUNK; n++) {
            int v = (int)pcm[n] + (int)mix[n];

            if (v > 32767)
                v = 32767;
            if (v < -32768)
                v = -32768;
            pcm[n] = (int16_t)v;
        }
    } else {
        wsjtx_synth_jtty(jttysync_tones1, 59, 384, 2400.0f,
            10.0f, 0.15f, 7u, pcm, SY_NCHUNK);
    }
}

int main(void)
{
    wsjtx_jttysync_t *sync;
    size_t v, n;
    char label[64];

    pcm = malloc(SY_NCHUNK * sizeof(int16_t));
    mix = malloc(SY_NCHUNK * sizeof(int16_t));
    sync = wsjtx_jttysync_alloc(384, SY_NCHUNK);
    if (pcm == NULL || mix == NULL || sync == NULL) {
        printf("FAIL alloc\n");
        return 1;
    }
    n = sizeof(jttysync_cases) / sizeof(jttysync_cases[0]);
    for (v = 0; v < n; v++) {
        const struct jttysync_case *t = &jttysync_cases[v];
        wsjtx_jttycand_t cand[32];
        int nfa = 200;
        int nfb = 2800;
        int nc, i, ok;

        if (strcmp(t->name, "narrow") == 0) {
            nfa = 1400;
            nfb = 1600;
        }
        render_case(t->name);
        nc = wsjtx_jttysync_sweep(sync, pcm, nfa, nfb,
            1500.0f, 50.0f, 4.6f, cand, 32);
        snprintf(label, sizeof(label), "%s count", t->name);
        check(label, nc >= t->ncand);
        snprintf(label, sizeof(label), "%s rows", t->name);
        ok = 1;
        for (i = 0; i < t->ncand && i < nc; i++)
            ok = ok && cand[i].ichan == t->cand[i].ichan &&
                cand[i].ic == t->cand[i].ic &&
                cand[i].nsync == t->cand[i].nsync;
        check(label, ok);
        snprintf(label, sizeof(label), "%s f1", t->name);
        ok = 1;
        for (i = 0; i < t->ncand && i < nc; i++)
            ok = ok && close_absf(cand[i].f1,
                t->cand[i].f1, 0.06f);
        check(label, ok);
        snprintf(label, sizeof(label), "%s xdt", t->name);
        ok = 1;
        for (i = 0; i < t->ncand && i < nc; i++)
            ok = ok && close_absf(cand[i].xdt,
                t->cand[i].xdt, 0.0006f);
        check(label, ok);
        snprintf(label, sizeof(label), "%s snr", t->name);
        ok = 1;
        for (i = 0; i < t->ncand && i < nc; i++)
            ok = ok && close_absf(cand[i].snrdb,
                t->cand[i].snrdb, 0.06f);
        check(label, ok);
    }
    wsjtx_jttysync_free(sync);
    free(pcm);
    free(mix);
    if (fails == 0)
        printf("all ok\n");
    return fails != 0;
}
