/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/jt65code.h>
#include <wsjtx/jt65demod.h>
#include <wsjtx/jt65sync.h>
#include "synth.h"
#include "jt65demod_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

static void smo(void)
{
    float x[5] = { 1.0f, 2.0f, 4.0f, 8.0f, 16.0f };

    wsjtx_jt65demod_smo121(x, 5);
    check("smo121", x[0] == 1.0f && x[1] == 2.25f && x[2] == 4.5f &&
        x[3] == 9.0f && x[4] == 16.0f);
}

static void twk(void)
{
    wsjtx_complex_f cx[300];
    float a[5] = { 5.0f, 2.0f, 1.0f, 0.0f, 0.0f };
    double sre = 0.0, sim = 0.0;
    float worst = 0.0f;
    int i, k, ok = 1;

    for (i = 0; i < 300; i++) {
        cx[i].re = (float)(i + 1);
        cx[i].im = -(float)(i + 1);
    }
    wsjtx_jt65demod_twkfreq(cx, 300, a);
    for (i = 0; i < 300; i++) {
        sre += cx[i].re;
        sim += cx[i].im;
    }
    if (fabs(sre - twk_sum_re) > 0.5 + 1e-4 * fabs(twk_sum_re) ||
        fabs(sim - twk_sum_im) > 0.5 + 1e-4 * fabs(twk_sum_im))
        ok = 0;
    for (k = 0; k < 30; k++) {
        float dr = fabsf(cx[k * 10].re - twk_stride[2 * k]);
        float di = fabsf(cx[k * 10].im - twk_stride[2 * k + 1]);

        if (dr > worst)
            worst = dr;
        if (di > worst)
            worst = di;
        if (dr > 1e-2f + 1e-4f * fabsf(twk_stride[2 * k]) ||
            di > 1e-2f + 1e-4f * fabsf(twk_stride[2 * k + 1]))
            ok = 0;
    }
    if (!ok)
        printf("WORST twk stride: %.3g\n", worst);
    check("twkfreq", ok);
}

static void fil(void)
{
    wsjtx_complex_f c1[100], c2[25];
    int i, n2, ok = 1;

    for (i = 0; i < 100; i++) {
        c1[i].re = 0.01f * (i + 1);
        c1[i].im = -0.005f * (i + 1);
    }
    n2 = wsjtx_jt65demod_fil6521(c1, 100, c2);
    if (n2 != f21_n2)
        ok = 0;
    for (i = 0; i < n2 && i < f21_n2; i++) {
        if (c2[i].re != f21_full[2 * i] || c2[i].im != f21_full[2 * i + 1])
            ok = 0;
    }
    check("fil6521", ok);
    check("fil6521 short", wsjtx_jt65demod_fil6521(c1, 10, c2) == 0);
}

static void ccf(void)
{
    static float ss[3000];
    float best, xlag;
    int i;

    for (i = 0; i < 3000; i++)
        ss[i] = 0.0f;
    ss[0] = 1.0f;
    wsjtx_jt65demod_ccf2(ss, 3000, 1, &best, &xlag);
    check("ccf2 impulse", best == ccf2_imp[0] && xlag == ccf2_imp[1]);
    for (i = 0; i < 2000; i++)
        ss[i] = 0.001f * (i + 1);
    wsjtx_jt65demod_ccf2(ss, 2000, -1, &best, &xlag);
    check("ccf2 ramp", best == ccf2_ramp[0] && xlag == ccf2_ramp[1]);
}

static int16_t dpcm[WSJTX_SYNTH_N];
static float ddd[WSJTX_SYNTH_N];
static float dd7[720000];
static wsjtx_complex_f dcx[77175];
static wsjtx_complex_f dc5x[22500];
static float ds1[126 * 512];
static wsjtx_complex_f dcx2[77175];

static float cx_worst;

static void cxcase(const char *name, const char *stage,
    const wsjtx_complex_f *cx, int n, const jt65demod_cxstat_t *want,
    const float *stride, int step, double sumabs, double sumrel,
    float magabs, float magrel, float tol, float tolrel)
{
    double sre = 0.0, sim = 0.0;
    float mmin, mmax;
    char label[64];
    int i, k = 0, ok = 1;

    mmin = cx[0].re * cx[0].re + cx[0].im * cx[0].im;
    mmax = mmin;
    for (i = 0; i < n; i++) {
        float m = cx[i].re * cx[i].re + cx[i].im * cx[i].im;

        sre += cx[i].re;
        sim += cx[i].im;
        if (m < mmin)
            mmin = m;
        if (m > mmax)
            mmax = m;
    }
    if (fabs(sre - want->sum_re) > sumabs + sumrel * fabs(want->sum_re) ||
        fabs(sim - want->sum_im) > sumabs + sumrel * fabs(want->sum_im))
        ok = 0;
    if (fabsf(mmin - want->mag_min) > 1e-9f ||
        fabsf(mmax - want->mag_max) > magabs + magrel * want->mag_max)
        ok = 0;
    cx_worst = 0.0f;
    for (i = 0; i < n; i += step) {
        float dr = fabsf(cx[i].re - stride[2 * k]);
        float di = fabsf(cx[i].im - stride[2 * k + 1]);

        if (dr > cx_worst)
            cx_worst = dr;
        if (di > cx_worst)
            cx_worst = di;
        if (dr > tol + tolrel * fabsf(stride[2 * k]) ||
            di > tol + tolrel * fabsf(stride[2 * k + 1]))
            ok = 0;
        k++;
    }
    if (!ok) {
        printf("WORST %s %s stride: %.3g\n", name, stage, cx_worst);
    }
    snprintf(label, sizeof(label), "%s %s", name, stage);
    check(label, ok);
}

static void chain(const char *name, const char *msg, uint32_t seed,
    const jt65demod_chain_vec_t *vec)
{
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    wsjtx_jt65sync_t *sync = wsjtx_jt65sync_alloc();
    wsjtx_jt65sync_pattern_t pat;
    wsjtx_jt65sync_cand_t ca[300];
    wsjtx_jt65demod_t *demod = wsjtx_jt65demod_alloc();
    const float *ref;
    float fsample = 1378.125f / 4.0f;
    float a[5], ccfbest, dtbest, sq0, sync2;
    int i, n5, n6, ncand, kbest, nflip;
    float f0;

    wsjtx_synth_jt65(code, msg, 1500.0f, -15.0f, 0.0f, 0.0f, seed, 1,
        dpcm);
    for (i = 0; i < WSJTX_SYNTH_N; i++) {
        ddd[i] = (float)dpcm[i];
        dd7[i] = (float)dpcm[i];
    }
    for (i = WSJTX_SYNTH_N; i < 720000; i++)
        dd7[i] = 0.0f;
    wsjtx_jt65sync_symspec(sync, ddd, WSJTX_SYNTH_N);
    ref = wsjtx_jt65sync_ref(sync);
    wsjtx_jt65sync_setup(&pat);
    ncand = wsjtx_jt65sync_search(sync, &pat, 200, 4000, 2.5f, 0, 0,
        ca, 300);
    kbest = 0;
    for (i = 1; i < ncand; i++) {
        if (ca[i].sync > ca[kbest].sync)
            kbest = i;
    }
    {
        char label[64];
        int ok;

        snprintf(label, sizeof(label), "%s best", name);
        ok = kbest + 1 == vec->kbest &&
            ca[kbest].freq == vec->best_freq &&
            ca[kbest].flip == vec->best_flip;
        check(label, ok);
    }
    f0 = ca[kbest].freq;
    nflip = (int)ca[kbest].flip;
    {
        char label[64];

        snprintf(label, sizeof(label), "%s demod alloc", name);
        check(label, demod != NULL);
    }
    if (demod == NULL)
        return;
    n5 = wsjtx_jt65demod_filbig(demod, dd7, WSJTX_SYNTH_N, f0, 1, ref,
        dcx, &sq0);
    {
        char label[64];

        snprintf(label, sizeof(label), "%s filbig", name);
        check(label, n5 == vec->n5 &&
            fabsf(sq0 - vec->sq0) <= 1e-6f + 1e-6f * fabsf(vec->sq0));
    }
    cxcase(name, "cx", dcx, n5, &vec->cx, vec->cx_stride, 512, 0.1,
        1e-6, 1e-3f, 1e-5f, 1e-4f, 1e-4f);
    n6 = wsjtx_jt65demod_fil6521(dcx, n5, dc5x);
    {
        char label[64];

        snprintf(label, sizeof(label), "%s fil6521 n6", name);
        check(label, n6 == vec->n6);
    }
    cxcase(name, "c5x", dc5x, n6, &vec->c5x, vec->c5x_stride, 128, 0.1,
        1e-6, 1e-3f, 1e-5f, 1e-4f, 1e-4f);
    wsjtx_jt65demod_afc(demod, dc5x, n6, fsample, nflip, 1, a, &ccfbest,
        &dtbest);
    {
        char label[64];
        int ok;

        snprintf(label, sizeof(label), "%s afc", name);
        ok = fabsf(a[0] - vec->afc[0]) <= 2e-3f + 1e-2f * fabsf(vec->afc[0]) &&
            fabsf(a[1] - vec->afc[1]) <= 2e-3f + 1e-2f * fabsf(vec->afc[1]) &&
            a[2] == 0.0f && a[3] == 0.0f && a[4] == 0.0f;
        if (!ok) {
            printf("WORST %s afc: %.9g/%.9g %.9g/%.9g\n", name, a[0],
                vec->afc[0], a[1], vec->afc[1]);
        }
        check(label, ok);
        snprintf(label, sizeof(label), "%s afcbest", name);
        ok = fabsf(ccfbest - vec->ccfbest) <=
                0.5f + 1e-4f * fabsf(vec->ccfbest) &&
            fabsf(dtbest - vec->dtbest) <= 1e-5f + 1e-6f * fabsf(vec->dtbest);
        if (!ok) {
            printf("WORST %s afcbest: %.9g/%.9g %.9g/%.9g\n", name,
                ccfbest, vec->ccfbest, dtbest, vec->dtbest);
        }
        check(label, ok);
    }
    {
        char label[64];
        float worst = 0.0f;
        int ok = 1;

        for (i = 0; i < 5; i++) {
            float ccf, dtmax, chisq;

            chisq = wsjtx_jt65demod_fchisq(demod, dc5x, n6, fsample,
                nflip, vec->probe_a[i], &ccf, &dtmax);
            if (fabsf(chisq - vec->probe_res[i][0]) >
                1e-3f + 1e-5f * fabsf(vec->probe_res[i][0]))
                ok = 0;
            if (fabsf(ccf - vec->probe_res[i][1]) >
                1e-3f + 1e-5f * fabsf(vec->probe_res[i][1]))
                ok = 0;
            if (fabsf(dtmax - vec->probe_res[i][2]) >
                1e-5f + 1e-6f * fabsf(vec->probe_res[i][2]))
                ok = 0;
            if (fabsf(chisq - vec->probe_res[i][0]) > worst)
                worst = fabsf(chisq - vec->probe_res[i][0]);
        }
        if (!ok)
            printf("WORST %s probe: %.3g\n", name, worst);
        snprintf(label, sizeof(label), "%s probe", name);
        check(label, ok);
    }
    dtbest += 0.003628f;
    sync2 = 3.7e-4f * ccfbest / sq0;
    {
        char label[64];

        snprintf(label, sizeof(label), "%s sync2", name);
        check(label,
            fabsf(sync2 - vec->sync2) <= 1e-2f + 1e-4f * fabsf(vec->sync2));
    }
    {
        float oa[5];

        /* Pin the correction against oracle inputs; the fitted
         * vector feeds the spectra below. */
        memcpy(dcx2, dcx, (size_t)n5 * sizeof(*dcx2));
        memcpy(oa, vec->afc, sizeof(oa));
        oa[2] = 0.0f;
        wsjtx_jt65demod_twkfreq(dcx2, n5, oa);
    }
    cxcase(name, "cxc", dcx2, n5, &vec->cxc, vec->cxc_stride, 512, 0.1,
        1e-6, 1e-3f, 1e-5f, 1e-2f, 1e-3f);
    a[2] = 0.0f;
    wsjtx_jt65demod_twkfreq(dcx, n5, a);
    wsjtx_jt65demod_specgram(demod, dcx, n5, dtbest, ds1);
    {
        char label[64];
        float worst = 0.0f;
        int ok = 1;

        for (i = 0; i < 126; i++) {
            double sum = 0.0;
            float mn, mx;
            int b;

            mn = ds1[i * 512];
            mx = mn;
            for (b = 0; b < 512; b++) {
                sum += ds1[i * 512 + b];
                if (ds1[i * 512 + b] < mn)
                    mn = ds1[i * 512 + b];
                if (ds1[i * 512 + b] > mx)
                    mx = ds1[i * 512 + b];
            }
            if (fabs(sum - vec->s1_sum[i]) >
                1.0 + 1e-3 * fabs(vec->s1_sum[i]))
                ok = 0;
            if (fabsf(mn - vec->s1_min[i]) >
                1.0f + 1e-3f * vec->s1_min[i])
                ok = 0;
            if (fabsf(mx - vec->s1_max[i]) >
                1.0f + 1e-3f * vec->s1_max[i])
                ok = 0;
        }
        for (i = 0; i < 64; i++) {
            if (fabsf(ds1[i * 1008] - vec->s1_stride[i]) >
                10.0f + 1e-2f * vec->s1_stride[i])
                ok = 0;
        }
        for (i = 0; i < 126; i++) {
            float mx = ds1[i * 512];
            int bin = 0, b;

            for (b = 1; b < 512; b++) {
                if (ds1[i * 512 + b] > mx) {
                    mx = ds1[i * 512 + b];
                    bin = b;
                }
            }
            if (bin != vec->s1_peakbin[i])
                ok = 0;
            if (fabsf(mx - vec->s1_peakval[i]) >
                500.0f + 1e-3f * vec->s1_peakval[i])
                ok = 0;
            if (fabsf(mx - vec->s1_peakval[i]) > worst)
                worst = fabsf(mx - vec->s1_peakval[i]);
        }
        if (!ok)
            printf("WORST %s s1 peak: %.3g\n", name, worst);
        snprintf(label, sizeof(label), "%s s1", name);
        check(label, ok);
    }
    {
        char label[64];
        float scol[512];
        double sum = 0.0;
        float mn, mx;
        int ok = 1;

        memcpy(scol, ds1, sizeof(scol));
        wsjtx_jt65demod_smo121(scol, 512);
        mn = scol[0];
        mx = mn;
        for (i = 0; i < 512; i++) {
            sum += scol[i];
            if (scol[i] < mn)
                mn = scol[i];
            if (scol[i] > mx)
                mx = scol[i];
        }
        if (fabs(sum - vec->smo_sum) > 1.0 + 1e-3 * fabs(vec->smo_sum))
            ok = 0;
        if (fabsf(mn - vec->smo_min) > 1.0f + 1e-3f * vec->smo_min)
            ok = 0;
        if (fabsf(mx - vec->smo_max) > 1.0f + 1e-3f * vec->smo_max)
            ok = 0;
        for (i = 0; i < 32; i++) {
            if (fabsf(scol[i * 16] - vec->smo_stride[i]) >
                10.0f + 1e-2f * vec->smo_stride[i])
                ok = 0;
        }
        snprintf(label, sizeof(label), "%s smo", name);
        check(label, ok);
    }
    wsjtx_jt65demod_free(demod);
    wsjtx_jt65sync_free(sync);
    wsjtx_jt65code_free(code);
}

int main(void)
{
    smo();
    twk();
    fil();
    ccf();
    chain("jt65", "KA1ABC WB9XYZ EN34", 999u, &demod_chain_jt65);
    chain("ooo", "KA1ABC WB9XYZ OOO", 777u, &demod_chain_ooo);
    return fails ? 1 : 0;
}
