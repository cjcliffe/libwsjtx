/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <wsjtx/jt65code.h>
#include <wsjtx/jt9code.h>
#include <wsjtx/jt9demod.h>
#include "synth.h"
#include "jt9demod_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

/* Demod tolerances. kissfft-vs-FFTW diffs measure under
 * 6e-4 absolute on the AFC scalars; soft symbols match
 * exactly except for lone rounding-boundary bytes. */
#define SC_ABS 1e-3f
#define SC_REL 1e-3f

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

static int16_t pcm[WSJTX_SYNTH_N];

static void demod_case(const char *name, const jt9demod_vec_t *v)
{
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    wsjtx_jt9demod_t *d = wsjtx_jt9demod_alloc();
    char msgsent[23];
    int itone[85], itone2[85], itype, k, newdat;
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
    newdat = 1;
    for (k = 0; k < 2; k++) {
        float syncpk, snrdb, xdt, freq, drift, a3, schk;
        int8_t sym[206];
        int i, ok = 1, rc;

        worst_abs = 0.0f;
        worst_rel = 0.0f;
        rc = wsjtx_jt9demod_softsym(d, pcm, WSJTX_SYNTH_N / 8,
            864, &newdat, v->row[k].fpk, &syncpk, &snrdb,
            &xdt, &freq, &drift, &a3, &schk, sym);
        snprintf(label, sizeof(label), "%s row%d rc", name, k);
        check(label, rc == 0);
        snprintf(label, sizeof(label), "%s row%d newdat", name,
            k);
        check(label, newdat == 0);
        if (!closetol(syncpk, v->row[k].syncpk, SC_ABS,
            SC_REL))
            ok = 0;
        if (!closetol(snrdb, v->row[k].snrdb, SC_ABS, SC_REL))
            ok = 0;
        if (!closetol(xdt, v->row[k].xdt, SC_ABS, SC_REL))
            ok = 0;
        if (!closetol(freq, v->row[k].freq, SC_ABS, SC_REL))
            ok = 0;
        if (!closetol(drift, v->row[k].drift, SC_ABS, SC_REL))
            ok = 0;
        if (!closetol(a3, v->row[k].a3, SC_ABS, SC_REL))
            ok = 0;
        if (!closetol(schk, v->row[k].schk, SC_ABS, SC_REL))
            ok = 0;
        snprintf(label, sizeof(label), "%s row%d scalars",
            name, k);
        if (!ok) {
            printf("WORST %s: abs %.3g rel %.3g got %.9g "
                "want %.9g\n", label, worst_abs, worst_rel,
                worst_got, worst_want);
        }
        check(label, ok);
        ok = 1;
        for (i = 0; i < 206; i++) {
            if (abs(sym[i] - v->row[k].sym[i]) > 1)
                ok = 0;
        }
        snprintf(label, sizeof(label), "%s row%d sym", name,
            k);
        check(label, ok);
    }
    wsjtx_jt9demod_free(d);
    wsjtx_jt65code_free(code);
}

static void lag_case(void)
{
    static const int nsps[5] = { 864, 1920, 5120, 10368,
        31500 };
    static const int lag0[5] = { 123, 108, 99, 98, 96 };
    static const int lag1[5] = { 39, 70, 84, 91, 93 };
    static const int lag2[5] = { 291, 184, 129, 112, 102 };
    int i, g0, g1, g2, ok = 1;

    for (i = 0; i < 5; i++) {
        if (wsjtx_jt9demod_getlags(nsps[i], &g0, &g1, &g2) !=
            0)
            ok = 0;
        if (g0 != lag0[i] || g1 != lag1[i] || g2 != lag2[i])
            ok = 0;
    }
    check("getlags table", ok);
    check("getlags unknown",
        wsjtx_jt9demod_getlags(432, &g0, &g1, &g2) == -1);
}

int main(void)
{
    wsjtx_complex_f c2[WSJTX_JT9DEMOD_NZ2];
    wsjtx_complex_f c3[WSJTX_JT9DEMOD_NZ3];
    wsjtx_jt9demod_t *d = wsjtx_jt9demod_alloc();
    float xdt;
    int newdat = 1, i;

    demod_case("strong", &jt9demod_v_strong);
    demod_case("weak", &jt9demod_v_weak);
    demod_case("noisy", &jt9demod_v_noisy);
    demod_case("xdt", &jt9demod_v_xdt);
    demod_case("dual", &jt9demod_v_dual);
    lag_case();
    for (i = 0; i < WSJTX_JT9DEMOD_NZ2; i++) {
        c2[i].re = 0.0f;
        c2[i].im = 0.0f;
    }
    check("peakdt unknown",
        wsjtx_jt9demod_peakdt(c2, 432, 16, c3, &xdt) == -1);
    check("softsym unknown",
        wsjtx_jt9demod_softsym(d, pcm, WSJTX_SYNTH_N / 8, 432,
            &newdat, 1400.0f, &xdt, &xdt, &xdt, &xdt, &xdt,
            &xdt, &xdt, NULL) == -1);
    wsjtx_jt9demod_free(d);
    if (fails == 0)
        printf("jt9demod: all ok\n");
    return fails ? 1 : 0;
}
