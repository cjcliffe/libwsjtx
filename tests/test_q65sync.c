/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/jt77code.h>
#include <wsjtx/q65code.h>
#include <wsjtx/q65sync.h>
#include "synth.h"
#include "q65sync_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

/* Spectral tolerances. kissfft-vs-FFTW diffs measure under 7e-3
 * absolute on the noise floor and 6e-7 relative on peaks;
 * row sums accumulate those shifts in double. */
#define SPEC_ABS 5e-2f
#define SPEC_REL 1e-4f
#define SUM_ABS 5.0
#define SUM_REL 1e-5

/* Sync-curve tolerances. Raw curves sum 22 spectral bins and
 * match within 2 absolute on peaks; conditioning a near-flat
 * tone curve amplifies epsilon to 4e-5 relative. Candidate
 * SNR values divide by a percentile spread, so a neighbor
 * rank pick between FFT libs swings the tone case to 1.4e-4
 * relative; healthy signals stay under 2e-5. */
#define CCF_ABS 1e-2f
#define CCF_REL 5e-4f
#define SNR_ABS 1e-3f
#define SNR_REL 5e-4f

static float worst_abs;
static float worst_rel;
static float worst_got;
static float worst_want;

static int closetol(float got, float want, float abstol, float reltol)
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
    worst_abs = 0.0f;
    worst_rel = 0.0f;
}

static int16_t pcm[300 * 12000];
static int tones_a[85];
static int tones_b[85];
static float ccfwork[3000];
static float wzeros[121];

static void make_tones(wsjtx_jt77code_t *jc, wsjtx_q65code_t *qc,
    const char *msg, int tones[85])
{
    char c77[77];
    int i3 = -1, n3 = -1;

    wsjtx_jt77code_pack77(jc, msg, &i3, &n3, c77);
    wsjtx_q65code_encode(qc, c77, tones, NULL, NULL);
}

static void m_case(const char *name, wsjtx_q65sync_t *s,
    int ntrperiod, int mode, float emedelay, int max_drift,
    const q65sync_vec_t *vec)
{
    const float *ccf2;
    const wsjtx_q65sync_cand_t *cands;
    int iz = vec->iz, jz = vec->jz;
    int j, i, k, ok = 1;

    worst_abs = 0.0f;
    worst_rel = 0.0f;
    if (wsjtx_q65sync_setup(s, ntrperiod, mode, emedelay) != 0)
        ok = 0;
    if (wsjtx_q65sync_iz(s) != iz || wsjtx_q65sync_jz(s) != jz ||
        wsjtx_q65sync_nsps(s) != vec->nsps ||
        wsjtx_q65sync_istep(s) != vec->istep ||
        wsjtx_q65sync_j0(s) != vec->j0 ||
        wsjtx_q65sync_lag1(s) != vec->lag1 ||
        wsjtx_q65sync_lag2(s) != vec->lag2)
        ok = 0;
    if (wsjtx_q65sync_df(s) != vec->df ||
        wsjtx_q65sync_dtstep(s) != vec->dtstep)
        ok = 0;
    report(name, "params", ok);

    wsjtx_q65sync_symspec(s, pcm, 0, 0);
    ok = wsjtx_q65sync_nsmo(s) == vec->nsmo;
    ok &= wsjtx_q65sync_navg(s, 0) == 0 &&
        wsjtx_q65sync_navg(s, 1) == 0;
    for (j = 0; j < jz && ok; j++) {
        double sum = 0.0;
        float mn, mx;

        mn = wsjtx_q65sync_s1(s, j, 0);
        mx = mn;
        for (i = 0; i < iz; i++) {
            float v = wsjtx_q65sync_s1(s, j, i);

            sum += v;
            if (v < mn)
                mn = v;
            if (v > mx)
                mx = v;
        }
        if (fabs(sum - vec->s1sum[j]) >
            SUM_ABS + SUM_REL * fabs(vec->s1sum[j]))
            ok = 0;
        if (!closetol(mn, vec->s1min[j], SPEC_ABS, SPEC_REL))
            ok = 0;
        if (!closetol(mx, vec->s1max[j], SPEC_ABS, SPEC_REL))
            ok = 0;
    }
    report(name, "s1rows", ok);

    ok = closetol(wsjtx_q65sync_s1(s, 0, 0), vec->s1corn[0],
        SPEC_ABS, SPEC_REL);
    ok &= closetol(wsjtx_q65sync_s1(s, 0, iz - 1), vec->s1corn[1],
        SPEC_ABS, SPEC_REL);
    ok &= closetol(wsjtx_q65sync_s1(s, jz - 1, 0), vec->s1corn[2],
        SPEC_ABS, SPEC_REL);
    ok &= closetol(wsjtx_q65sync_s1(s, jz - 1, iz - 1),
        vec->s1corn[3], SPEC_ABS, SPEC_REL);
    for (k = 0; k < 4 && ok; k++) {
        int jj = vec->fullj[k] - 1;

        for (i = 0; i < iz; i++) {
            if (!closetol(wsjtx_q65sync_s1(s, jj, i),
                vec->s1full[k * iz + i], SPEC_ABS, SPEC_REL)) {
                ok = 0;
                break;
            }
        }
    }
    report(name, "s1full", ok);

    wsjtx_q65sync_search(s, 1500, 100, 200, 4000, max_drift, 0, 0);
    ok = wsjtx_q65sync_i0(s) == vec->i0;
    if (vec->pin_freq) {
        ok &= wsjtx_q65sync_ipk(s) == vec->ipk;
        ok &= wsjtx_q65sync_f0(s) == vec->f0;
        ok &= wsjtx_q65sync_drift(s) == vec->drift;
    }
    if (vec->pin_lag) {
        ok &= wsjtx_q65sync_jpk(s) == vec->jpk;
        ok &= wsjtx_q65sync_xdt(s) == vec->xdt;
    }
    report(name, "sync", ok);

    ccf2 = wsjtx_q65sync_ccf2(s);
    ok = 1;
    for (i = 0; i < iz; i++) {
        if (!closetol(ccf2[i], vec->ccf2r[i], CCF_ABS, CCF_REL)) {
            ok = 0;
            break;
        }
    }
    report(name, "ccf2r", ok);

    ok = 1;
    for (i = 0; i < iz; i++)
        ccfwork[i] = ccf2[i];
    {
        float rms = 0.0f;

        wsjtx_q65sync_curve(ccfwork, 0, iz - 1, &rms);
        if (!closetol(rms, vec->rms1d, SNR_ABS, SNR_REL))
            ok = 0;
        for (i = 0; i < iz && ok; i++) {
            if (!closetol(ccfwork[i], vec->ccf2c[i], CCF_ABS,
                CCF_REL))
                ok = 0;
        }
        wsjtx_q65sync_curve(ccfwork, 0, iz - 1, &rms);
        for (i = 0; i < iz && ok; i++) {
            if (!closetol(ccfwork[i], vec->ccf2d[i], CCF_ABS,
                CCF_REL))
                ok = 0;
        }
    }
    report(name, "ccf2c", ok);

    ok = closetol(wsjtx_q65sync_snr1(s), vec->snr1, SNR_ABS,
        SNR_REL);
    ccf2 = wsjtx_q65sync_ccf2(s);
    for (i = 0; i < iz && ok; i++) {
        if (!closetol(ccf2[i], vec->ccf2c[i], CCF_ABS, CCF_REL))
            ok = 0;
    }
    report(name, "snr1", ok);

    ok = wsjtx_q65sync_ncand(s) == vec->ncand;
    cands = wsjtx_q65sync_cands(s);
    for (k = 0; k < vec->ncand && ok; k++) {
        /* Giant SNR values divide by a near-zero percentile
         * spread, so a neighbor rank pick between FFT libs
         * swings them; their magnitude is the pin. */
        if (vec->cand[3 * k] > 1e6f) {
            if (cands[k].snr <= 1e6f)
                ok = 0;
        } else if (!closetol(cands[k].snr, vec->cand[3 * k],
            SNR_ABS, SNR_REL)) {
            ok = 0;
        }
        if (vec->pin_lag && cands[k].xdt != vec->cand[3 * k + 1])
            ok = 0;
        if (vec->pin_freq && cands[k].freq != vec->cand[3 * k + 2])
            ok = 0;
    }
    report(name, "cand", ok);

    {
        /* No-AP width path: zeros with the dec0 ia. */
        float df = wsjtx_q65sync_df(s);
        int ia = (int)(100.0f / df);

        memset(wzeros, 0, sizeof(wzeros));
        ok = wsjtx_q65sync_width(wzeros, ia, df) == vec->width;
        report(name, "width0", ok);
    }
}

static void avg_case(wsjtx_q65sync_t *s)
{
    const q65sync_avg_t *vec = &q65sync_avg;
    const float *ccf2;
    const wsjtx_q65sync_cand_t *cands;
    int iz = vec->iz, jz = vec->jz;
    int j, i, k, ok;

    worst_abs = 0.0f;
    worst_rel = 0.0f;
    ok = wsjtx_q65sync_setup(s, 30, 1, 0.0f) == 0;
    report("avg", "params", ok);

    wsjtx_q65sync_symspec(s, pcm, 0, 1);
    ok = wsjtx_q65sync_navg(s, 0) == vec->navg1[0] &&
        wsjtx_q65sync_navg(s, 1) == vec->navg1[1];
    wsjtx_q65sync_symspec(s, pcm, 0, 1);
    ok &= wsjtx_q65sync_navg(s, 0) == vec->navg2[0] &&
        wsjtx_q65sync_navg(s, 1) == vec->navg2[1];
    wsjtx_q65sync_clravg(s, 1);
    ok &= wsjtx_q65sync_navg(s, 1) == 0;
    report("avg", "navg", ok);

    ok = 1;
    for (j = 0; j < jz && ok; j++) {
        double sum = 0.0;
        float mn, mx;

        mn = wsjtx_q65sync_s1a(s, 0, j, 0);
        mx = mn;
        for (i = 0; i < iz; i++) {
            float v = wsjtx_q65sync_s1a(s, 0, j, i);

            sum += v;
            if (v < mn)
                mn = v;
            if (v > mx)
                mx = v;
        }
        if (fabs(sum - vec->s1asum[j]) >
            SUM_ABS + SUM_REL * fabs(vec->s1asum[j]))
            ok = 0;
        if (!closetol(mn, vec->s1amin[j], SPEC_ABS, SPEC_REL))
            ok = 0;
        if (!closetol(mx, vec->s1amax[j], SPEC_ABS, SPEC_REL))
            ok = 0;
    }
    ok &= closetol(wsjtx_q65sync_s1a(s, 0, 0, 0), vec->s1acorn[0],
        SPEC_ABS, SPEC_REL);
    ok &= closetol(wsjtx_q65sync_s1a(s, 0, 0, iz - 1),
        vec->s1acorn[1], SPEC_ABS, SPEC_REL);
    ok &= closetol(wsjtx_q65sync_s1a(s, 0, jz - 1, 0),
        vec->s1acorn[2], SPEC_ABS, SPEC_REL);
    ok &= closetol(wsjtx_q65sync_s1a(s, 0, jz - 1, iz - 1),
        vec->s1acorn[3], SPEC_ABS, SPEC_REL);
    report("avg", "s1a", ok);

    wsjtx_q65sync_search(s, 1500, 100, 200, 4000, 0, 1, 0);
    ok = wsjtx_q65sync_ipk(s) == vec->ipk;
    ok &= wsjtx_q65sync_jpk(s) == vec->jpk;
    ok &= wsjtx_q65sync_f0(s) == vec->f0;
    ok &= wsjtx_q65sync_xdt(s) == vec->xdt;
    report("avg", "sync", ok);

    ccf2 = wsjtx_q65sync_ccf2_avg(s);
    ok = 1;
    for (i = 0; i < iz; i++) {
        if (!closetol(ccf2[i], vec->ccf2avgr[i], CCF_ABS,
            CCF_REL)) {
            ok = 0;
            break;
        }
    }
    report("avg", "ccf2r", ok);

    ok = 1;
    for (i = 0; i < iz; i++)
        ccfwork[i] = ccf2[i];
    {
        float rms = 0.0f;

        wsjtx_q65sync_curve(ccfwork, 0, iz - 1, &rms);
        if (!closetol(rms, vec->rms1d, SNR_ABS, SNR_REL))
            ok = 0;
        for (i = 0; i < iz && ok; i++) {
            if (!closetol(ccfwork[i], vec->ccf2avgc2[i], CCF_ABS,
                CCF_REL))
                ok = 0;
        }
        wsjtx_q65sync_curve(ccfwork, 0, iz - 1, &rms);
        for (i = 0; i < iz && ok; i++) {
            if (!closetol(ccfwork[i], vec->ccf2avgc[i], CCF_ABS,
                CCF_REL))
                ok = 0;
        }
    }
    report("avg", "ccf2c", ok);

    ok = wsjtx_q65sync_ncand(s) == vec->ncand;
    cands = wsjtx_q65sync_cands(s);
    for (k = 0; k < vec->ncand && ok; k++) {
        if (!closetol(cands[k].snr, vec->cand[3 * k], SNR_ABS,
            SNR_REL))
            ok = 0;
        if (cands[k].xdt != vec->cand[3 * k + 1])
            ok = 0;
        if (cands[k].freq != vec->cand[3 * k + 2])
            ok = 0;
    }
    report("avg", "cand", ok);
}

static void p_case(const char *name, wsjtx_q65sync_t *s,
    int ntrperiod, float emedelay, const q65sync_param_t *vec)
{
    const float *ccf2;
    const wsjtx_q65sync_cand_t *cands;
    int iz = vec->iz, jz = vec->jz;
    int j, i, k, ok;

    worst_abs = 0.0f;
    worst_rel = 0.0f;
    ok = wsjtx_q65sync_setup(s, ntrperiod, 1, emedelay) == 0;
    ok &= wsjtx_q65sync_iz(s) == iz;
    ok &= wsjtx_q65sync_jz(s) == jz;
    ok &= wsjtx_q65sync_nsps(s) == vec->nsps;
    ok &= wsjtx_q65sync_istep(s) == vec->istep;
    ok &= wsjtx_q65sync_j0(s) == vec->j0;
    ok &= wsjtx_q65sync_lag1(s) == vec->lag1;
    ok &= wsjtx_q65sync_lag2(s) == vec->lag2;
    ok &= wsjtx_q65sync_df(s) == vec->df;
    ok &= wsjtx_q65sync_dtstep(s) == vec->dtstep;
    report(name, "params", ok);

    memset(pcm, 0, (size_t)ntrperiod * 12000 * sizeof(*pcm));
    wsjtx_q65sync_symspec(s, pcm, 0, 0);
    ok = wsjtx_q65sync_nsmo(s) == vec->nsmo;
    for (j = 0; j < jz && ok; j++) {
        for (i = 0; i < iz; i++) {
            if (wsjtx_q65sync_s1(s, j, i) != 0.0f) {
                ok = 0;
                break;
            }
        }
    }
    report(name, "zeros", ok);

    wsjtx_q65sync_search(s, 1500, 100, 200, 4000, 0, 0, 0);
    ok = wsjtx_q65sync_i0(s) == vec->i0;
    ok &= wsjtx_q65sync_ipk(s) == vec->ipk;
    ok &= wsjtx_q65sync_jpk(s) == vec->jpk;
    ok &= wsjtx_q65sync_f0(s) == vec->f0;
    ok &= wsjtx_q65sync_xdt(s) == vec->xdt;
    ok &= wsjtx_q65sync_drift(s) == vec->drift;
    ccf2 = wsjtx_q65sync_ccf2(s);
    for (i = 0; i < iz && ok; i++)
        ok &= ccf2[i] == 0.0f;
    report(name, "sync", ok);

    ok = wsjtx_q65sync_ncand(s) == vec->ncand;
    cands = wsjtx_q65sync_cands(s);
    for (k = 0; k < vec->ncand && ok; k++) {
        if (!isnan(cands[k].snr))
            ok = 0;
        if (cands[k].xdt != 0.0f)
            ok = 0;
        if (cands[k].freq != vec->candfreq[k])
            ok = 0;
    }
    report(name, "cand", ok);
}

int main(void)
{
    wsjtx_jt77code_t *jc = wsjtx_jt77code_alloc();
    wsjtx_q65code_t *qc = wsjtx_q65code_alloc();
    wsjtx_q65sync_t *s = wsjtx_q65sync_alloc();
    int k;

    make_tones(jc, qc, "CQ K1ABC FN42", tones_a);
    make_tones(jc, qc, "CQ W2XYZ FN42", tones_b);

    wsjtx_synth_tone(1500.0f, 10000.0f, pcm);
    m_case("tone", s, 30, 1, 0.0f, 0, &q65sync_tone);
    wsjtx_synth_noise(12345u, pcm);
    m_case("noise", s, 30, 1, 0.0f, 0, &q65sync_noise);
    wsjtx_synth_q65(tones_a, 30, 1, 1500.0f, 90.0f, 0.0f, 0.0f, 0,
        999u, pcm);
    m_case("30a", s, 30, 1, 0.0f, 0, &q65sync_c30a);
    wsjtx_synth_q65(tones_a, 30, 1, 1500.0f, -10.0f, 0.0f, 0.0f, 0,
        1001u, pcm);
    m_case("30a_n", s, 30, 1, 0.0f, 0, &q65sync_c30a_n);
    wsjtx_synth_q65(tones_a, 30, 1, 1500.0f, -20.0f, 0.7f, 0.0f, 0,
        4242u, pcm);
    m_case("weak", s, 30, 1, 0.0f, 0, &q65sync_weak);
    wsjtx_synth_q65mix(tones_a, 1500.0f, -10.0f, tones_b, 2300.0f,
        -12.0f, 30, 1, 31337u, pcm);
    m_case("dual", s, 30, 1, 0.0f, 0, &q65sync_dual);
    wsjtx_synth_q65(tones_a, 30, 2, 1500.0f, -10.0f, 0.0f, 0.0f, 0,
        5150u, pcm);
    m_case("30b", s, 30, 2, 0.0f, 0, &q65sync_c30b);
    wsjtx_synth_q65(tones_a, 30, 4, 1500.0f, -10.0f, 0.0f, 0.0f, 0,
        5151u, pcm);
    m_case("30c", s, 30, 4, 0.0f, 0, &q65sync_c30c);
    wsjtx_synth_q65(tones_a, 30, 8, 1500.0f, -10.0f, 0.0f, 0.0f, 0,
        5152u, pcm);
    m_case("30d", s, 30, 8, 0.0f, 0, &q65sync_c30d);
    wsjtx_synth_q65mix(tones_a, 1500.0f, -10.0f, tones_a, 2300.0f,
        -12.0f, 30, 1, 31338u, pcm);
    m_case("dual2", s, 30, 1, 0.0f, 0, &q65sync_dual2);
    wsjtx_synth_q65mix(tones_a, 1500.0f, -10.0f, tones_a, 1600.0f,
        -12.0f, 30, 1, 31339u, pcm);
    m_case("dual3", s, 30, 1, 0.0f, 0, &q65sync_dual3);
    wsjtx_synth_q65(tones_a, 60, 1, 1500.0f, -10.0f, 0.0f, 0.0f, 0,
        9000u, pcm);
    m_case("60a", s, 60, 1, 0.0f, 0, &q65sync_c60a);
    wsjtx_synth_q65(tones_a, 30, 1, 1500.0f, -10.0f, 0.0f, 0.0f, 0,
        1001u, pcm);
    m_case("drift", s, 30, 1, 0.0f, 2, &q65sync_drift);
    wsjtx_synth_q65(tones_a, 30, 1, 1500.0f, -10.0f, 2.0f, 0.0f, 0,
        777u, pcm);
    m_case("eme", s, 30, 1, 1.0f, 0, &q65sync_eme);

    wsjtx_synth_q65(tones_a, 30, 1, 1500.0f, 90.0f, 0.0f, 0.0f, 0,
        999u, pcm);
    avg_case(s);

    p_case("p15", s, 15, 0.0f, &q65sync_p15);
    p_case("p30", s, 30, 0.0f, &q65sync_p30);
    p_case("p60", s, 60, 0.0f, &q65sync_p60);
    p_case("p120", s, 120, 0.0f, &q65sync_p120);
    p_case("p300", s, 300, 0.0f, &q65sync_p300);
    p_case("p30eme", s, 30, 1.0f, &q65sync_p30eme);
    p_case("p60eme", s, 60, 1.0f, &q65sync_p60eme);

    {
        float df = 12000.0f / 3600.0f;
        int nw = (int)(sizeof(q65sync_widths) /
            sizeof(q65sync_widths[0]));
        int ok = 1;

        for (k = 0; k < nw; k++) {
            const q65sync_width_t *w = &q65sync_widths[k];

            if (wsjtx_q65sync_width(w->ccf1, w->ia, df) != w->width)
                ok = 0;
        }
        check("width shapes", ok);
    }

    {
        int got[12];
        int nx = (int)(sizeof(q65sync_indx) /
            sizeof(q65sync_indx[0]));
        int ok = 1;

        for (k = 0; k < nx; k++) {
            const q65sync_indx_t *x = &q65sync_indx[k];
            int i;

            wsjtx_q65sync_indexx(x->arr, x->n, got);
            for (i = 0; i < x->n; i++) {
                if (got[i] + 1 != x->indx[i])
                    ok = 0;
            }
        }
        wsjtx_q65sync_indexx(NULL, 0, NULL);
        check("indexx", ok);
    }

    wsjtx_q65sync_free(s);
    wsjtx_jt77code_free(jc);
    wsjtx_q65code_free(qc);
    if (fails == 0)
        printf("q65sync: all ok\n");
    return fails != 0;
}
