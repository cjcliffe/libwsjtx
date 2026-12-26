/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/jt65code.h>
#include <wsjtx/jt9code.h>
#include <wsjtx/jt9slot.h>
#include "synth.h"
#include "jt9slot_vectors.inc"
#include "jt9slotw_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

/* Slot tolerances. End-to-end diffs measure under 8e-6
 * on sync, 2e-9 on dt, and 4e-4 Hz on freq; snr, drift,
 * and messages match exactly. */
#define SYNC_ABS 1e-4f
#define DT_ABS 1e-6f
#define FREQ_ABS 2e-3f

typedef struct {
    float sync, dt, freq;
    int snr, drift;
    char msg[23];
} got_row_t;

static got_row_t got[8];
static int ngot;

static void collect(void *ctx, float sync, int snr, float dt,
    float freq, int drift, const char decoded[23])
{
    (void)ctx;
    if (ngot < 8) {
        got[ngot].sync = sync;
        got[ngot].snr = snr;
        got[ngot].dt = dt;
        got[ngot].freq = freq;
        got[ngot].drift = drift;
        memcpy(got[ngot].msg, decoded, 23);
        ngot++;
    }
}

static int16_t pcm[WSJTX_SYNTH_N];

static void slot_case(const char *name, const jt9slot_vec_t *v)
{
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    wsjtx_jt9slot_t *s = wsjtx_jt9slot_alloc();
    wsjtx_jt9slot_opts_t opts;
    char msgsent[23];
    int itone[85], itone2[85], itype, i, rc;
    char label[64];

    wsjtx_jt9code_gen9(code, v->msg, 0, msgsent, itone, &itype);
    if (v->msg2 == NULL) {
        wsjtx_synth_jt9(itone, v->f0, v->snr, v->xdt, 0.0f,
            v->seed, pcm);
    } else {
        wsjtx_jt9code_gen9(code, v->msg2, 0, msgsent, itone2,
            &itype);
        wsjtx_synth_jt9mix(itone, v->f0, v->snr, itone2,
            v->f02, v->snr2, v->seed, pcm);
    }
    memset(&opts, 0, sizeof(opts));
    opts.nfqso = v->nfqso;
    opts.ntol = v->ntol;
    opts.nfa = v->nfa;
    opts.nfsplit = v->nfsplit;
    opts.nfb = v->nfb;
    opts.ndepth = v->ndepth;
    opts.nmode = v->nmode;
    opts.nagain = 0;
    ngot = 0;
    rc = wsjtx_jt9slot_decode(s, pcm, WSJTX_SYNTH_N, &opts,
        collect, NULL);
    snprintf(label, sizeof(label), "%s rc", name);
    check(label, rc == 0);
    snprintf(label, sizeof(label), "%s nrows", name);
    check(label, ngot == v->nrows);
    for (i = 0; i < ngot && i < v->nrows; i++) {
        snprintf(label, sizeof(label), "%s row%d sync", name,
            i);
        check(label,
            fabsf(got[i].sync - v->row[i].sync) <= SYNC_ABS);
        snprintf(label, sizeof(label), "%s row%d snr", name,
            i);
        check(label, got[i].snr == v->row[i].snr);
        snprintf(label, sizeof(label), "%s row%d dt", name,
            i);
        check(label, fabsf(got[i].dt - v->row[i].dt) <=
            DT_ABS);
        snprintf(label, sizeof(label), "%s row%d freq", name,
            i);
        check(label, fabsf(got[i].freq - v->row[i].freq) <=
            FREQ_ABS);
        snprintf(label, sizeof(label), "%s row%d drift", name,
            i);
        check(label, got[i].drift == v->row[i].drift);
        snprintf(label, sizeof(label), "%s row%d msg", name,
            i);
        check(label, memcmp(got[i].msg, v->row[i].msg, 22) ==
            0);
    }
    wsjtx_jt9slot_free(s);
    wsjtx_jt65code_free(code);
}

static void wslot_case(const char *name,
    const jt9slotw_vec_t *v)
{
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    wsjtx_jt9slot_t *s = wsjtx_jt9slot_alloc();
    wsjtx_jt9slot_opts_t opts;
    char msgsent[23];
    int itone[85], itype, rc;
    char label[64];

    wsjtx_jt9code_gen9(code, v->msg, 0, msgsent, itone, &itype);
    wsjtx_synth_jt9w(itone, v->f0, v->snr, 0.0f, 0.0f,
        v->nsub, v->seed, pcm);
    memset(&opts, 0, sizeof(opts));
    opts.nfqso = v->nfqso;
    opts.ntol = v->ntol;
    opts.nfa = 200;
    opts.nfsplit = 2700;
    opts.nfb = 4000;
    opts.ndepth = 1;
    opts.nmode = 9;
    opts.nagain = 0;
    opts.nsubmode = v->nsub;
    ngot = 0;
    rc = wsjtx_jt9slot_decode(s, pcm, WSJTX_SYNTH_N, &opts,
        collect, NULL);
    snprintf(label, sizeof(label), "%s rc", name);
    check(label, rc == 0);
    snprintf(label, sizeof(label), "%s nrows", name);
    check(label, ngot == 1);
    if (ngot == 1) {
        snprintf(label, sizeof(label), "%s sync", name);
        check(label, fabsf(got[0].sync - v->sync) <= SYNC_ABS);
        snprintf(label, sizeof(label), "%s snr", name);
        check(label, got[0].snr == v->snr_rep);
        snprintf(label, sizeof(label), "%s dt", name);
        check(label, fabsf(got[0].dt - v->dt) <= DT_ABS);
        snprintf(label, sizeof(label), "%s freq", name);
        check(label, fabsf(got[0].freq - v->freq) <= FREQ_ABS);
        snprintf(label, sizeof(label), "%s drift", name);
        check(label, got[0].drift == v->drift);
        snprintf(label, sizeof(label), "%s msg", name);
        check(label, memcmp(got[0].msg, v->dec, 22) == 0);
    }
    wsjtx_jt9slot_free(s);
    wsjtx_jt65code_free(code);
}

int main(void)
{
    wsjtx_jt9slot_t *s = wsjtx_jt9slot_alloc();
    wsjtx_jt9slot_opts_t opts;
    int i;

    slot_case("single", &jt9slot_v_single);
    slot_case("weak1", &jt9slot_v_weak1);
    slot_case("weak3", &jt9slot_v_weak3);
    slot_case("mixed", &jt9slot_v_mixed);
    slot_case("narrow", &jt9slot_v_narrow);
    slot_case("xdt", &jt9slot_v_xdt);
    wslot_case("w1s", &jt9slotw_v_w1s);
    wslot_case("w1n", &jt9slotw_v_w1n);
    wslot_case("w2s", &jt9slotw_v_w2s);
    wslot_case("w2n", &jt9slotw_v_w2n);
    wslot_case("w3s", &jt9slotw_v_w3s);
    wslot_case("w3n", &jt9slotw_v_w3n);
    memset(&opts, 0, sizeof(opts));
    opts.nfqso = 1500;
    opts.ntol = 20;
    opts.nfa = 200;
    opts.nfsplit = 2700;
    opts.nfb = 4000;
    opts.ndepth = 1;
    opts.nmode = 9;
    for (i = 0; i < WSJTX_SYNTH_N; i++)
        pcm[i] = 0;
    check("short input",
        wsjtx_jt9slot_decode(s, pcm, 1000, &opts, collect,
            NULL) == -1);
    opts.nmode = 8;
    check("bad mode",
        wsjtx_jt9slot_decode(s, pcm, WSJTX_SYNTH_N, &opts,
            collect, NULL) == -1);
    wsjtx_jt9slot_free(s);
    if (fails == 0)
        printf("jt9slot: all ok\n");
    return fails ? 1 : 0;
}
