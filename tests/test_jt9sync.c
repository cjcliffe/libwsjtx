/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/jt65code.h>
#include <wsjtx/jt9code.h>
#include <wsjtx/jt9sync.h>
#include "synth.h"
#include "jt9sync_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

/* Spectral tolerances. kissfft-vs-FFTW diffs measure under
 * 8e-6 absolute on spectra rows and under 9e-5 absolute on
 * metrics; relative peaks come from small-magnitude bins. */
#define SS_ABS 5e-5f
#define SS_REL 5e-3f
#define CCF_ABS 5e-4f
#define CCF_REL 1e-2f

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
static float ss[WSJTX_JT9SYNC_NHSYM * WSJTX_JT9SYNC_NSMAX];

static void sync_case(const char *name, const jt9sync_vec_t *v)
{
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    wsjtx_jt9sync_t *s = wsjtx_jt9sync_alloc();
    char msgsent[23];
    int itone[85], itone2[85], itype, i, nhsym, ipk, ok;
    float ccf[WSJTX_JT9SYNC_NSMAX];
    float red[WSJTX_JT9SYNC_NSMAX];
    char label[64];

    wsjtx_jt9code_gen9(code, v->msg, 0, msgsent, itone, &itype);
    if (v->msg2 == NULL) {
        wsjtx_synth_jt9(itone, v->f0, v->snr, v->xdt, 0.0f,
            v->seed, pcm);
    } else {
        wsjtx_jt9code_gen9(code, v->msg2, 0, msgsent, itone2,
            &itype);
        wsjtx_synth_jt9mix(itone, v->f0, v->snr, itone2, v->f02,
            v->snr2, v->seed, pcm);
    }
    nhsym = wsjtx_jt9sync_spectra(s, pcm, WSJTX_SYNTH_N, 6912,
        0, ss);
    snprintf(label, sizeof(label), "%s nhsym", name);
    check(label, nhsym == v->nhsym);
    worst_abs = 0.0f;
    worst_rel = 0.0f;
    ok = 1;
    for (i = 0; i < v->nhsym; i++) {
        double sum = 0.0;
        float rmin, rmax;
        int k;

        rmin = ss[(size_t)i * WSJTX_JT9SYNC_NSMAX];
        rmax = rmin;
        for (k = 0; k < WSJTX_JT9SYNC_NSMAX; k++) {
            float x = ss[(size_t)i * WSJTX_JT9SYNC_NSMAX + k];

            sum += x;
            if (x < rmin)
                rmin = x;
            if (x > rmax)
                rmax = x;
        }
        if (!closetol((float)sum, v->ss_sum[i], SS_ABS,
            SS_REL))
            ok = 0;
        if (!closetol(rmin, v->ss_min[i], SS_ABS, SS_REL))
            ok = 0;
        if (!closetol(rmax, v->ss_max[i], SS_ABS, SS_REL))
            ok = 0;
    }
    report(name, "ss rows", ok);
    wsjtx_jt9sync_search(ss, nhsym, -9, 18, v->ia, v->ib, ccf,
        red, &ipk);
    snprintf(label, sizeof(label), "%s ipk", name);
    check(label, ipk == v->ipk);
    worst_abs = 0.0f;
    worst_rel = 0.0f;
    ok = 1;
    for (i = 0; i < WSJTX_JT9SYNC_NSMAX; i++) {
        if (!closetol(ccf[i], v->ccf[i], CCF_ABS, CCF_REL))
            ok = 0;
        if (!closetol(red[i], v->red[i], CCF_ABS, CCF_REL))
            ok = 0;
    }
    report(name, "metrics", ok);
    wsjtx_jt9sync_free(s);
    wsjtx_jt65code_free(code);
}

int main(void)
{
    sync_case("strong", &jt9sync_v_strong);
    sync_case("weak", &jt9sync_v_weak);
    sync_case("noisy", &jt9sync_v_noisy);
    sync_case("xdt", &jt9sync_v_xdt);
    sync_case("dual", &jt9sync_v_dual);
    if (fails == 0)
        printf("jt9sync: all ok\n");
    return fails ? 1 : 0;
}
