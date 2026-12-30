/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/js8white.h>
#include "js8white_vectors.inc"

#define LLR_ABS 1e-4f
#define LLR_REL 1e-5f

static int fails = 0;
static float worst_abs = 0.0f;
static float worst_rel = 0.0f;

static int closetol(float got, float want)
{
    float d = fabsf(got - want);
    float rel = d / (fabsf(want) + 1e-30f);

    if (d > worst_abs)
        worst_abs = d;
    if (rel > worst_rel)
        worst_rel = rel;
    return d <= LLR_ABS + LLR_REL * fabsf(want);
}

int main(void)
{
    int c, i;

    for (c = 0; c < js8white_ncases; c++) {
        const js8white_case_t *v = &js8white_cases[c];
        wsjtx_js8white_blend_t blend;
        float llr0[174], llr1[174];
        int applied = -1, erasure = -1;
        size_t nerasures = 9999;

        memcpy(blend.numerators, v->numerators,
            sizeof(blend.numerators));
        blend.amplitude = (double)v->amplitude;
        blend.alpha = v->alpha;
        wsjtx_js8white_process(v->s1, v->winners,
            v->erasure, v->has_blend ? &blend : NULL,
            v->scale, llr0, llr1, &applied, &erasure,
            &nerasures);
        if (applied != v->applied) {
            printf("FAIL applied-%s got %d want %d\n",
                v->name, applied, v->applied);
            fails++;
        }
        if (erasure != v->erasure_applied) {
            printf("FAIL erasure-%s got %d want %d\n",
                v->name, erasure, v->erasure_applied);
            fails++;
        }
        if (nerasures != (size_t)v->nerasures) {
            printf("FAIL count-%s got %lu want %lu\n",
                v->name, (unsigned long)nerasures,
                v->nerasures);
            fails++;
        }
        for (i = 0; i < 174; i++) {
            if (!closetol(llr0[i], v->llr0[i])) {
                printf("FAIL llr0-%s.%d got %.9g"
                    " want %.9g\n", v->name, i, llr0[i],
                    v->llr0[i]);
                fails++;
            }
            if (!closetol(llr1[i], v->llr1[i])) {
                printf("FAIL llr1-%s.%d got %.9g"
                    " want %.9g\n", v->name, i, llr1[i],
                    v->llr1[i]);
                fails++;
            }
        }
    }
    if (fails == 0)
        printf("js8white: all ok (worst abs %.3g rel %.3g)\n",
            worst_abs, worst_rel);
    return fails != 0;
}
