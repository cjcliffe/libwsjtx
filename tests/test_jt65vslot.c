/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/jt65code.h>
#include <wsjtx/jt65decode.h>
#include <wsjtx/jt65slot.h>
#include <wsjtx/jt65sync.h>
#include "synth.h"
#include "jt65vslot_vectors.inc"

#define SYNC_ABS 1e-3f
#define SYNC_REL 1e-4f
#define DT_ABS 1e-3f
#define DT_REL 1e-4f

static int fails = 0;
static float worst_abs = 0.0f;
static float worst_rel = 0.0f;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

static int closetol(float got, float want, float a, float r)
{
    float d = fabsf(got - want);
    float tol = a + r * fabsf(want);

    if (d > worst_abs)
        worst_abs = d;
    if (fabsf(want) > 1e-6f && d / fabsf(want) > worst_rel)
        worst_rel = d / fabsf(want);
    return d <= tol;
}

static int16_t epcm[WSJTX_SYNTH_N];
static float edd[WSJTX_SYNTH_N];
static jt65vslot_row_t gotrows[8];
static int ngotrows;

static void record_cb(void *ctx, float sync, int snr, float dt, int freq,
    int drift, int nflip, float width, const char *decoded, int ft,
    int qual, int nsmo, int nsum, int minsync)
{
    (void)ctx;
    if (ngotrows < 8) {
        gotrows[ngotrows].sync = sync;
        gotrows[ngotrows].snr = snr;
        gotrows[ngotrows].dt = dt;
        gotrows[ngotrows].freq = freq;
        gotrows[ngotrows].drift = drift;
        gotrows[ngotrows].nflip = nflip;
        gotrows[ngotrows].width = width;
        memcpy(gotrows[ngotrows].decoded, decoded, 22);
        gotrows[ngotrows].decoded[22] = '\0';
        gotrows[ngotrows].ft = ft;
        gotrows[ngotrows].qual = qual;
        gotrows[ngotrows].nsmo = nsmo;
        gotrows[ngotrows].nsum = nsum;
        gotrows[ngotrows].minsync = minsync;
        ngotrows++;
    }
}

static void vslot_case(const jt65vslot_case_t *c)
{
    static const wsjtx_jt65hint_call_t bank[2] = {
        { "W9XYZ", "EN37" },
        { "VE3XYZ", "FN03" }
    };
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    wsjtx_jt65slot_t *slot = wsjtx_jt65slot_alloc();
    wsjtx_jt65slot_opts_t opts;
    int i, k, ok = 1;
    char label[64];

    if (c->kind == 'n') {
        wsjtx_synth_noise(c->seed, epcm);
    } else if (c->kind == 'm') {
        wsjtx_synth_jt65mix(code, c->msg, c->f0, c->snr, c->msg2,
            c->f2, c->snr2, c->seed, epcm);
    } else {
        wsjtx_synth_jt65(code, c->msg, c->f0, c->snr, 0.0f, 0.0f,
            c->seed, c->modemode, epcm);
    }
    for (i = 0; i < WSJTX_SYNTH_N; i++)
        edd[i] = (float)epcm[i];
    memset(&opts, 0, sizeof(opts));
    opts.nf1 = c->nf1;
    opts.nf2 = c->nf2;
    opts.minsync = c->minsync;
    opts.mode65 = c->mode65;
    opts.ntrials = c->ntrials;
    opts.naggressive = c->naggressive;
    opts.npass = c->npass;
    opts.pass_cb = NULL;
    opts.navg = c->navg;
    opts.nutc = c->nutc;
    opts.ntol = c->ntol;
    opts.clearave = c->clearave;
    opts.nfqso = c->nfqso;
    opts.single_decode = c->single;
    opts.bvhf = c->bvhf;
    opts.hint.nhint = c->nhint;
    opts.hint.mycall = c->mycall;
    opts.hint.hiscall = c->hiscall;
    opts.hint.hisgrid = c->hisgrid;
    opts.hint.calls = bank;
    opts.hint.ncalls = 2;
    opts.ap.enable = c->apenable;
    opts.ap.nqsoprogress = c->apnqso;
    opts.ap.mycall = c->mycall;
    opts.ap.hiscall = c->hiscall;
    opts.ap.hisgrid = c->hisgrid;
    ngotrows = 0;
    wsjtx_jt65slot_decode(slot, edd, WSJTX_SYNTH_N, &opts, record_cb,
        NULL);
    if (ngotrows != c->nrows)
        ok = 0;
    worst_abs = 0.0f;
    worst_rel = 0.0f;
    for (k = 0; ok && k < ngotrows && k < c->nrows; k++) {
        const jt65vslot_row_t *g = &gotrows[k];
        const jt65vslot_row_t *w = &c->rows[k];

        if (!closetol(g->sync, w->sync, SYNC_ABS, SYNC_REL))
            ok = 0;
        if (g->snr != w->snr)
            ok = 0;
        if (!closetol(g->dt, w->dt, DT_ABS, DT_REL))
            ok = 0;
        if (g->freq != w->freq || g->drift != w->drift ||
            g->nflip != w->nflip)
            ok = 0;
        if (!closetol(g->width, w->width, SYNC_ABS, SYNC_REL))
            ok = 0;
        if (memcmp(g->decoded, w->decoded, 22) != 0)
            ok = 0;
        if (g->ft != w->ft)
            ok = 0;
        if (g->qual != w->qual &&
            (g->qual < 900 || w->qual < 900) &&
            abs(g->qual - w->qual) > 1)
            ok = 0;
        if (g->nsmo != w->nsmo || g->nsum != w->nsum ||
            g->minsync != w->minsync)
            ok = 0;
    }
    if (!ok) {
        printf("WORST %s: got %d rows want %d (abs %.3g rel %.3g)\n",
            c->name, ngotrows, c->nrows, worst_abs, worst_rel);
        for (k = 0; k < ngotrows; k++) {
            printf("  got %d: sync %.4f snr %d dt %.5f f %d dr %d "
                "fl %d w %.4f '%.22s' ft %d q %d smo %d sum %d "
                "ms %d\n",
                k, gotrows[k].sync, gotrows[k].snr, gotrows[k].dt,
                gotrows[k].freq, gotrows[k].drift,
                gotrows[k].nflip, gotrows[k].width,
                gotrows[k].decoded, gotrows[k].ft, gotrows[k].qual,
                gotrows[k].nsmo, gotrows[k].nsum,
                gotrows[k].minsync);
        }
    }
    snprintf(label, sizeof(label), "jt65vslot %s", c->name);
    check(label, ok);
    wsjtx_jt65slot_free(slot);
    wsjtx_jt65code_free(code);
}

int main(void)
{
    size_t i;

    for (i = 0; i < sizeof(jt65vslot_cases) /
        sizeof(jt65vslot_cases[0]); i++)
        vslot_case(&jt65vslot_cases[i]);
    if (fails == 0)
        printf("jt65vslot: all ok\n");
    return fails ? 1 : 0;
}
