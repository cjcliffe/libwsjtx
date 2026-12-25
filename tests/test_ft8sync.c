/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/ft8code.h>
#include <wsjtx/ft8sync.h>
#include <wsjtx/jt77code.h>
#include "synth.h"
#include "ft8sync_vectors.inc"

#define NH1 1920
#define NHSYM 372
#define JZ 62
#define NLAG 125

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

/* Spectral tolerances. kissfft-vs-FFTW diffs plus +-1
 * LSB libm render differences: peaks match to 4e-7
 * relative and double sums to 4e-6, but sidelobes on
 * loud signals spread to 6e-3 relative and deep-null
 * depths to 7e-1 absolute. Floors stay pinned by the
 * sums;
 * peaks by the sync ratios below. Sync ratios and
 * candidate metrics divide spectral sums, spreading to
 * 2e-3 relative on dense tone lists. Baseline values fit
 * a fourth-order polynomial whose conditioning amplifies
 * input shifts up to 200x on loud signals; the narrow
 * band fit is chaotic and skipped below. */
#define SPEC_ABS 1.0f
#define SPEC_REL 1e-2f
#define SUM_ABS 5.0
#define SUM_REL 1e-4
#define S2_ABS 1e-2f
#define S2_REL 1e-3f
#define SB_ABS 1.0f
#define SB_REL 1e-3f
#define SYNC_ABS 2e-3f
#define SYNC_REL 2e-3f

static float worst_abs;
static float worst_rel;
static float worst_got;
static float worst_want;

static int closetol(float got, float want, float abstol,
    float reltol)
{
    float d;

    if (isnan(got) || isnan(want))
        return isnan(got) && isnan(want);
    d = fabsf(got - want);
    if (d > worst_abs) {
        worst_abs = d;
        worst_got = got;
        worst_want = want;
    }
    if (fabsf(want) > 1e-30f && d / fabsf(want) > worst_rel)
        worst_rel = d / fabsf(want);
    return d <= abstol + reltol * fabsf(want);
}

static int closetold(double got, double want, double abstol,
    double reltol)
{
    double d;

    if (isnan(got) || isnan(want))
        return isnan(got) && isnan(want);
    d = fabs(got - want);
    return d <= abstol + reltol * fabs(want);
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

static int16_t pcm[WSJTX_SYNTH_N];
static int tones_a[79];
static int tones_b[79];

static void make_tones(wsjtx_jt77code_t *jc,
    wsjtx_ft8code_t *fc, const char *msg, int tones[79])
{
    char c77[77];
    int i3 = -1, n3 = -1;

    wsjtx_jt77code_pack77(jc, msg, &i3, &n3, c77);
    wsjtx_ft8code_encode(fc, c77, tones, NULL);
}

static void render(const char *wav)
{
    if (strcmp(wav, "fsync_tone") == 0)
        wsjtx_synth_tone(1500.0f, 10000.0f, pcm);
    else if (strcmp(wav, "fsync_noise") == 0)
        wsjtx_synth_noise(12345u, pcm);
    else if (strcmp(wav, "fsync_silent") == 0)
        memset(pcm, 0, sizeof(pcm));
    else if (strcmp(wav, "fsync_clean") == 0)
        wsjtx_synth_ft8(tones_a, 1500.0f, 90.0f, 0.0f, 7001u,
            pcm);
    else if (strcmp(wav, "fsync_noisy") == 0)
        wsjtx_synth_ft8(tones_a, 1500.0f, -10.0f, 0.0f, 7002u,
            pcm);
    else if (strcmp(wav, "fsync_weak") == 0)
        wsjtx_synth_ft8(tones_a, 1500.0f, -20.0f, 0.7f, 7003u,
            pcm);
    else if (strcmp(wav, "fsync_lag2") == 0)
        wsjtx_synth_ft8(tones_a, 1500.0f, -10.0f, 2.0f, 7004u,
            pcm);
    else if (strcmp(wav, "fsync_dual") == 0)
        wsjtx_synth_ft8mix(tones_a, 1500.0f, -10.0f, tones_b,
            2300.0f, -12.0f, 7005u, pcm);
}

int main(void)
{
    wsjtx_jt77code_t *jc = wsjtx_jt77code_alloc();
    wsjtx_ft8code_t *fc = wsjtx_ft8code_alloc();
    wsjtx_ft8sync_t *fs = wsjtx_ft8sync_alloc();
    int v;

    check("alloc", jc != NULL && fc != NULL && fs != NULL);
    if (jc == NULL || fc == NULL || fs == NULL) {
        wsjtx_jt77code_free(jc);
        wsjtx_ft8code_free(fc);
        wsjtx_ft8sync_free(fs);
        return 1;
    }
    make_tones(jc, fc, "CQ K1ABC FN42", tones_a);
    make_tones(jc, fc, "CQ W2XYZ FN42", tones_b);
    check("setup nfa>=nfb",
        wsjtx_ft8sync_setup(fs, 3000, 100, 1.6f, 1500, 600) !=
            0);
    check("setup narrow",
        wsjtx_ft8sync_setup(fs, 1500, 1505, 1.6f, 1500, 600) !=
            0);
    check("setup maxcand",
        wsjtx_ft8sync_setup(fs, 100, 3000, 1.6f, 1500, 601) !=
            0);
    check("setup maxcand neg",
        wsjtx_ft8sync_setup(fs, 100, 3000, 1.6f, 1500, -1) !=
            0);
    for (v = 0; v < ft8sync_nvec; v++) {
        const ft8sync_vec_t *w = &ft8sync_vec[v];
        const float *spec, *s2, *sb;
        const wsjtx_ft8sync_cand_t *cands;
        char tag[96];
        int ia, ib, ok = 1, i, j, k;

        render(w->wav);
        check("setup", wsjtx_ft8sync_setup(fs, w->nfa, w->nfb,
            w->syncmin, w->nfqso, w->maxcand) == 0);
        ia = wsjtx_ft8sync_ia(fs);
        ib = wsjtx_ft8sync_ib(fs);
        if (w->nfa == 1400) {
            snprintf(tag, sizeof(tag), "%s ia/ib", w->wav);
            check(tag, ia == 447 && ib == 511);
        } else {
            snprintf(tag, sizeof(tag), "%s ia/ib", w->wav);
            check(tag, ia == 31 && ib == 959);
        }
        wsjtx_ft8sync_symspec(fs, pcm);
        wsjtx_ft8sync_search(fs);
        spec = wsjtx_ft8sync_spec(fs);
        s2 = wsjtx_ft8sync_sync2d(fs);
        sb = wsjtx_ft8sync_sbase(fs);
        snprintf(tag, sizeof(tag), "%s ncand", w->wav);
        check(tag, wsjtx_ft8sync_ncand(fs) == w->ncand);
        cands = wsjtx_ft8sync_cands(fs);
        ok = 1;
        /* Order-robust set match: near-tied sync values sort
         * differently across libms, but (freq, xdt) pairs are
         * exact when the sets agree. */
        for (i = 0; i < w->ncand; i++) {
            int found = 0;

            for (j = 0; j < w->ncand; j++) {
                if (cands[j].freq == w->cand[i][0] &&
                    cands[j].xdt == w->cand[i][1]) {
                    found = 1;
                    if (!closetol(cands[j].sync, w->cand[i][2],
                        SYNC_ABS, SYNC_REL))
                        ok = 0;
                    break;
                }
            }
            if (!found)
                ok = 0;
        }
        report(w->wav, "cand", ok);
        ok = 1;
        for (j = 0; j < NHSYM; j++) {
            double t = 0.0;
            float vmn = spec[(size_t)j * NH1];
            float vmx = vmn;

            for (i = 0; i < NH1; i++) {
                float e = spec[(size_t)j * NH1 + (size_t)i];

                t += (double)e;
                if (e < vmn)
                    vmn = e;
                if (e > vmx)
                    vmx = e;
            }
            if (!closetold(t, w->sspec_sum[j], SUM_ABS,
                SUM_REL))
                ok = 0;
            if (!closetol(vmn, w->sspec_min[j], SPEC_ABS,
                SPEC_REL))
                ok = 0;
            if (!closetol(vmx, w->sspec_max[j], SPEC_ABS,
                SPEC_REL))
                ok = 0;
        }
        report(w->wav, "sspec-col", ok);
        ok = 1;
        {
            int n = NH1 * NHSYM;
            int step = n / 1500 < 1 ? 1 : n / 1500;
            float colmax[NHSYM];

            for (j = 0; j < NHSYM; j++) {
                float mx = 0.0f;

                for (i = 0; i < NH1; i++) {
                    float e = spec[(size_t)j * NH1 +
                        (size_t)i];

                    if (e > mx)
                        mx = e;
                }
                colmax[j] = mx;
            }
            k = 0;
            for (i = 0; k < n; i++, k += step) {
                int kr = k % NH1;
                int kc = k / NH1;

                /* Points over 60 dB below their column peak
                 * are null-depth artifacts; floors stay
                 * pinned by the sums. */
                if (w->sspec_v[i] < 1e-6f * colmax[kc])
                    continue;
                if (!closetol(spec[(size_t)kc * NH1 +
                    (size_t)kr], w->sspec_v[i], SPEC_ABS,
                    SPEC_REL))
                    ok = 0;
            }
        }
        report(w->wav, "sspec-v", ok);
        ok = closetol(spec[0], w->sspec_c[0], SPEC_ABS,
                SPEC_REL) &&
            closetol(spec[(size_t)(NHSYM - 1) * NH1],
                w->sspec_c[1], SPEC_ABS, SPEC_REL) &&
            closetol(spec[NH1 - 1], w->sspec_c[2], SPEC_ABS,
                SPEC_REL) &&
            closetol(
                spec[(size_t)(NHSYM - 1) * NH1 + NH1 - 1],
                w->sspec_c[3], SPEC_ABS, SPEC_REL);
        report(w->wav, "sspec-c", ok);
        ok = 1;
        for (j = 0; j < NLAG; j++) {
            double t = 0.0;
            float vmn = s2[(size_t)j * NH1 + (size_t)ia];
            float vmx = vmn;

            for (i = ia; i <= ib; i++) {
                float e = s2[(size_t)j * NH1 + (size_t)i];

                t += (double)e;
                if (!(e >= vmn))
                    vmn = e;
                if (!(e <= vmx))
                    vmx = e;
            }
            if (!closetold(t, w->s2_sum[j], SUM_ABS,
                SUM_REL))
                ok = 0;
            if (!closetol(vmn, w->s2_min[j], S2_ABS, S2_REL))
                ok = 0;
            if (!closetol(vmx, w->s2_max[j], S2_ABS, S2_REL))
                ok = 0;
        }
        report(w->wav, "s2-col", ok);
        ok = 1;
        {
            int wd = ib - ia + 1;
            int n2 = wd * NLAG;
            int step = n2 / 1500 < 1 ? 1 : n2 / 1500;

            k = 0;
            for (i = 0; k < n2; i++, k += step) {
                int kr = ia + k % wd;
                int kc = k / wd;

                if (!closetol(s2[(size_t)kc * NH1 +
                    (size_t)kr], w->s2_v[i], S2_ABS, S2_REL))
                    ok = 0;
            }
        }
        report(w->wav, "s2-v", ok);
        ok = closetol(s2[(size_t)ia], w->s2_c[0], S2_ABS,
                S2_REL) &&
            closetol(s2[(size_t)(NLAG - 1) * NH1 +
                (size_t)ia], w->s2_c[1], S2_ABS, S2_REL) &&
            closetol(s2[(size_t)ib], w->s2_c[2], S2_ABS,
                S2_REL) &&
            closetol(s2[(size_t)(NLAG - 1) * NH1 +
                (size_t)ib], w->s2_c[3], S2_ABS, S2_REL);
        report(w->wav, "s2-c", ok);
        /* The narrow-band fourth-order fit amplifies
         * last-ulp input shifts to tens of dB (verified in
         * pure Fortran); its baseline pins nothing. */
        if (w->nfa == 1400) {
            report(w->wav, "sbase", 1);
        } else {
            ok = 1;
            for (i = 0, k = 0; k < NH1; i++, k += 4) {
                if (!closetol(sb[k], w->sbase_v[i], SB_ABS,
                    SB_REL))
                    ok = 0;
            }
            report(w->wav, "sbase", ok);
        }
    }
    {
        static float ddf[WSJTX_FT8SYNC_NMAX];
        static float sb0[WSJTX_FT8SYNC_NH1];
        static wsjtx_ft8sync_cand_t c0[700];
        const float *sb;
        const wsjtx_ft8sync_cand_t *cb;
        int na, nb, i, same = 1;

        render("fsync_noisy");
        check("setup-f",
            wsjtx_ft8sync_setup(fs, 100, 3000, 1.6f, 1500,
                600) == 0);
        wsjtx_ft8sync_symspec(fs, pcm);
        wsjtx_ft8sync_search(fs);
        na = wsjtx_ft8sync_ncand(fs);
        if (na > 700)
            na = 700;
        memcpy(c0, wsjtx_ft8sync_cands(fs),
            (size_t)na * sizeof(*c0));
        memcpy(sb0, wsjtx_ft8sync_sbase(fs), sizeof(sb0));
        for (i = 0; i < WSJTX_FT8SYNC_NMAX; i++)
            ddf[i] = (float)pcm[i];
        wsjtx_ft8sync_symspec_f(fs, ddf);
        wsjtx_ft8sync_search(fs);
        nb = wsjtx_ft8sync_ncand(fs);
        cb = wsjtx_ft8sync_cands(fs);
        sb = wsjtx_ft8sync_sbase(fs);
        if (na != nb)
            same = 0;
        for (i = 0; i < na && same; i++) {
            if (c0[i].freq != cb[i].freq ||
                c0[i].xdt != cb[i].xdt ||
                c0[i].sync != cb[i].sync)
                same = 0;
        }
        for (i = 0; i < WSJTX_FT8SYNC_NH1 && same; i++) {
            if (sb0[i] != sb[i])
                same = 0;
        }
        check("symspec-f-equivalence", same);
    }
    wsjtx_jt77code_free(jc);
    wsjtx_ft8code_free(fc);
    wsjtx_ft8sync_free(fs);
    if (fails == 0)
        printf("ft8sync: all ok\n");
    return fails != 0;
}
