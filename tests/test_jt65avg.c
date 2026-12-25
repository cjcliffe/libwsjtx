/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/jt65code.h>
#include <wsjtx/jt65slot.h>
#include <wsjtx/jt65sync.h>
#include "synth.h"
#include "jt65avg_vectors.inc"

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

static int pass_ipass[4];
static int pass_ncand[4];
static wsjtx_jt65sync_cand_t pass_ca[4][50];
static int npass_rows = 0;

static void record_pass(void *ctx, int ipass, int ncand,
    const wsjtx_jt65sync_cand_t *ca)
{
    int n;

    (void)ctx;
    if (npass_rows < 4) {
        pass_ipass[npass_rows] = ipass;
        pass_ncand[npass_rows] = ncand;
        n = ncand < 50 ? ncand : 50;
        memcpy(pass_ca[npass_rows], ca,
            (size_t)n * sizeof(wsjtx_jt65sync_cand_t));
        npass_rows++;
    }
}

static int16_t epcm[WSJTX_SYNTH_N];
static float edd[WSJTX_SYNTH_N];
static const unsigned seeds[3] = {111u, 222u, 444u};

int main(void)
{
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    wsjtx_jt65slot_t *slot = wsjtx_jt65slot_alloc();
    wsjtx_jt65sync_t *sync = wsjtx_jt65sync_alloc();
    wsjtx_jt65slot_opts_t opts;
    int p, i, k, ok;

    memset(&opts, 0, sizeof(opts));
    opts.nf1 = 200;
    opts.nf2 = 4000;
    opts.minsync = 1;
    opts.mode65 = 1;
    opts.ntrials = 1000;
    opts.naggressive = 10;
    opts.npass = 1;
    opts.pass_cb = record_pass;
    opts.navg = 1;
    opts.ntol = 50;
    opts.nfqso = 1500;
    ncbrows = 0;
    npass_rows = 0;
    for (p = 0; p < 3; p++) {
        wsjtx_jt65code_free(code);
        code = wsjtx_jt65code_alloc();
        wsjtx_synth_jt65(code, "KA1ABC WB9XYZ EN34", 1500.0f, -25.0f,
            0.0f, 0.0f, seeds[p], 1, epcm);
        for (i = 0; i < WSJTX_SYNTH_N; i++)
            edd[i] = (float)epcm[i];
        opts.nutc = avg_periods[p].nutc;
        opts.clearave = p == 0;
        wsjtx_jt65slot_decode(slot, edd, WSJTX_SYNTH_N, &opts,
            record_cb, NULL);
    }

    ok = npass_rows == avg_nperiod;
    for (p = 0; ok && p < npass_rows; p++) {
        if (pass_ipass[p] != 1 ||
            pass_ncand[p] != avg_periods[p].ncand)
            ok = 0;
        for (k = 0; ok && k < pass_ncand[p]; k++) {
            const jt65avg_cand_t *ref = &avg_periods[p].cand[k];

            if (fabsf(pass_ca[p][k].freq - ref->freq) > 0.01f ||
                fabsf(pass_ca[p][k].dt - ref->dt) > 1e-3f ||
                fabsf(pass_ca[p][k].sync - ref->sync) >
                    1e-3f + 1e-3f * ref->sync ||
                pass_ca[p][k].flip != ref->flip)
                ok = 0;
        }
    }
    if (!ok)
        printf("WORST avg passes: got %d want %d\n", npass_rows,
            avg_nperiod);
    check("avg passes", ok);

    ok = 1;
    for (p = 0; p < 3; p++) {
        wsjtx_jt65code_free(code);
        code = wsjtx_jt65code_alloc();
        wsjtx_synth_jt65(code, "KA1ABC WB9XYZ EN34", 1500.0f, -25.0f,
            0.0f, 0.0f, seeds[p], 1, epcm);
        for (i = 0; i < WSJTX_SYNTH_N; i++)
            edd[i] = (float)epcm[i];
        wsjtx_jt65sync_symspec(sync, edd, WSJTX_SYNTH_N);
        for (i = 0; i < avg_periods[p].ncand; i++) {
            wsjtx_jt65slot_one_t one;
            const jt65avg_one_t *ref = &avg_periods[p].one[i];
            int bad = 0;

            wsjtx_jt65slot_oneshot(slot, edd, WSJTX_SYNTH_N,
                wsjtx_jt65sync_ref(sync), avg_periods[p].cand[i].freq,
                avg_periods[p].cand[i].dt, 1, 1, 1000, 10, 0.0f, 0,
                50, NULL, NULL, &one);
            if (fabsf(one.sync2 - ref->sync2) >
                1e-3f + 1e-4f * ref->sync2)
                bad = 1;
            if (fabsf(one.dt - ref->dt) > 1e-3f + 1e-4f * ref->dt)
                bad = 1;
            for (k = 0; k < 5; k++) {
                float atol = ref->nft == 1 ? 1e-3f : 3e-2f;

                if (fabsf(one.a[k] - ref->a[k]) >
                    atol + 1e-4f * fabsf(ref->a[k]))
                    bad = 1;
            }
            if (one.dec.nft != ref->nft ||
                one.dec.nhist != ref->nhist ||
                one.nsmo != ref->nsmo)
                bad = 1;
            if (memcmp(one.dec.decoded, ref->decoded, 22) != 0)
                bad = 1;
            if (ref->nft == 1 || ref->param[0] == 0) {
                for (k = 0; k < 9; k++) {
                    if (one.dec.param[k] != ref->param[k])
                        bad = 1;
                }
                if (fabsf(one.dec.qual - ref->qual) >
                    1e-3f + 1e-4f * ref->qual)
                    bad = 1;
            }
            if (bad) {
                ok = 0;
                printf("WORST avg one p%d %d:", p, i);
                printf(" sync2 %.6g/%.6g", one.sync2, ref->sync2);
                printf(" a");
                for (k = 0; k < 5; k++)
                    printf(" %.9g/%.9g", one.a[k], ref->a[k]);
                printf(" dt %.6g/%.6g", one.dt, ref->dt);
                printf(" nft %d/%d nh %d/%d", one.dec.nft, ref->nft,
                    one.dec.nhist, ref->nhist);
                printf(" qual %.4g/%.4g", one.dec.qual, ref->qual);
                printf(" param");
                for (k = 0; k < 9; k++)
                    printf(" %d/%d", one.dec.param[k],
                        ref->param[k]);
                printf("\n");
            }
        }
    }
    check("avg oneshot", ok);

    ok = ncbrows == avg_ncb;
    for (i = 0; ok && i < ncbrows; i++) {
        const jt65avg_cb_t *ref = &avg_cb[i];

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
        printf("WORST avg cb: ncb %d/%d\n", ncbrows, avg_ncb);
        for (i = 0; i < ncbrows && i < avg_ncb; i++) {
            const jt65avg_cb_t *ref = &avg_cb[i];

            printf(" got %.5g %d %.6g %d %d %d %.4g %.22s %d %d %d "
                "%d %d\n", cbrows[i].sync, cbrows[i].snr,
                cbrows[i].dt, cbrows[i].freq, cbrows[i].drift,
                cbrows[i].nflip, cbrows[i].width,
                cbrows[i].decoded, cbrows[i].ft, cbrows[i].qual,
                cbrows[i].nsmo, cbrows[i].nsum,
                cbrows[i].minsync);
            printf(" exp %.5g %d %.6g %d %d %d %.4g %.22s %d %d %d "
                "%d %d\n", ref->sync, ref->snr, ref->dt, ref->freq,
                ref->drift, ref->nflip, ref->width, ref->decoded,
                ref->ft, ref->qual, ref->nsmo, ref->nsum,
                ref->minsync);
        }
    }
    check("avg cb", ok);

    wsjtx_jt65sync_free(sync);
    wsjtx_jt65slot_free(slot);
    wsjtx_jt65code_free(code);
    return fails ? 1 : 0;
}
