/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/jt65code.h>
#include <wsjtx/jt65demod.h>
#include <wsjtx/jt65sync.h>
#include "synth.h"
#include "jt65sh_vectors.inc"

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
static float edd7[720000];
static wsjtx_complex_f ecx[77175];

static void sh_case(const jt65sh_case_t *c)
{
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    wsjtx_jt65sync_t *sync = wsjtx_jt65sync_alloc();
    wsjtx_jt65demod_t *demod = wsjtx_jt65demod_alloc();
    float xdf = -999.0f, snrdb = -999.0f, sq0;
    int nspecial = -1, n5, i, ok = 1;
    char label[64];

    if (c->msg != 0) {
        wsjtx_synth_jt65(code, c->msg, c->f0, c->snr, 0.0f, 0.0f,
            c->seed, c->modemode, epcm);
    } else {
        wsjtx_synth_noise(c->seed, epcm);
    }
    for (i = 0; i < WSJTX_SYNTH_N; i++) {
        edd[i] = (float)epcm[i];
        edd7[i] = (float)epcm[i];
    }
    for (i = WSJTX_SYNTH_N; i < 720000; i++)
        edd7[i] = 0.0f;
    wsjtx_jt65sync_symspec(sync, edd, WSJTX_SYNTH_N);
    n5 = wsjtx_jt65demod_filbig(demod, edd7, WSJTX_SYNTH_N, c->df0,
        1, wsjtx_jt65sync_ref(sync), ecx, &sq0);
    if (n5 < 71424)
        ok = 0;
    wsjtx_jt65demod_sh65(demod, ecx, n5, c->dmode, c->ntol, &xdf,
        &nspecial, &snrdb);
    if (nspecial != c->nspecial)
        ok = 0;
    if (fabsf(xdf - c->xdf) > 1e-3f + 1e-4f * fabsf(c->xdf))
        ok = 0;
    if (c->check_snr) {
        if (fabsf(snrdb - c->snrdb) > 5e-2f)
            ok = 0;
    } else if (snrdb != -999.0f) {
        ok = 0;
    }
    if (!ok) {
        printf("WORST %s: nsp %d/%d xdf %.6g/%.6g snr %.6g/%.6g\n",
            c->name, nspecial, c->nspecial, xdf, c->xdf, snrdb,
            c->snrdb);
    }
    snprintf(label, sizeof(label), "jt65sh %s", c->name);
    check(label, ok);
    wsjtx_jt65demod_free(demod);
    wsjtx_jt65sync_free(sync);
    wsjtx_jt65code_free(code);
}

int main(void)
{
    size_t i;

    for (i = 0; i < sizeof(jt65sh_cases) / sizeof(jt65sh_cases[0]);
        i++)
        sh_case(&jt65sh_cases[i]);
    if (fails == 0)
        printf("jt65sh: all ok\n");
    return fails ? 1 : 0;
}
