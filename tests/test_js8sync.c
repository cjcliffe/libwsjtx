/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/js8code.h>
#include <wsjtx/js8sync.h>
#include "synth.h"
#include "js8sync_vectors.inc"

/* Tolerances mirror the FT8 sync test: the oracle battery
 * renders through the same kissfft core as the port, so
 * spectral diffs stay at libm level; the sync ratios and
 * baseline fit amplify them as noted there. The sync score
 * needs extra room across compilers: MSVC shifts every
 * score through the percentile base by about 6e-4 and
 * scatters weak edge candidates up to 9.5e-3, while the
 * candidate sets still match exactly. */
#define SPEC_ABS 1.0f
#define SPEC_REL 1e-2f
#define SUM_ABS 5.0
#define SUM_REL 1e-4
#define SB_ABS 1.0f
#define SB_REL 1e-3f
#define SYNC_ABS 2e-3f
#define SYNC_REL 2e-2f

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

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
    if (isinf(got) || isinf(want))
        return isinf(got) && isinf(want) &&
            (got > 0.0f) == (want > 0.0f);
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
    if (isinf(got) || isinf(want))
        return isinf(got) && isinf(want) &&
            (got > 0.0) == (want > 0.0);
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

static int16_t pcm[336000];
static int tones_a[79];
static int tones_b[79];

static void render(const char *wav, int nsubmode, int nmax)
{
    const char *us = strchr(wav, '_') + 1;

    if (strcmp(us, "silent") == 0)
        memset(pcm, 0, (size_t)nmax * sizeof(*pcm));
    else if (strcmp(us, "noise") == 0)
        wsjtx_synth_noisen(7006u, pcm, nmax);
    else if (strcmp(us, "clean") == 0)
        wsjtx_synth_js8(tones_a, nsubmode, 1500.0f, 100.0f,
            0.0f, 7001u, pcm, nmax);
    else if (strcmp(us, "noisy") == 0)
        wsjtx_synth_js8(tones_a, nsubmode, 1500.0f, -12.0f,
            0.3f, 7002u, pcm, nmax);
    else if (strcmp(us, "weak") == 0)
        wsjtx_synth_js8(tones_a, nsubmode, 2100.0f, -20.0f,
            0.7f, 7003u, pcm, nmax);
    else
        wsjtx_synth_js8mix(tones_a, nsubmode, 1500.0f, -10.0f,
            tones_b, 2300.0f, -12.0f, 7005u, pcm, nmax);
}

static void make_tones(wsjtx_js8code_t *fc, int nsubmode)
{
    wsjtx_js8sub_t sub;
    int icos = 2;

    if (wsjtx_js8_submode(nsubmode, &sub) && sub.costas == 1)
        icos = 1;
    wsjtx_js8code_encode(fc, "K1ABCFN42ab-", icos, 1, tones_a,
        NULL, NULL);
    wsjtx_js8code_encode(fc, "WB9XYZ599073", icos, 4, tones_b,
        NULL, NULL);
}

static int expect_ia(const char *wav)
{
    if (strstr(wav, "narrow") != NULL) {
        switch (wav[0]) {
        case 'a':
            return 476;
        case 'b':
            return 297;
        case 'c':
            return 148;
        case 'e':
            return 953;
        default:
            return 94;
        }
    }
    switch (wav[0]) {
    case 'a':
        return 63;
    case 'b':
        return 39;
    case 'c':
        return 19;
    case 'e':
        return 127;
    default:
        return 63;
    }
}

static int expect_ib(const char *wav)
{
    if (strstr(wav, "narrow") != NULL) {
        switch (wav[0]) {
        case 'a':
            return 482;
        case 'b':
            return 301;
        case 'c':
            return 150;
        case 'e':
            return 965;
        default:
            return 96;
        }
    }
    switch (wav[0]) {
    case 'a':
        return 959;
    case 'b':
        return 599;
    case 'c':
        return 299;
    case 'e':
        return 1919;
    default:
        return 159;
    }
}

int main(void)
{
    wsjtx_js8code_t *fc = wsjtx_js8code_alloc();
    wsjtx_js8sync_t *fs = wsjtx_js8sync_alloc();
    int v;

    check("alloc", fc != NULL && fs != NULL);
    if (fc == NULL || fs == NULL) {
        wsjtx_js8code_free(fc);
        wsjtx_js8sync_free(fs);
        return 1;
    }
    check("setup bad submode",
        wsjtx_js8sync_setup(fs, 3, 200, 3000, 1.5f, 1500) != 0);
    check("setup nfa>=nfb",
        wsjtx_js8sync_setup(fs, 0, 3000, 200, 1.5f, 1500) != 0);
    check("setup nfa==nfb",
        wsjtx_js8sync_setup(fs, 0, 1500, 1500, 1.5f, 1500) !=
            0);
    for (v = 0; v < js8sync_nvec; v++) {
        const js8sync_vec_t *w = &js8sync_vec[v];
        const float *spec, *sb;
        const wsjtx_js8sync_cand_t *cands;
        char tag[96];
        int nh1 = w->nh1, nhsym = w->nhsym;
        int ok = 1, i, j, k;

        make_tones(fc, w->nsubmode);
        render(w->name, w->nsubmode, w->nmax);
        snprintf(tag, sizeof(tag), "%s setup", w->name);
        check(tag, wsjtx_js8sync_setup(fs, w->nsubmode, w->nfa,
            w->nfb, w->syncmin, w->nfqso) == 0);
        snprintf(tag, sizeof(tag), "%s geom", w->name);
        check(tag,
            wsjtx_js8sync_nmax(fs) == w->nmax &&
            wsjtx_js8sync_nh1(fs) == w->nh1 &&
            wsjtx_js8sync_nhsym(fs) == w->nhsym &&
            wsjtx_js8sync_jz(fs) == w->jz);
        snprintf(tag, sizeof(tag), "%s ia/ib", w->name);
        check(tag,
            wsjtx_js8sync_ia(fs) == expect_ia(w->name) &&
            wsjtx_js8sync_ib(fs) == expect_ib(w->name));
        wsjtx_js8sync_symspec(fs, pcm);
        wsjtx_js8sync_search(fs);
        spec = wsjtx_js8sync_spec(fs);
        sb = wsjtx_js8sync_sbase(fs);
        snprintf(tag, sizeof(tag), "%s ncand", w->name);
        check(tag, wsjtx_js8sync_ncand(fs) == w->ncand);
        cands = wsjtx_js8sync_cands(fs);
        ok = 1;
        for (i = 0; i < w->ncand; i++) {
            int found = 0;

            for (j = 0; j < w->ncand; j++) {
                if (cands[j].freq == w->cand[i * 3] &&
                    cands[j].xdt == w->cand[i * 3 + 1]) {
                    found = 1;
                    if (!closetol(cands[j].sync,
                        w->cand[i * 3 + 2], SYNC_ABS,
                        SYNC_REL))
                        ok = 0;
                    break;
                }
            }
            if (!found)
                ok = 0;
        }
        report(w->name, "cand", ok);
        ok = 1;
        for (j = 0; j < nhsym; j++) {
            double t = 0.0;
            float vmn = spec[(size_t)j * (size_t)nh1];
            float vmx = vmn;

            for (i = 0; i < nh1; i++) {
                float e =
                    spec[(size_t)j * (size_t)nh1 + (size_t)i];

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
        report(w->name, "sspec-col", ok);
        ok = 1;
        {
            int n = nh1 * nhsym;
            int step = n / 1500 < 1 ? 1 : n / 1500;
            float *colmax =
                (float *)malloc((size_t)nhsym * sizeof(float));

            if (colmax != NULL) {
                for (j = 0; j < nhsym; j++) {
                    float mx = 0.0f;

                    for (i = 0; i < nh1; i++) {
                        float e = spec[(size_t)j *
                            (size_t)nh1 + (size_t)i];

                        if (e > mx)
                            mx = e;
                    }
                    colmax[j] = mx;
                }
                k = 0;
                for (i = 0; k < n; i++, k += step) {
                    int kr = k % nh1;
                    int kc = k / nh1;

                    if (w->sspec_v[i] < 1e-6f * colmax[kc])
                        continue;
                    if (!closetol(
                        spec[(size_t)kc * (size_t)nh1 +
                            (size_t)kr],
                        w->sspec_v[i], SPEC_ABS, SPEC_REL))
                        ok = 0;
                }
                free(colmax);
            } else {
                ok = 0;
            }
        }
        report(w->name, "sspec-v", ok);
        ok = closetol(spec[0], w->sspec_c[0], SPEC_ABS,
                SPEC_REL) &&
            closetol(spec[(size_t)(nhsym - 1) * (size_t)nh1],
                w->sspec_c[1], SPEC_ABS, SPEC_REL) &&
            closetol(spec[(size_t)nh1 - 1], w->sspec_c[2],
                SPEC_ABS, SPEC_REL) &&
            closetol(
                spec[(size_t)(nhsym - 1) * (size_t)nh1 +
                    (size_t)nh1 - 1],
                w->sspec_c[3], SPEC_ABS, SPEC_REL);
        report(w->name, "sspec-c", ok);
        ok = 1;
        for (i = 0, k = 0; k < nh1; i++, k += 4) {
            /* Narrow-band fits go ill-conditioned and
             * chaotic; pin only the stable ones. */
            if (fabsf(w->sbase_v[i]) > 1e6f)
                continue;
            if (!closetol(sb[k], w->sbase_v[i], SB_ABS,
                SB_REL))
                ok = 0;
        }
        report(w->name, "sbase", ok);
    }
    {
        /* Float spectra match int16 spectra on whole
         * samples. */
        static float ddf[336000];
        static float sb0[3840];
        static wsjtx_js8sync_cand_t c0[300];
        const float *sb;
        const wsjtx_js8sync_cand_t *cb;
        int na, nb, i, same = 1;

        make_tones(fc, 0);
        render("a_noisy", 0, 180000);
        check("setup-f",
            wsjtx_js8sync_setup(fs, 0, 200, 3000, 1.5f,
                1500) == 0);
        wsjtx_js8sync_symspec(fs, pcm);
        wsjtx_js8sync_search(fs);
        na = wsjtx_js8sync_ncand(fs);
        if (na > 300)
            na = 300;
        memcpy(c0, wsjtx_js8sync_cands(fs),
            (size_t)na * sizeof(*c0));
        memcpy(sb0, wsjtx_js8sync_sbase(fs),
            1920 * sizeof(*sb0));
        for (i = 0; i < 180000; i++)
            ddf[i] = (float)pcm[i];
        wsjtx_js8sync_symspec_f(fs, ddf);
        wsjtx_js8sync_search(fs);
        nb = wsjtx_js8sync_ncand(fs);
        cb = wsjtx_js8sync_cands(fs);
        sb = wsjtx_js8sync_sbase(fs);
        if (na != nb)
            same = 0;
        for (i = 0; i < na && same; i++) {
            if (c0[i].freq != cb[i].freq ||
                c0[i].xdt != cb[i].xdt ||
                c0[i].sync != cb[i].sync)
                same = 0;
        }
        for (i = 0; i < 1920 && same; i++) {
            if (sb0[i] != sb[i])
                same = 0;
        }
        check("symspec-f-equivalence", same);
    }
    wsjtx_js8code_free(fc);
    wsjtx_js8sync_free(fs);
    if (fails == 0)
        printf("js8sync: all ok\n");
    return fails != 0;
}
