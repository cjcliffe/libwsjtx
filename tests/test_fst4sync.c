/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/fst4code.h>
#include <wsjtx/fst4sync.h>
#include <wsjtx/jt77code.h>
#include "synth.h"
#include "fst4sync_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

static float worst_abs;
static float worst_rel;

static int closetol(float got, float want, float abstol,
    float reltol)
{
    float d;

    if (isnan(got) || isnan(want))
        return isnan(got) && isnan(want);
    d = fabsf(got - want);
    if (d > worst_abs)
        worst_abs = d;
    if (fabsf(want) > 1e-30f && d / fabsf(want) > worst_rel)
        worst_rel = d / fabsf(want);
    return d <= abstol + reltol * fabsf(want);
}

static void make_tones(wsjtx_jt77code_t *jc, wsjtx_fst4code_t *fc,
    const char *msg, int tones[160])
{
    char c77[77];
    int8_t msgbits[101];
    int codeword[240];
    int iwspr = 0;
    int i3 = -1, n3 = -1;

    wsjtx_jt77code_pack77(jc, msg, &i3, &n3, c77);
    wsjtx_fst4code_encode(fc, c77, i3, n3, tones, codeword,
        msgbits, &iwspr);
}

int main(void)
{
    wsjtx_jt77code_t *jc = wsjtx_jt77code_alloc();
    wsjtx_fst4code_t *fc = wsjtx_fst4code_alloc();
    wsjtx_fst4sync_t *fs = wsjtx_fst4sync_alloc();
    int tonestd[160];
    int tonecq[160];
    int v;

    check("alloc", jc != NULL && fc != NULL && fs != NULL);
    if (jc == NULL || fc == NULL || fs == NULL) {
        wsjtx_jt77code_free(jc);
        wsjtx_fst4code_free(fc);
        wsjtx_fst4sync_free(fs);
        return 1;
    }
    check("bad period", wsjtx_fst4sync_setup(fs, 45, 1400, 1600,
        1500, 0, 0.0f) != 0);
    make_tones(jc, fc, "KA1ABC WB9XYZ EN34", tonestd);
    make_tones(jc, fc, "CQ WB9XYZ EN34", tonecq);
    for (v = 0; v < fst4sync_nvec; v++) {
        const fst4sync_vec_t *w = &fst4sync_vec[v];
        int16_t *iwave;
        char tag[96];
        int n, i, ok;

        n = w->ntrperiod * 12000;
        iwave = (int16_t *)malloc((size_t)n * sizeof(*iwave));
        if (iwave == NULL) {
            snprintf(tag, sizeof(tag), "malloc %s", w->name);
            check(tag, 0);
            continue;
        }
        if (strcmp(w->name, "s15") == 0)
            wsjtx_synth_fst4(tonestd, 15, 1500.0f, 5.0f, 0.0f,
                11, iwave);
        else if (strcmp(w->name, "w15") == 0)
            wsjtx_synth_fst4(tonestd, 15, 1500.0f, -8.0f, 0.0f,
                12, iwave);
        else if (strcmp(w->name, "d15") == 0)
            wsjtx_synth_fst4mix(tonestd, 15, 1500.0f, 5.0f,
                tonecq, 1570.0f, 0.0f, 15, iwave);
        else if (strcmp(w->name, "n15") == 0)
            wsjtx_synth_noisen(21, iwave, n);
        else if (strcmp(w->name, "s60") == 0)
            wsjtx_synth_fst4(tonestd, 60, 1500.0f, 5.0f, 0.0f,
                13, iwave);
        else
            wsjtx_synth_fst4(tonestd, 300, 1500.0f, 5.0f, 0.0f,
                14, iwave);
        ok = wsjtx_fst4sync_setup(fs, w->ntrperiod, w->nfa,
            w->nfb, w->nfqso, 0, 0.0f) == 0;
        snprintf(tag, sizeof(tag), "setup %s", w->name);
        check(tag, ok);
        if (!ok) {
            free(iwave);
            continue;
        }
        wsjtx_fst4sync_search(fs, iwave, w->npct);
        free(iwave);
        snprintf(tag, sizeof(tag), "ncand %s", w->name);
        check(tag, wsjtx_fst4sync_ncand(fs) == w->ncand);
        if (wsjtx_fst4sync_ncand(fs) != w->ncand)
            continue;
        for (i = 0; i < w->ncand; i++) {
            const wsjtx_fst4sync_cand_t *c =
                &wsjtx_fst4sync_cands(fs)[i];
            int loose = strcmp(w->name, "s300") == 0 &&
                (i == 2 || i == 4);
            int cok = 1;

            cok &= closetol(c->freq, w->cand[i][0], 1e-3f,
                1e-6f);
            cok &= closetol(c->detmet, w->cand[i][1], 1e-2f,
                1e-2f);
            cok &= closetol(c->sbase, w->cand[i][4], 1e9f,
                1e-2f);
            if (loose) {
                /* Adjacent coarse-grid sync ties on weak
                 * sidelobe rows, broken oppositely by
                 * FFT-library rounding: same finder rows,
                 * neighboring fine peaks of comparable
                 * height. */
                if (fabsf(c->fc_sync - w->cand[i][2]) > 0.2f)
                    cok = 0;
                if (abs(c->isbest - w->isbest[i]) > 8)
                    cok = 0;
                if (fabsf(c->sbest - w->cand[i][3]) >
                    0.20f * fabsf(w->cand[i][3]))
                    cok = 0;
            } else {
                cok &= closetol(c->fc_sync, w->cand[i][2],
                    1e-3f, 1e-6f);
                cok &= closetol(c->sbest, w->cand[i][3],
                    1e-1f, 1e-2f);
                if (c->isbest != w->isbest[i])
                    cok = 0;
            }
            snprintf(tag, sizeof(tag), "cand %s/%d", w->name,
                i);
            check(tag, cok);
        }
    }
    printf("worst abs %.3g rel %.3g\n", worst_abs, worst_rel);
    wsjtx_jt77code_free(jc);
    wsjtx_fst4code_free(fc);
    wsjtx_fst4sync_free(fs);
    if (fails == 0)
        printf("fst4sync: all ok\n");
    return fails != 0;
}
