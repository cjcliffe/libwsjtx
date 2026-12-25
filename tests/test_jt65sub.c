/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/jt65code.h>
#include <wsjtx/jt65slot.h>
#include <wsjtx/jt65sub.h>
#include <wsjtx/jt65sync.h>
#include "synth.h"
#include "jt65sub_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

static int16_t epcm[WSJTX_SYNTH_N];
static float edd[WSJTX_SYNTH_N];

static void sub_case(const char *name, const char *msg, uint32_t seed,
    int ntrials, const float *resid, const jt65sub_vec_t *vec)
{
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    wsjtx_jt65sync_t *sync = wsjtx_jt65sync_alloc();
    wsjtx_jt65sync_pattern_t pat;
    wsjtx_jt65slot_t *slot = wsjtx_jt65slot_alloc();
    wsjtx_jt65sub_t *sub = wsjtx_jt65sub_alloc();
    wsjtx_jt65slot_one_t one;
    char label[64];
    double rsum = 0.0, worst = 0.0;
    float rmin, rmax;
    int i, ok;

    wsjtx_synth_jt65(code, msg, 1500.0f, -15.0f, 0.0f, 0.0f, seed, 1,
        epcm);
    for (i = 0; i < WSJTX_SYNTH_N; i++)
        edd[i] = (float)epcm[i];
    wsjtx_jt65sync_setup(&pat);
    wsjtx_jt65sync_symspec(sync, edd, WSJTX_SYNTH_N);
    wsjtx_jt65slot_oneshot(slot, edd, WSJTX_SYNTH_N,
        wsjtx_jt65sync_ref(sync), vec->f0, vec->dt, vec->nflip, 1,
        ntrials, 10, 0.0f, 0, 600, NULL, NULL, &one);
    ok = one.dec.nft == vec->nft &&
        memcmp(one.dec.decoded, vec->decoded, 22) == 0;
    for (i = 0; ok && i < 63; i++) {
        if (one.dec.chansym[i] != vec->chansym[i])
            ok = 0;
    }
    snprintf(label, sizeof(label), "%s chansym", name);
    check(label, ok);

    wsjtx_jt65sub_subtract(sub, edd, WSJTX_SYNTH_N, vec->f0, vec->dt,
        pat.mdat, vec->chansym);
    rmin = edd[0];
    rmax = edd[0];
    for (i = 0; i < WSJTX_SYNTH_N; i++) {
        rsum += edd[i];
        if (edd[i] < rmin)
            rmin = edd[i];
        if (edd[i] > rmax)
            rmax = edd[i];
        if ((i % 64) == 0) {
            double r = fabs((double)edd[i] - (double)resid[i / 64]);

            if (r > worst)
                worst = r;
        }
    }
    ok = fabs(rsum - vec->rsum) < 10.0 + 1e-5 * fabs(vec->rsum) &&
        fabsf(rmin - vec->rmin) < 0.1f + 1e-4f * fabsf(vec->rmin) &&
        fabsf(rmax - vec->rmax) < 0.1f + 1e-4f * fabsf(vec->rmax) &&
        worst < 0.01;
    snprintf(label, sizeof(label), "%s resid", name);
    check(label, ok);
    if (!ok) {
        printf("WORST %s resid: sum %.6g/%.6g min %.6g/%.6g "
            "max %.6g/%.6g stride %.3g\n", name, rsum, vec->rsum,
            rmin, vec->rmin, rmax, vec->rmax, worst);
    }

    wsjtx_jt65sub_free(sub);
    wsjtx_jt65slot_free(slot);
    wsjtx_jt65sync_free(sync);
    wsjtx_jt65code_free(code);
}

int main(void)
{
    sub_case("jt65", "KA1ABC WB9XYZ EN34", 999u, 1000, sub_resid_jt65,
        &sub_vec_jt65);
    sub_case("ooo", "KA1ABC WB9XYZ OOO", 777u, 100000, sub_resid_ooo,
        &sub_vec_ooo);
    return fails ? 1 : 0;
}
