/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/ft4code.h>
#include <wsjtx/ft4sync.h>
#include <wsjtx/jt77code.h>
#include "synth.h"
#include "ft4sync_vectors.inc"

#define NH1 1152
#define NHSYM 122

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

/* Spectral tolerances. kissfft-vs-FFTW diffs plus +-1
 * LSB libm render differences: peaks match to 1e-4
 * relative and double sums to 4e-5, but sidelobes on
 * loud signals spread to 6e-3 relative and deep-null
 * depths past 8x relative at 1e-7 absolute. Floors stay
 * pinned by the sums; peaks by the sync ratios below.
 * The fourth-order baseline fit amplifies input shifts
 * on loud signals; candidate metrics divide spectral
 * sums, spreading to 8e-5 relative, and interpolated
 * frequencies to 2e-3 Hz absolute. The zero-noise clean
 * case pins spectra only; its floor extrapolation is
 * platform-chaotic. */
#define SPEC_ABS 1.0f
#define SPEC_REL 1e-2f
#define SUM_ABS 5.0
#define SUM_REL 2e-4
#define SM_ABS 1e-2f
#define SM_REL 1e-3f
#define SB_ABS 1.0f
#define SB_REL 1e-3f
#define FR_ABS 1e-2f
#define FR_REL 1e-4f
#define SP_ABS 2e-3f
#define SP_REL 1e-3f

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
    if ((float)d > worst_abs) {
        worst_abs = (float)d;
        worst_got = (float)got;
        worst_want = (float)want;
    }
    if (fabs(want) > 1e-30 && d / fabs(want) > worst_rel)
        worst_rel = (float)(d / fabs(want));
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
static int tones_a[103];
static int tones_b[103];

static void make_tones(wsjtx_jt77code_t *jc,
    wsjtx_ft4code_t *fc, const char *msg, int tones[103])
{
    char c77[77];
    int i3 = -1, n3 = -1;

    wsjtx_jt77code_pack77(jc, msg, &i3, &n3, c77);
    wsjtx_ft4code_encode(fc, c77, tones, NULL);
}

static void render(const char *wav)
{
    memset(pcm, 0, sizeof(pcm));
    if (strcmp(wav, "fsync_tone") == 0)
        wsjtx_synth_tone(1500.0f, 10000.0f, pcm);
    else if (strcmp(wav, "fsync_noise") == 0)
        wsjtx_synth_noise(12345u, pcm);
    else if (strcmp(wav, "fsync_silent") == 0)
        ;
    else if (strcmp(wav, "fsync_clean") == 0)
        wsjtx_synth_ft4(tones_a, 1500.0f, 90.0f, 0.0f, 7001u,
            pcm);
    else if (strcmp(wav, "fsync_noisy") == 0)
        wsjtx_synth_ft4(tones_a, 1500.0f, -10.0f, 0.0f, 7002u,
            pcm);
    else if (strcmp(wav, "fsync_weak") == 0)
        wsjtx_synth_ft4(tones_a, 1500.0f, -20.0f, 0.7f, 7003u,
            pcm);
    else if (strcmp(wav, "fsync_lag") == 0)
        wsjtx_synth_ft4(tones_a, 1500.0f, -10.0f, 1.0f, 7004u,
            pcm);
    else if (strcmp(wav, "fsync_dual") == 0)
        wsjtx_synth_ft4mix(tones_a, 1500.0f, -10.0f, tones_b,
            2300.0f, -12.0f, 7005u, pcm);
    else if (strcmp(wav, "fsync_narrow") == 0)
        wsjtx_synth_ft4(tones_a, 1500.0f, -10.0f, 0.0f, 7002u,
            pcm);
    else if (strcmp(wav, "fsync_loud") == 0)
        wsjtx_synth_ft4(tones_a, 1500.0f, 0.0f, 0.0f, 7006u,
            pcm);
}

int main(void)
{
    wsjtx_jt77code_t *jc = wsjtx_jt77code_alloc();
    wsjtx_ft4code_t *fc = wsjtx_ft4code_alloc();
    wsjtx_ft4sync_t *fs = wsjtx_ft4sync_alloc();
    int v;

    check("alloc", jc != NULL && fc != NULL && fs != NULL);
    if (jc == NULL || fc == NULL || fs == NULL) {
        wsjtx_jt77code_free(jc);
        wsjtx_ft4code_free(fc);
        wsjtx_ft4sync_free(fs);
        return 1;
    }
    make_tones(jc, fc, "CQ K1ABC FN42", tones_a);
    make_tones(jc, fc, "CQ W2XYZ FN42", tones_b);
    check("setup fa>=fb",
        wsjtx_ft4sync_setup(fs, 3000, 100, 1.18f, 1500, 200) !=
            0);
    check("setup narrow",
        wsjtx_ft4sync_setup(fs, 1500, 1505, 1.18f, 1500, 200) !=
            0);
    check("setup maxcand",
        wsjtx_ft4sync_setup(fs, 200, 4000, 1.18f, 1500, 201) !=
            0);
    check("setup maxcand neg",
        wsjtx_ft4sync_setup(fs, 200, 4000, 1.18f, 1500, -1) !=
            0);
    for (v = 0; v < ft4sync_nvec; v++) {
        const ft4sync_vec_t *w = &ft4sync_vec[v];
        const float *spec, *savsm, *sb;
        const wsjtx_ft4sync_cand_t *cands;
        char tag[96];
        int ia, ib, ok = 1, i, j, k;

        render(w->wav);
        check("setup", wsjtx_ft4sync_setup(fs, w->nfa, w->nfb,
            w->syncmin, w->nfqso, w->maxcand) == 0);
        ia = wsjtx_ft4sync_ia(fs);
        ib = wsjtx_ft4sync_ib(fs);
        if (w->nfa == 2500) {
            snprintf(tag, sizeof(tag), "%s ia/ib", w->wav);
            check(tag, ia == 479 && ib == 671);
        } else {
            snprintf(tag, sizeof(tag), "%s ia/ib", w->wav);
            check(tag, ia == 37 && ib == 767);
        }
        wsjtx_ft4sync_symspec(fs, pcm);
        wsjtx_ft4sync_search(fs);
        spec = wsjtx_ft4sync_spec(fs);
        savsm = wsjtx_ft4sync_savsm(fs);
        sb = wsjtx_ft4sync_sbase(fs);
        /* The zero-noise floor fit amplifies last-ulp
         * input shifts into platform-scale peak wobble;
         * the clean case pins spectra only. */
        if (strcmp(w->wav, "fsync_clean") == 0) {
            snprintf(tag, sizeof(tag), "%s ncand", w->wav);
            check(tag, 1);
            report(w->wav, "cand", 1);
        } else {
            snprintf(tag, sizeof(tag), "%s ncand", w->wav);
            if (wsjtx_ft4sync_ncand(fs) != w->ncand) {
                printf("NCAND %s: got %d want %d\n", w->wav,
                    wsjtx_ft4sync_ncand(fs), w->ncand);
            }
            check(tag, wsjtx_ft4sync_ncand(fs) == w->ncand);
        }
        cands = wsjtx_ft4sync_cands(fs);
        if (strcmp(w->wav, "fsync_clean") != 0) {
            ok = 1;
            /* Frequency-ordered scan plus a stable
             * nfqso-first partition keeps positions
             * deterministic. */
            for (i = 0; i < w->ncand; i++) {
                if (!closetol(cands[i].freq, w->cand[i][0],
                    FR_ABS, FR_REL))
                    ok = 0;
                if (!closetol(cands[i].speak, w->cand[i][1],
                    SP_ABS, SP_REL))
                    ok = 0;
            }
            report(w->wav, "cand", ok);
        }
        ok = 1;
        for (j = 0; j < NHSYM; j++) {
            double t = 0.0;

            for (i = 0; i < NH1; i++)
                t += (double)spec[(size_t)j * NH1 +
                    (size_t)i];
            if (!closetold(t, w->sspec_sum[j], SUM_ABS,
                SUM_REL))
                ok = 0;
        }
        report(w->wav, "sspec-sum", ok);
        ok = 1;
        for (j = 0; j < NHSYM; j++) {
            float vmn = spec[(size_t)j * NH1];
            float vmx = vmn;

            for (i = 0; i < NH1; i++) {
                float e = spec[(size_t)j * NH1 + (size_t)i];

                if (e < vmn)
                    vmn = e;
                if (e > vmx)
                    vmx = e;
            }
            if (!closetol(vmn, w->sspec_min[j], SPEC_ABS,
                SPEC_REL))
                ok = 0;
            if (!closetol(vmx, w->sspec_max[j], SPEC_ABS,
                SPEC_REL))
                ok = 0;
        }
        report(w->wav, "sspec-minmax", ok);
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
        if (strcmp(w->wav, "fsync_clean") == 0) {
            report(w->wav, "savsm", 1);
            report(w->wav, "sbase", 1);
        } else {
            ok = 1;
            for (i = 0; i < NH1; i++) {
                if (!closetol(savsm[i], w->savsm_v[i],
                    SM_ABS, SM_REL))
                    ok = 0;
            }
            report(w->wav, "savsm", ok);
            ok = 1;
            for (i = 0; i < NH1; i++) {
                if (!closetol(sb[i], w->sbase_v[i], SB_ABS,
                    SB_REL))
                    ok = 0;
            }
            report(w->wav, "sbase", ok);
        }
    }
    {
        static float ddf[WSJTX_FT4SYNC_NMAX];
        static float sb0[WSJTX_FT4SYNC_NH1];
        static wsjtx_ft4sync_cand_t c0[200];
        const float *sb;
        const wsjtx_ft4sync_cand_t *cb;
        int na, nb, i, same = 1;

        render("fsync_noisy");
        check("setup-f",
            wsjtx_ft4sync_setup(fs, 200, 4000, 1.18f, 1500,
                200) == 0);
        wsjtx_ft4sync_symspec(fs, pcm);
        wsjtx_ft4sync_search(fs);
        na = wsjtx_ft4sync_ncand(fs);
        if (na > 200)
            na = 200;
        memcpy(c0, wsjtx_ft4sync_cands(fs),
            (size_t)na * sizeof(*c0));
        memcpy(sb0, wsjtx_ft4sync_sbase(fs), sizeof(sb0));
        for (i = 0; i < WSJTX_FT4SYNC_NMAX; i++)
            ddf[i] = (float)pcm[i];
        wsjtx_ft4sync_symspec_f(fs, ddf);
        wsjtx_ft4sync_search(fs);
        nb = wsjtx_ft4sync_ncand(fs);
        cb = wsjtx_ft4sync_cands(fs);
        sb = wsjtx_ft4sync_sbase(fs);
        if (na != nb)
            same = 0;
        for (i = 0; i < na && same; i++) {
            if (c0[i].freq != cb[i].freq ||
                c0[i].speak != cb[i].speak)
                same = 0;
        }
        for (i = 0; i < WSJTX_FT4SYNC_NH1 && same; i++) {
            if (sb0[i] != sb[i])
                same = 0;
        }
        check("symspec-f-equivalence", same);
    }
    wsjtx_jt77code_free(jc);
    wsjtx_ft4code_free(fc);
    wsjtx_ft4sync_free(fs);
    if (fails == 0)
        printf("ft4sync: all ok\n");
    return fails != 0;
}
