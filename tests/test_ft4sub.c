/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/ft4code.h>
#include <wsjtx/ft4sub.h>
#include <wsjtx/jt77code.h>
#include "synth.h"
#include "ft4sub_vectors.inc"

/* Measured worst across MSVC and GCC is 6.91e-7 on
 * residual energy, 3.05e-5 on min/max samples, and
 * 8.21e-7 on window samples. */
#define TOL_SUM 1e-3f
#define TOL_MM 10.0f
#define TOL_WIN 1e-2f

static int fails = 0;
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

static int16_t pcm[WSJTX_SYNTH_N];
static int tones_a[103];
static int tones_b[103];
static int tones_c[103];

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
    else if (strcmp(wav, "fdemod_early") == 0)
        wsjtx_synth_ft4(tones_a, 1500.0f, -10.0f, -0.7f,
            7007u, pcm);
    else if (strcmp(wav, "fdemod_ap") == 0)
        wsjtx_synth_ft4(tones_c, 1500.0f, -19.0f, 0.0f,
            7008u, pcm);
}

int main(void)
{
    wsjtx_jt77code_t *jc = wsjtx_jt77code_alloc();
    wsjtx_ft4code_t *fc = wsjtx_ft4code_alloc();
    wsjtx_ft4sub_t *sub = wsjtx_ft4sub_alloc();
    static float dd[WSJTX_SYNTH_N];
    char tag[64];
    int k, i;

    check("alloc", jc != NULL && fc != NULL && sub != NULL);
    if (jc == NULL || fc == NULL || sub == NULL)
        return 1;
    make_tones(jc, fc, "CQ K1ABC FN42", tones_a);
    make_tones(jc, fc, "CQ W2XYZ FN42", tones_b);
    make_tones(jc, fc, "K1ABC W9XYZ RR73", tones_c);
    for (k = 0; k < ft4sub_ncases; k++) {
        const ft4sub_case_t *c = &ft4sub_cases[k];
        float sumsq = 0.0f;
        float dmin = 1e30f, dmax = -1e30f;

        render(c->raw);
        for (i = 0; i < WSJTX_SYNTH_N; i++)
            dd[i] = (float)pcm[i];
        wsjtx_ft4sub_subtract(sub, dd, c->itone, c->f0,
            c->dt);
        for (i = 0; i < WSJTX_SYNTH_N; i++) {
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
            snprintf(tag, sizeof(tag),
                "sub[%d] sumsq got=%.7g want=%.7g", k, sumsq,
                c->sumsq);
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
                    c->widx[i], dd[c->widx[i] - 1],
                    c->wval[i]);
                check(tag, 0);
            }
        }
    }
    printf("worst sum=%.3g mm=%.3g win=%.3g\n", dev_sum,
        dev_mm, dev_win);
    if (fails == 0)
        printf("ft4sub: all ok\n");
    wsjtx_jt77code_free(jc);
    wsjtx_ft4code_free(fc);
    wsjtx_ft4sub_free(sub);
    return fails != 0;
}
