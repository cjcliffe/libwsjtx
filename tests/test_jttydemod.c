/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/jttydemod.h>
#include "jttydemod_vectors.inc"
#include "synth.h"

/* Correlation tolerances. Synth and reference-table
 * libm diffs plus reduction-order spread across
 * toolchains measure up to 1.8e-2 absolute; the
 * relative term covers large-magnitude symbols.
 * Decisions stay pinned exactly downstream. */
#define CORR_ABS 5e-2f
#define CORR_REL 2e-4f

static int fails = 0;
static float worst_abs;
static float worst_rel;
static float worst_got;
static float worst_want;
static float vio_excess;
static float vio_got;
static float vio_want;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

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
    {
        float excess = d - (abstol + reltol * fabsf(want));

        if (excess > vio_excess) {
            vio_excess = excess;
            vio_got = got;
            vio_want = want;
        }
    }
    return d <= abstol + reltol * fabsf(want);
}

static void report(const char *name, const char *what, int ok)
{
    char label[64];

    snprintf(label, sizeof(label), "%s %s", name, what);
    if (!ok) {
        printf("WORST %s: abs %.3g rel %.3g got %.9g want %.9g\n",
            label, worst_abs, worst_rel, worst_got,
            worst_want);
        printf("VIOL %s: excess %.3g got %.9g want %.9g\n",
            label, vio_excess, vio_got, vio_want);
    }
    check(label, ok);
}

int main(void)
{
    wsjtx_jttydemod_t *d;
    size_t v, n;

    d = wsjtx_jttydemod_alloc(192);
    if (d == NULL) {
        printf("FAIL alloc\n");
        return 1;
    }
    check("alloc-zero", wsjtx_jttydemod_alloc(0) == NULL);
    check("alloc-odd", wsjtx_jttydemod_alloc(191) == NULL);
    n = sizeof(jttydemod_cases) / sizeof(jttydemod_cases[0]);
    for (v = 0; v < n; v++) {
        const struct jttydemod_case *t = &jttydemod_cases[v];
        wsjtx_complex_f *bb;
        wsjtx_complex_f zsym[46][4];
        wsjtx_complex_f zhalf[46][4];
        int got;
        int ok;
        int s, k;

        bb = malloc((size_t)t->nout * sizeof(*bb));
        if (bb == NULL) {
            printf("FAIL alloc\n");
            return 1;
        }
        wsjtx_synth_jttybb(jttydemod_tones, 46, 192,
            t->snrdb, t->xdt, t->seed, bb, t->nout);
        got = wsjtx_jttydemod_correlate(d, bb, t->nout,
            t->start, &zsym[0][0], &zhalf[0][0], t->nsym);
        {
            char label[64];

            snprintf(label, sizeof(label), "%s avail", t->name);
            check(label, got == t->avail);
        }
        worst_abs = 0.0f;
        worst_rel = 0.0f;
        vio_excess = 0.0f;
        ok = 1;
        for (s = 0; s < 46; s++) {
            for (k = 0; k < 4; k++) {
                ok = ok && closetol(zsym[s][k].re,
                    t->zsym[s][k][0], CORR_ABS, CORR_REL);
                ok = ok && closetol(zsym[s][k].im,
                    t->zsym[s][k][1], CORR_ABS, CORR_REL);
            }
        }
        report(t->name, "zsym", ok);
        worst_abs = 0.0f;
        worst_rel = 0.0f;
        vio_excess = 0.0f;
        ok = 1;
        for (s = 0; s < 46; s++) {
            for (k = 0; k < 4; k++) {
                ok = ok && closetol(zhalf[s][k].re,
                    t->zhalf[s][k][0], CORR_ABS, CORR_REL);
                ok = ok && closetol(zhalf[s][k].im,
                    t->zhalf[s][k][1], CORR_ABS, CORR_REL);
            }
        }
        report(t->name, "zhalf", ok);
        free(bb);
    }
    {
        wsjtx_complex_f bb[192];
        wsjtx_complex_f zsym[2][4];
        wsjtx_complex_f zhalf[2][4];
        int got;
        int ok = 1;
        int k;

        memset(bb, 0, sizeof(bb));
        got = wsjtx_jttydemod_correlate(d, bb, 192, -1,
            &zsym[0][0], &zhalf[0][0], 2);
        ok = ok && got == 0;
        got = wsjtx_jttydemod_correlate(d, bb, 192, 192,
            &zsym[0][0], &zhalf[0][0], 2);
        ok = ok && got == 0;
        for (k = 0; k < 8; k++)
            ok = ok && (&zsym[0][0])[k].re == 0.0f &&
                (&zsym[0][0])[k].im == 0.0f &&
                (&zhalf[0][0])[k].re == 0.0f &&
                (&zhalf[0][0])[k].im == 0.0f;
        check("oob-zero", ok);
    }
    wsjtx_jttydemod_free(d);
    if (fails == 0)
        printf("all ok\n");
    return fails != 0;
}
