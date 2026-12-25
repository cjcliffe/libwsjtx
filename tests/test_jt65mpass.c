/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/jt65code.h>
#include <wsjtx/jt65slot.h>
#include <wsjtx/jt65sync.h>
#include "synth.h"
#include "jt65mpass_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

typedef struct {
    int ipass;
    int ncand;
    wsjtx_jt65sync_cand_t ca[50];
} passrow_t;

static passrow_t passes[4];
static int npasses = 0;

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

static void record_pass(void *ctx, int ipass, int ncand,
    const wsjtx_jt65sync_cand_t *ca)
{
    int n;

    (void)ctx;
    if (npasses < 4) {
        passes[npasses].ipass = ipass;
        passes[npasses].ncand = ncand;
        n = ncand < 50 ? ncand : 50;
        memcpy(passes[npasses].ca, ca,
            (size_t)n * sizeof(wsjtx_jt65sync_cand_t));
        npasses++;
    }
}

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

static void mpass_case(const char *name, int which,
    const jt65mpass_vec_t *vec)
{
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    wsjtx_jt65slot_t *slot = wsjtx_jt65slot_alloc();
    wsjtx_jt65slot_opts_t opts;
    char label[64];
    int i, k, ok;

    if (which == 0)
        wsjtx_synth_jt65mix(code, "KA1ABC WB9XYZ EN34", 1500.0f, -15.0f,
            "CQ KA1ABC EN34", 2300.0f, -12.0f, 31337u, epcm);
    else if (which == 1)
        wsjtx_synth_jt65mix(code, "KA1ABC WB9XYZ EN34", 1500.0f, -10.0f,
            "CQ W1AW FN31", 2300.0f, -22.0f, 777001u, epcm);
    else
        wsjtx_synth_noise(12345u, epcm);
    for (i = 0; i < WSJTX_SYNTH_N; i++)
        edd[i] = (float)epcm[i];

    memset(&opts, 0, sizeof(opts));
    opts.nf1 = 200;
    opts.nf2 = 4000;
    opts.minsync = 1;
    opts.mode65 = 1;
    opts.ntrials = 1000;
    opts.naggressive = 10;
    opts.npass = 4;
    opts.pass_cb = record_pass;
    opts.navg = 0;
    opts.nutc = 0;
    opts.ntol = 600;
    opts.clearave = 0;
    opts.nfqso = 1500;
    npasses = 0;
    ncbrows = 0;
    wsjtx_jt65slot_decode(slot, edd, WSJTX_SYNTH_N, &opts, record_cb,
        NULL);

    ok = npasses == vec->npass;
    for (i = 0; ok && i < npasses; i++) {
        if (passes[i].ipass != vec->passes[i].ipass ||
            passes[i].ncand != vec->passes[i].ncand)
            ok = 0;
        for (k = 0; ok && k < passes[i].ncand; k++) {
            const jt65mpass_cand_t *ref = &vec->passes[i].cand[k];

            if (fabsf(passes[i].ca[k].freq - ref->freq) > 0.01f ||
                fabsf(passes[i].ca[k].dt - ref->dt) > 1e-3f ||
                fabsf(passes[i].ca[k].sync - ref->sync) >
                    1e-3f + 1e-3f * ref->sync ||
                passes[i].ca[k].flip != ref->flip)
                ok = 0;
        }
    }
    if (!ok) {
        printf("WORST %s passes: got %d want %d\n", name, npasses,
            vec->npass);
        for (i = 0; i < npasses; i++)
            printf("  pass %d ncand %d\n", passes[i].ipass,
                passes[i].ncand);
    }
    snprintf(label, sizeof(label), "%s passes", name);
    check(label, ok);

    ok = ncbrows == vec->ncb;
    for (i = 0; ok && i < ncbrows; i++) {
        const jt65mpass_cb_t *ref = &vec->cb[i];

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
    if (!ok)
        printf("WORST %s cb: ncb %d/%d\n", name, ncbrows, vec->ncb);
    snprintf(label, sizeof(label), "%s cb", name);
    check(label, ok);

    wsjtx_jt65slot_free(slot);
    wsjtx_jt65code_free(code);
}

int main(void)
{
    mpass_case("dual", 0, &mpass_vec_dual);
    mpass_case("sw", 1, &mpass_vec_sw);
    mpass_case("noise", 2, &mpass_vec_noise);
    return fails ? 1 : 0;
}
