/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/jt4code.h>
#include <wsjtx/jt4slot.h>
#include <wsjtx/jt65code.h>
#include "synth.h"
#include "jt4slot_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

/* Slot tolerances. End-to-end drift measures under 2e-6
 * on dt and qual and under 2e-5 on average sync; the
 * integer fields and messages match exactly. */
#define DT_ABS 1e-5f
#define QUAL_ABS 1e-4f
#define AVG_ABS 1e-4f

typedef struct {
    int snr, freq, hs, deep, ich, avg, ave;
    char sync;
    float dt, qual;
    char msg[23];
} got_row_t;

typedef struct {
    int used, utc, freq, flip;
    float sync, dt;
} got_avg_t;

static got_row_t got[4];
static int ngot;
static got_avg_t gavg[5];
static int ngavg;

static void collect(void *ctx, int snr, float dt, int freq,
    int have_sync, char sync, int is_deep,
    const char decoded[23], float qual, int ich,
    int is_average, int ave)
{
    (void)ctx;
    if (ngot < 4) {
        got[ngot].snr = snr;
        got[ngot].freq = freq;
        got[ngot].hs = have_sync;
        got[ngot].deep = is_deep;
        got[ngot].ich = ich;
        got[ngot].avg = is_average;
        got[ngot].ave = ave;
        got[ngot].sync = sync;
        got[ngot].dt = dt;
        got[ngot].qual = qual;
        memcpy(got[ngot].msg, decoded, 23);
        ngot++;
    }
}

static void collect_avg(void *ctx, int used, int utc,
    float sync, float dt, int freq, int flip)
{
    (void)ctx;
    if (ngavg < 5) {
        gavg[ngavg].used = used;
        gavg[ngavg].utc = utc;
        gavg[ngavg].freq = freq;
        gavg[ngavg].flip = flip;
        gavg[ngavg].sync = sync;
        gavg[ngavg].dt = dt;
        ngavg++;
    }
}

static int16_t pcm[WSJTX_SYNTH_N];

static void slot_case(const jt4slot_vec_t *v)
{
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    wsjtx_jt4slot_t *s = wsjtx_jt4slot_alloc();
    wsjtx_jt4slot_opts_t opts;
    char msgsent[23];
    int itone[206], itype, p, i, rc;
    char label[64];

    memset(&opts, 0, sizeof(opts));
    opts.nfqso = v->nfqso;
    opts.ntol = v->ntol;
    opts.minsync = v->minsync;
    opts.minw = v->minw;
    opts.ndepth = v->ndepth;
    opts.nsubmode = v->nsubmode;
    opts.clearave = v->clearave;
    opts.mycall = v->mycall;
    opts.hiscall = v->hiscall;
    opts.hisgrid = v->hisgrid;
    if (v->deep) {
        opts.call3 = jt4slot_call3;
        opts.ncall3 = jt4slot_ncall3;
    }
    for (p = 0; p < v->npass; p++) {
        const jt4slot_pass_t *pass = &v->pass[p];

        if (pass->noise) {
            wsjtx_synth_noise(pass->seed, pcm);
        } else {
            wsjtx_jt4code_gen4(code, pass->msg, 0, msgsent,
                itone, &itype);
            wsjtx_synth_jt4(itone, pass->nsubmode, pass->f0,
                pass->snr, pass->xdt, 0.0f, pass->seed,
                pcm);
        }
        opts.nutc = pass->nutc;
        ngot = 0;
        ngavg = 0;
        rc = wsjtx_jt4slot_decode(s, pcm, WSJTX_SYNTH_N,
            &opts, collect, NULL, collect_avg, NULL);
        snprintf(label, sizeof(label), "%s p%d rc", v->name,
            p);
        check(label, rc == 0);
        snprintf(label, sizeof(label), "%s p%d navg",
            v->name, p);
        check(label, ngavg == pass->navg);
        for (i = 0; i < ngavg && i < pass->navg; i++) {
            snprintf(label, sizeof(label), "%s p%d a%d",
                v->name, p, i);
            check(label,
                gavg[i].used == pass->avg[i].used &&
                gavg[i].utc == pass->avg[i].utc &&
                gavg[i].freq == pass->avg[i].freq &&
                gavg[i].flip == pass->avg[i].flip &&
                fabsf(gavg[i].sync - pass->avg[i].sync) <=
                    AVG_ABS &&
                fabsf(gavg[i].dt - pass->avg[i].dt) <=
                    DT_ABS);
        }
        snprintf(label, sizeof(label), "%s p%d nrows",
            v->name, p);
        check(label, ngot == pass->nrows);
        for (i = 0; i < ngot && i < pass->nrows; i++) {
            snprintf(label, sizeof(label), "%s p%d r%d",
                v->name, p, i);
            check(label,
                got[i].snr == pass->row[i].snr &&
                got[i].freq == pass->row[i].freq &&
                got[i].hs == pass->row[i].hs &&
                got[i].deep == pass->row[i].deep &&
                got[i].ich == pass->row[i].ich &&
                got[i].avg == pass->row[i].avg &&
                got[i].ave == pass->row[i].ave &&
                got[i].sync == pass->row[i].sync &&
                fabsf(got[i].dt - pass->row[i].dt) <=
                    DT_ABS &&
                fabsf(got[i].qual - pass->row[i].qual) <=
                    QUAL_ABS &&
                memcmp(got[i].msg, pass->row[i].msg, 23) ==
                    0);
        }
    }
    wsjtx_jt4slot_free(s);
    wsjtx_jt65code_free(code);
}

static void bad_opts(void)
{
    wsjtx_jt4slot_t *s = wsjtx_jt4slot_alloc();
    wsjtx_jt4slot_opts_t opts;
    int rc;

    memset(&opts, 0, sizeof(opts));
    wsjtx_synth_noise(13u, pcm);
    rc = wsjtx_jt4slot_decode(s, pcm, WSJTX_SYNTH_N - 30000,
        &opts, NULL, NULL, NULL, NULL);
    check("short input", rc == -1);
    opts.nsubmode = 7;
    rc = wsjtx_jt4slot_decode(s, pcm, WSJTX_SYNTH_N, &opts,
        NULL, NULL, NULL, NULL);
    check("bad submode", rc == -1);
    opts.nsubmode = 0;
    opts.minw = 7;
    rc = wsjtx_jt4slot_decode(s, pcm, WSJTX_SYNTH_N, &opts,
        NULL, NULL, NULL, NULL);
    check("bad minw", rc == -1);
    opts.minw = 0;
    opts.ncall3 = 1;
    rc = wsjtx_jt4slot_decode(s, pcm, WSJTX_SYNTH_N, &opts,
        NULL, NULL, NULL, NULL);
    check("null call3", rc == -1);
    wsjtx_jt4slot_free(s);
}

int main(void)
{
    int i;

    for (i = 0; i < jt4slot_nvecs; i++)
        slot_case(jt4slot_vecs[i]);
    bad_opts();
    if (fails == 0)
        printf("jt4slot: all ok\n");
    return fails != 0;
}
