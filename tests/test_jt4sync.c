/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/jt4code.h>
#include <wsjtx/jt4sync.h>
#include <wsjtx/jt65code.h>
#include "synth.h"
#include "jt4sync_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

/* Stage tolerances across the resample, lowpass, spectra,
 * and correlation stages. */
#define ST_ABS 5e-3f
#define ST_REL 5e-3f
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
static float dd[661500];
static float dat[331000];
static float s2[WSJTX_JT4SYNC_NH * WSJTX_JT4SYNC_NSMAX];

static void sync_case(const char *name, const jt4sync_vec_t *v)
{
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    wsjtx_jt4sync_t *s = wsjtx_jt4sync_alloc();
    char msgsent[23];
    int itone[206], itype, i, n11, n2, nsteps, ok;
    float ccfred[WSJTX_JT4SYNC_NH];
    float ccfblue[WSJTX_JT4SYNC_NCCF];
    float dtx, dfx, snrx, snrsync, flip, width;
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
    snprintf(label, sizeof(label), "%s n11", name);
    check(label, n11 == v->n11);
    worst_abs = 0.0f;
    worst_rel = 0.0f;
    ok = 1;
    for (i = 0; i < v->nw11 - 8; i++) {
        if (!closetol(dd[i * 1024], v->w11[i], ST_ABS,
            ST_REL))
            ok = 0;
    }
    for (i = 0; i < 8; i++) {
        if (!closetol(dd[n11 - 8 + i],
            v->w11[v->nw11 - 8 + i], ST_ABS, ST_REL))
            ok = 0;
    }
    report(name, "resample", ok);
    n2 = wsjtx_jt4sync_lowpass(s, dd, n11, dat);
    snprintf(label, sizeof(label), "%s n2", name);
    check(label, n2 == v->n2);
    worst_abs = 0.0f;
    worst_rel = 0.0f;
    ok = 1;
    for (i = 0; i < v->nlpf - 8; i++) {
        if (!closetol(dat[i * 1024], v->lpf[i], ST_ABS,
            ST_REL))
            ok = 0;
    }
    for (i = 0; i < 8; i++) {
        if (!closetol(dat[n2 - 8 + i],
            v->lpf[v->nlpf - 8 + i], ST_ABS, ST_REL))
            ok = 0;
    }
    report(name, "lowpass", ok);
    nsteps = wsjtx_jt4sync_spectra(s, dat, n2, s2);
    snprintf(label, sizeof(label), "%s nsteps", name);
    check(label, nsteps == v->nsteps);
    worst_abs = 0.0f;
    worst_rel = 0.0f;
    ok = 1;
    for (i = 0; i < v->nsteps; i++) {
        double sum = 0.0;
        float rmin, rmax;
        int k;

        rmin = s2[(size_t)i * WSJTX_JT4SYNC_NH];
        rmax = rmin;
        for (k = 0; k < WSJTX_JT4SYNC_NH; k++) {
            float x = s2[k + (size_t)i * WSJTX_JT4SYNC_NH];

            sum += x;
            if (x < rmin)
                rmin = x;
            if (x > rmax)
                rmax = x;
        }
        if (!closetol((float)sum, v->s2sum[i], SS_ABS,
            SS_REL))
            ok = 0;
        if (!closetol(rmin, v->s2min[i], SS_ABS, SS_REL))
            ok = 0;
        if (!closetol(rmax, v->s2max[i], SS_ABS, SS_REL))
            ok = 0;
    }
    report(name, "s2 stats", ok);
    worst_abs = 0.0f;
    worst_rel = 0.0f;
    ok = 1;
    for (i = 0; i < 3; i++) {
        int r = v->s2rows[i] - 1, k;

        for (k = 0; k < WSJTX_JT4SYNC_NH; k++) {
            if (!closetol(s2[k + (size_t)r * WSJTX_JT4SYNC_NH],
                v->s2row[i][k], SS_ABS, SS_REL))
                ok = 0;
        }
    }
    report(name, "s2 rows", ok);
    wsjtx_jt4sync_search(s, s2, nsteps, v->ntol, v->nfqso,
        v->mode4, v->minw + 1, &dtx, &dfx, &snrx, &snrsync,
        &flip, &width, ccfred, ccfblue);
    worst_abs = 0.0f;
    worst_rel = 0.0f;
    ok = 1;
    if (!closetol(dtx, v->dtx, CCF_ABS, CCF_REL))
        ok = 0;
    if (!closetol(dfx, v->dfx, CCF_ABS, CCF_REL))
        ok = 0;
    if (v->snrx_nan) {
        if (!isnan(snrx))
            ok = 0;
    } else if (!closetol(snrx, v->snrx, CCF_ABS, CCF_REL)) {
        ok = 0;
    }
    if (!closetol(snrsync, v->snrsync, CCF_ABS, CCF_REL))
        ok = 0;
    if (!closetol(flip, v->flip, CCF_ABS, CCF_REL))
        ok = 0;
    if (!closetol(width, v->width, CCF_ABS, CCF_REL))
        ok = 0;
    report(name, "scalars", ok);
    {
        int ipk = (int)roundf(dfx /
            (0.5f * 11025.0f / 2520.0f));
        int nw = (int)roundf(width /
            (0.5f * 11025.0f / 2520.0f));
        int ip = 0;

        snprintf(label, sizeof(label), "%s ipk", name);
        check(label, ipk == v->ipk);
        snprintf(label, sizeof(label), "%s nw", name);
        check(label, nw == v->nw);
        for (i = 1; i < WSJTX_JT4SYNC_NH; i++) {
            if (ccfred[i] > ccfred[ip])
                ip = i;
        }
        snprintf(label, sizeof(label), "%s ipk1a", name);
        check(label, ip + 1 == v->ipk1a);
    }
    worst_abs = 0.0f;
    worst_rel = 0.0f;
    ok = 1;
    for (i = 0; i < WSJTX_JT4SYNC_NH; i++) {
        if (!closetol(ccfred[i], v->ccfred[i], CCF_ABS,
            CCF_REL))
            ok = 0;
    }
    report(name, "ccfred", ok);
    worst_abs = 0.0f;
    worst_rel = 0.0f;
    ok = 1;
    for (i = 0; i < WSJTX_JT4SYNC_NCCF; i++) {
        if (!closetol(ccfblue[i], v->ccfblue[i], CCF_ABS,
            CCF_REL))
            ok = 0;
    }
    report(name, "ccfblue", ok);
    wsjtx_jt4sync_free(s);
    wsjtx_jt65code_free(code);
}

int main(void)
{
    sync_case("strong", &jt4sync_v_strong);
    sync_case("weak", &jt4sync_v_weak);
    sync_case("flip", &jt4sync_v_flip);
    sync_case("wide", &jt4sync_v_wide);
    sync_case("noise", &jt4sync_v_noise);
    if (fails == 0)
        printf("jt4sync: all ok\n");
    return fails ? 1 : 0;
}
