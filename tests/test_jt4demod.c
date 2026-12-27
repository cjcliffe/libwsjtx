/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <wsjtx/jt4code.h>
#include <wsjtx/jt4demod.h>
#include <wsjtx/jt4sync.h>
#include <wsjtx/jt65code.h>
#include "synth.h"
#include "jt4demod_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

/* Soft-symbol tolerances. kissfft-vs-FFTW input-chain
 * diffs measure under 6.1e-5 absolute and 3.1e-4
 * relative; relative peaks come from small-magnitude
 * symbols. */
#define SYM_ABS 2e-4f
#define SYM_REL 1e-3f

static float worst_abs;
static float worst_rel;
static float worst_got;
static float worst_want;

static int closetol(float got, float want, float abstol,
    float reltol)
{
    float d = fabsf(got - want);

    if (d > worst_abs) {
        worst_abs = d;
        worst_got = got;
        worst_want = want;
    }
    if (fabsf(want) > 1e-30f && d / fabsf(want) > worst_rel)
        worst_rel = d / fabsf(want);
    return d <= abstol + reltol * fabsf(want);
}

static void report(const char *name, const char *what, int ok)
{
    char label[64];

    snprintf(label, sizeof(label), "%s %s", name, what);
    if (!ok) {
        printf("WORST %s: abs %.3g rel %.3g got %.9g want %.9g\n",
            label, worst_abs, worst_rel, worst_got, worst_want);
    }
    check(label, ok);
}

static int16_t pcm[WSJTX_SYNTH_N];
static float dd[661500];
static float dat[331000];
static float s2[WSJTX_JT4SYNC_NH * WSJTX_JT4SYNC_NSMAX];

static void demod_case(const char *name, const jt4demod_vec_t *v)
{
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    wsjtx_jt4sync_t *s = wsjtx_jt4sync_alloc();
    char msgsent[23];
    int itone[206], itype, i, n11, n2, nsteps, ok;
    float dtx, dfx, snrx, snrsync, flip, width;
    float sym[WSJTX_JT4DEMOD_NSYM];
    char label[64];

    if (v->noise) {
        wsjtx_synth_noise(v->seed, pcm);
    } else {
        wsjtx_jt4code_gen4(code, v->msg, 0, msgsent, itone,
            &itype);
        wsjtx_synth_jt4(itone, v->nsubmode, v->f0, v->snr,
            v->xdt, 0.0f, v->seed, pcm);
    }
    n11 = wsjtx_jt4sync_resample(s, pcm, WSJTX_SYNTH_N, dd);
    n2 = wsjtx_jt4sync_lowpass(s, dd, n11, dat);
    nsteps = wsjtx_jt4sync_spectra(s, dat, n2, s2);
    wsjtx_jt4sync_search(s, s2, nsteps, v->ntol, v->nfqso,
        v->mode4, v->minw + 1, &dtx, &dfx, &snrx, &snrsync,
        &flip, &width, NULL, NULL);
    snprintf(label, sizeof(label), "%s cfg", name);
    check(label, dtx == v->dtx && (int)roundf(dfx) == v->nfreq &&
        flip == v->flip);
    for (i = v->ich1; i <= v->ich2; i++) {
        char sub[8];
        int k;

        worst_abs = 0.0f;
        worst_rel = 0.0f;
        ok = 1;
        wsjtx_jt4demod_demod(dat, n2, dtx, v->nfreq, flip,
            v->mode4, i, sym);
        for (k = 0; k < WSJTX_JT4DEMOD_NSYM; k++) {
            if (!closetol(sym[k], v->sym[i - v->ich1][k],
                SYM_ABS, SYM_REL))
                ok = 0;
        }
        snprintf(sub, sizeof(sub), "w%d", i);
        report(name, sub, ok);
    }
    wsjtx_jt4sync_free(s);
    wsjtx_jt65code_free(code);
}

int main(void)
{
    demod_case("strong", &jt4demod_v_strong);
    demod_case("weak", &jt4demod_v_weak);
    demod_case("flip", &jt4demod_v_flip);
    demod_case("wide", &jt4demod_v_wide);
    demod_case("noise", &jt4demod_v_noise);
    if (fails == 0)
        printf("jt4demod: all ok\n");
    return fails ? 1 : 0;
}
