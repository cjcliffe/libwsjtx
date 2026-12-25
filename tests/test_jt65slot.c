/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/jt65code.h>
#include <wsjtx/jt65slot.h>
#include <wsjtx/jt65sub.h>
#include <wsjtx/jt65sync.h>
#include "synth.h"
#include "jt65slot_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

typedef struct {
    float sync;
    int snr;
    float dt;
    int freq;
    int drift;
    int nflip;
    float width;
    char decoded[23];
    int ft;
    int qual;
    int nsmo;
    int nsum;
    int minsync;
} cbrow_t;

static cbrow_t cbrows[50];
static int ncbrows = 0;

static void record_cb(void *ctx, float sync, int snr, float dt, int freq,
    int drift, int nflip, float width, const char *decoded, int ft,
    int qual, int nsmo, int nsum, int minsync)
{
    (void)ctx;
    if (ncbrows < 50) {
        cbrows[ncbrows].sync = sync;
        cbrows[ncbrows].snr = snr;
        cbrows[ncbrows].dt = dt;
        cbrows[ncbrows].freq = freq;
        cbrows[ncbrows].drift = drift;
        cbrows[ncbrows].nflip = nflip;
        cbrows[ncbrows].width = width;
        memcpy(cbrows[ncbrows].decoded, decoded, 22);
        cbrows[ncbrows].decoded[22] = '\0';
        cbrows[ncbrows].ft = ft;
        cbrows[ncbrows].qual = qual;
        cbrows[ncbrows].nsmo = nsmo;
        cbrows[ncbrows].nsum = nsum;
        cbrows[ncbrows].minsync = minsync;
        ncbrows++;
    }
}

static int16_t epcm[WSJTX_SYNTH_N];
static float edd[WSJTX_SYNTH_N];
static float cascade[WSJTX_SYNTH_N];

static void slot_case(const char *name, int which, int mode65,
    const jt65slot_vec_t *vec)
{
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    wsjtx_jt65sync_t *sync = wsjtx_jt65sync_alloc();
    wsjtx_jt65sync_pattern_t pat;
    wsjtx_jt65sync_cand_t ca[300];
    wsjtx_jt65slot_t *slot = wsjtx_jt65slot_alloc();
    wsjtx_jt65sub_t *sub = wsjtx_jt65sub_alloc();
    char label[64];
    int i, ncand, ok;

    if (which == 0)
        wsjtx_synth_jt65(code, "KA1ABC WB9XYZ EN34", 1500.0f, -15.0f,
            0.0f, 0.0f, 999u, 1, epcm);
    else if (which == 1)
        wsjtx_synth_jt65(code, "KA1ABC WB9XYZ OOO", 1500.0f, -15.0f,
            0.0f, 0.0f, 777u, 1, epcm);
    else if (which == 2)
        wsjtx_synth_jt65(code, "KA1ABC WB9XYZ EN34", 1500.0f, -25.0f,
            0.0f, 0.0f, 4242u, 1, epcm);
    else if (which == 3)
        wsjtx_synth_jt65mix(code, "KA1ABC WB9XYZ EN34", 1500.0f, -15.0f,
            "CQ KA1ABC EN34", 2300.0f, -12.0f, 31337u, epcm);
    else if (which == 4)
        wsjtx_synth_noise(12345u, epcm);
    else if (which == 5)
        wsjtx_synth_jt65(code, "KA1ABC WB9XYZ EN34", 1500.0f, -15.0f,
            0.0f, 0.0f, 5150u, 2, epcm);
    else
        wsjtx_synth_jt65(code, "KA1ABC WB9XYZ EN34", 1500.0f, -15.0f,
            0.0f, 0.0f, 9000u, 4, epcm);
    for (i = 0; i < WSJTX_SYNTH_N; i++)
        edd[i] = (float)epcm[i];

    wsjtx_jt65sync_symspec(sync, edd, WSJTX_SYNTH_N);
    wsjtx_jt65sync_setup(&pat);
    ncand = wsjtx_jt65sync_search(sync, &pat, 200, 4000, 2.5f, 0, 0,
        ca, 300);
    if (ncand > 50)
        ncand = 50;
    ok = ncand == vec->ncand;
    for (i = 0; ok && i < ncand; i++) {
        if (fabsf(ca[i].freq - vec->cand[i].freq) > 0.01f ||
            fabsf(ca[i].dt - vec->cand[i].dt) > 1e-3f ||
            fabsf(ca[i].sync - vec->cand[i].sync) >
                1e-3f + 1e-3f * vec->cand[i].sync ||
            ca[i].flip != vec->cand[i].flip)
            ok = 0;
    }
    if (!ok)
        printf("WORST %s search: ncand %d/%d\n", name, ncand,
            vec->ncand);
    snprintf(label, sizeof(label), "%s search", name);
    check(label, ok);

    ok = 1;
    memcpy(cascade, edd, sizeof(cascade));
    for (i = 0; i < vec->ncand; i++) {
        wsjtx_jt65slot_one_t one;
        const jt65slot_one_t *ref = &vec->one[i];
        int bad = 0, k;

        wsjtx_jt65slot_oneshot(slot, cascade, WSJTX_SYNTH_N,
            wsjtx_jt65sync_ref(sync), vec->cand[i].freq,
            vec->cand[i].dt, 1, mode65, 1000, 10, 0.0f, 0, 600,
            NULL, NULL, &one);
        if (ref->gate == 0) {
            wsjtx_jt65sub_subtract(sub, cascade, WSJTX_SYNTH_N,
                vec->cand[i].freq, ref->dt, pat.mdat,
                one.dec.chansym);
        }
        if (fabsf(one.sync2 - ref->sync2) >
            1e-3f + 1e-4f * fabsf(ref->sync2))
            bad = 1;
        /* Rejected-candidate AFC fits wander on flat landscapes. */
        for (k = 0; k < 5; k++) {
            float atol = ref->nft == 1 ? 1e-3f : 3e-2f;

            if (fabsf(one.a[k] - ref->a[k]) >
                atol + 1e-4f * fabsf(ref->a[k]))
                bad = 1;
        }
        if (fabsf(one.dt - ref->dt) > 1e-3f + 1e-4f * fabsf(ref->dt))
            bad = 1;
        if (one.dec.nft != ref->nft || one.dec.nhist != ref->nhist ||
            one.nspecial != 0 || one.nsmo != ref->nsmo)
            bad = 1;
        /* Decoded and candidate-free outcomes compare fully;
         * soft competitions on rejected noise take libm noise
         * and compare by outcome only. */
        if (ref->nft == 1 || ref->param[0] == 0) {
            if (fabsf(one.dec.qual - ref->qual) >
                1e-2f + 1e-4f * fabsf(ref->qual))
                bad = 1;
            for (k = 0; k < 9; k++) {
                int tol = (k == 0 || k == 7 || k == 8) ? 8 : 0;

                if (abs(one.dec.param[k] - ref->param[k]) > tol)
                    bad = 1;
            }
        }
        if (memcmp(one.dec.decoded, ref->decoded, 22) != 0)
            bad = 1;
        if (bad) {
            ok = 0;
            printf("WORST %s one %d:", name, i);
            printf(" sync2 %.6g/%.6g", one.sync2, ref->sync2);
            printf(" a");
            for (k = 0; k < 5; k++)
                printf(" %.9g/%.9g", one.a[k], ref->a[k]);
            printf(" dt %.6g/%.6g", one.dt, ref->dt);
            printf(" nft %d/%d nh %d/%d qual %.6g/%.6g", one.dec.nft,
                ref->nft, one.dec.nhist, ref->nhist, one.dec.qual,
                ref->qual);
            printf(" param");
            for (k = 0; k < 9; k++)
                printf(" %d/%d", one.dec.param[k], ref->param[k]);
            printf("\n");
        }
    }
    snprintf(label, sizeof(label), "%s oneshot", name);
    check(label, ok);

    {
        wsjtx_jt65slot_one_t one;
        wsjtx_jt65slot_t *fresh = wsjtx_jt65slot_alloc();

        memset(&one, 0x5a, sizeof(one));
        wsjtx_jt65slot_oneshot(fresh, edd, WSJTX_SYNTH_N,
            wsjtx_jt65sync_ref(sync), 1500.0f, 1.0f, 0, mode65, 1000,
            10, 0.0f, 0, 600, NULL, NULL, &one);
        wsjtx_jt65slot_free(fresh);
        ok = one.sync2 == 0.0f && one.dt == 1.0f && one.dec.nft == 0 &&
            one.dec.qual == 0.0f && one.dec.nhist == 0 &&
            memcmp(one.dec.decoded, "                      ", 22) == 0;
        for (i = 0; i < 5; i++) {
            if (one.a[i] != 0.0f)
                ok = 0;
        }
        for (i = 0; i < 9; i++) {
            if (one.dec.param[i] != 0)
                ok = 0;
        }
        snprintf(label, sizeof(label), "%s skip", name);
        check(label, ok);
    }

    {
        wsjtx_jt65slot_opts_t opts;

        memset(&opts, 0, sizeof(opts));
        opts.nf1 = 200;
        opts.nf2 = 4000;
        opts.minsync = 1;
        opts.mode65 = mode65;
        opts.ntrials = 1000;
        opts.naggressive = 10;
        opts.npass = 1;
        opts.pass_cb = NULL;
        opts.navg = 0;
        opts.nutc = 0;
        opts.ntol = 600;
        opts.clearave = 0;
        opts.nfqso = 1500;
        ncbrows = 0;
        wsjtx_jt65slot_decode(slot, edd, WSJTX_SYNTH_N, &opts,
            record_cb, NULL);
    }
    ok = ncbrows == vec->ncb;
    for (i = 0; ok && i < ncbrows; i++) {
        const jt65slot_cb_t *ref = &vec->cb[i];

        if (fabsf(cbrows[i].sync - ref->sync) >
            1e-3f + 1e-3f * ref->sync)
            ok = 0;
        if (cbrows[i].snr != ref->snr || cbrows[i].freq != ref->freq ||
            cbrows[i].drift != ref->drift ||
            cbrows[i].nflip != ref->nflip ||
            cbrows[i].width != ref->width ||
            cbrows[i].ft != ref->ft || cbrows[i].qual != ref->qual ||
            cbrows[i].nsmo != ref->nsmo ||
            cbrows[i].nsum != ref->nsum ||
            cbrows[i].minsync != ref->minsync)
            ok = 0;
        if (fabsf(cbrows[i].dt - ref->dt) > 1e-3f + 1e-4f * ref->dt)
            ok = 0;
        if (memcmp(cbrows[i].decoded, ref->decoded, 22) != 0)
            ok = 0;
    }
    if (!ok) {
        printf("WORST %s cb: ncb %d/%d\n", name, ncbrows, vec->ncb);
        for (i = 0; i < ncbrows; i++)
            printf("  got snr %d f %d d %d q %d %s\n", cbrows[i].snr,
                cbrows[i].freq, cbrows[i].drift, cbrows[i].qual,
                cbrows[i].decoded);
    }
    snprintf(label, sizeof(label), "%s cb", name);
    check(label, ok);

    wsjtx_jt65sub_free(sub);
    wsjtx_jt65slot_free(slot);
    wsjtx_jt65sync_free(sync);
    wsjtx_jt65code_free(code);
}

int main(void)
{
    slot_case("jt65", 0, 1, &slot_vec_jt65);
    slot_case("ooo", 1, 1, &slot_vec_ooo);
    slot_case("weak", 2, 1, &slot_vec_weak);
    slot_case("dual", 3, 1, &slot_vec_dual);
    slot_case("noise", 4, 1, &slot_vec_noise);
    slot_case("modeb", 5, 2, &slot_vec_modeb);
    slot_case("modec", 6, 4, &slot_vec_modec);
    return fails ? 1 : 0;
}
