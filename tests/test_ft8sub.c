/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/ft8code.h>
#include <wsjtx/ft8sub.h>
#include <wsjtx/jt77code.h>
#include "synth.h"
#include "ft8demod_vectors.inc"
#include "ft8sub_vectors.inc"

/* The oracle computes spectra with FFTW while the port uses
 * kissfft; libm also differs. Measured worst dev across the
 * battery is 2.6e-3 dx, 4.2e-6 sumsq, 2.6 min/max, 2.4e-3
 * window on MSVC. */
#define TOL_DX 1e-2f
#define TOL_SUM 1e-3f
#define TOL_MM 10.0f
#define TOL_WIN 1e-2f

static int fails = 0;
static float dev_dx = 0.0f;
static float dev_sum = 0.0f;
static float dev_mm = 0.0f;
static float dev_win = 0.0f;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

static float fdev(float got, float want)
{
    float d = fabsf(got - want);

    if (fabsf(want) > 1.0f)
        d /= fabsf(want);
    return d;
}

static void render_stim(wsjtx_jt77code_t *jc, wsjtx_ft8code_t *fc,
    const ft8demod_stim_t *s, int16_t *pcm)
{
    if (s->kind == 2) {
        memset(pcm, 0, 180000 * sizeof(*pcm));
    } else if (s->kind == 1) {
        wsjtx_synth_noisen(s->seed, pcm, 180000);
    } else {
        char c77[77];
        int tones[79];
        int i3 = -1, n3 = -1;

        wsjtx_jt77code_pack77(jc, s->msg, &i3, &n3, c77);
        wsjtx_ft8code_encode(fc, c77, tones, NULL);
        wsjtx_synth_ft8(tones, s->f0, s->snrdb, s->xdt, s->seed,
            pcm);
    }
}

int main(void)
{
    wsjtx_jt77code_t *jc = wsjtx_jt77code_alloc();
    wsjtx_ft8code_t *fc = wsjtx_ft8code_alloc();
    wsjtx_ft8sub_t *sub = wsjtx_ft8sub_alloc();
    static int16_t pcm[180000];
    static float dd[180000];
    static float keep[180000];
    char tag[64];
    int k, i;

    check("alloc", jc != NULL && fc != NULL && sub != NULL);
    if (jc == NULL || fc == NULL || sub == NULL)
        return 1;
    for (k = 0; k < ft8sub_ncases; k++) {
        const ft8sub_case_t *c = &ft8sub_cases[k];
        float dx = -7.0f, sumsq = 0.0f;
        float dmin = 1e30f, dmax = -1e30f;
        int i2 = -99999;

        render_stim(jc, fc, &ft8demod_stim[c->stim], pcm);
        for (i = 0; i < 180000; i++)
            dd[i] = (float)pcm[i];
        memcpy(keep, dd, sizeof(dd));
        wsjtx_ft8sub_subtract(sub, dd, c->itone, c->f0, c->dt,
            c->refine);
        wsjtx_ft8sub_last_peak(sub, &dx, &i2);
        if (c->refine) {
            float d = fdev(dx, c->dx);

            if (d > dev_dx)
                dev_dx = d;
            snprintf(tag, sizeof(tag), "sub[%d] dx got=%.7g want=%.7g",
                k, dx, c->dx);
            check(tag, d <= TOL_DX);
            if (!c->bailed) {
                snprintf(tag, sizeof(tag), "sub[%d] i2", k);
                check(tag, i2 == c->i2);
            }
        }
        if (c->bailed) {
            snprintf(tag, sizeof(tag), "sub[%d] untouched", k);
            check(tag, memcmp(dd, keep, sizeof(dd)) == 0);
        }
        for (i = 0; i < 180000; i++) {
            sumsq += dd[i] * dd[i];
            if (dd[i] < dmin)
                dmin = dd[i];
            if (dd[i] > dmax)
                dmax = dd[i];
        }
        {
            float d = fdev(sumsq, c->sumsq);

            if (d > dev_sum)
                dev_sum = d;
            snprintf(tag, sizeof(tag), "sub[%d] sumsq got=%.7g want=%.7g",
                k, sumsq, c->sumsq);
            check(tag, d <= TOL_SUM);
        }
        {
            float d = fabsf(dmin - c->dmin);

            if (d > dev_mm)
                dev_mm = d;
            snprintf(tag, sizeof(tag), "sub[%d] dmin", k);
            check(tag, d <= TOL_MM);
        }
        {
            float d = fabsf(dmax - c->dmax);

            if (d > dev_mm)
                dev_mm = d;
            snprintf(tag, sizeof(tag), "sub[%d] dmax", k);
            check(tag, d <= TOL_MM);
        }
        for (i = 0; i < c->nw; i++) {
            float d = fdev(dd[c->widx[i] - 1], c->wval[i]);

            if (d > dev_win)
                dev_win = d;
            if (d > TOL_WIN) {
                snprintf(tag, sizeof(tag),
                    "sub[%d] w[%d] got=%.7g want=%.7g", k,
                    c->widx[i], dd[c->widx[i] - 1], c->wval[i]);
                check(tag, 0);
            }
        }
    }
    printf("worst dx=%.3g sum=%.3g mm=%.3g win=%.3g\n", dev_dx,
        dev_sum, dev_mm, dev_win);
    if (fails == 0)
        printf("ft8sub: all ok\n");
    wsjtx_jt77code_free(jc);
    wsjtx_ft8code_free(fc);
    wsjtx_ft8sub_free(sub);
    return fails != 0;
}
