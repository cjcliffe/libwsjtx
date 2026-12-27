/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/wsprcode.h>
#include <wsjtx/wsprdemod.h>
#include <wsjtx/wsprsync.h>
#include "synth.h"
#include "wsprdemod_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

static int closef(float a, float b)
{
    float d = fabsf(a - b);
    float m = fabsf(a) > fabsf(b) ? fabsf(a) : fabsf(b);

    return d <= 1e-4f * m + 1e-6f;
}

static const char *msgs[2] = {
    "K1ABC FN42 33",
    "W9XYZ EN50 30"
};

typedef struct {
    const char *tag;
    int kind;
    float f0, snr, xdt, drift;
    float f1, snr1, f2, snr2;
    unsigned seed;
    int msgidx;
} fix_t;

static const fix_t fixes[5] = {
    { "strong", 0, 1540.0f, -5.0f, 0.0f, 0.0f,
      0, 0, 0, 0, 11u, 0 },
    { "weak", 0, 1560.0f, -28.0f, 1.0f, 0.0f,
      0, 0, 0, 0, 12u, 0 },
    { "drift", 0, 1440.0f, -10.0f, 0.0f, 1.0f,
      0, 0, 0, 0, 13u, 0 },
    { "dual", 1, 0, 0, 0, 0, 1440.0f, -15.0f, 1560.0f,
      -20.0f, 14u, 0 },
    { "noise", 2, 0, 0, 0, 0, 0, 0, 0, 0, 15u, 0 }
};

static int16_t pcm[WSJTX_SYNTH_WSPRN];
static float idat[WSJTX_WSPR_NFFT2];
static float qdat[WSJTX_WSPR_NFFT2];

static int render(const fix_t *fx)
{
    int itone[WSJTX_SYNTH_WSPRNSYM];
    int itone2[WSJTX_SYNTH_WSPRNSYM];

    if (fx->kind == 0) {
        if (!wsjtx_wsprcode_channel_symbols(msgs[fx->msgidx],
            itone))
            return 0;
        wsjtx_synth_wspr(itone, fx->f0, fx->snr, fx->xdt,
            fx->drift, fx->seed, pcm);
    } else if (fx->kind == 1) {
        if (!wsjtx_wsprcode_channel_symbols(msgs[0],
            itone))
            return 0;
        if (!wsjtx_wsprcode_channel_symbols(msgs[1],
            itone2))
            return 0;
        wsjtx_synth_wsprmix(itone, fx->f1, fx->snr1,
            itone2, fx->f2, fx->snr2, fx->seed, pcm);
    } else {
        wsjtx_synth_noisen(fx->seed, pcm,
            WSJTX_SYNTH_WSPRN);
    }
    return 1;
}

static void check_refine(const char *tag,
    const wsprdemodcand_vec_t *e, float f, float snr,
    int shift, float drift, float sync)
{
    char name[64];

    snprintf(name, sizeof(name), "refine %s", tag);
    check(name,
        f == e->freq && closef(snr, e->snr) &&
        shift == e->shift && drift == e->drift &&
        closef(sync, e->sync));
}

int main(void)
{
    wsjtx_wsprsync_t *s = wsjtx_wsprsync_alloc();
    wsjtx_wsprsync_cand_t coarse[WSJTX_WSPR_NCAND];
    wsjtx_wsprsync_opts_t opts;
    unsigned char symbols[162];
    int v;

    if (s == NULL) {
        printf("FAIL alloc\n");
        return 1;
    }
    opts.fmin = -110.0f;
    opts.fmax = 110.0f;
    opts.maxdrift = 4;
    opts.more = 0;
    opts.wspr15 = 0;
    for (v = 0; v < wsprdemod_nvec; v++) {
        const wsprdemod_vec_t *w = &wsprdemod_vec[v];
        const fix_t *fx = &fixes[v];
        float rf[16];
        int rshift[16];
        float rdrift[16];
        char tag[64];
        int npk, i, d, ok;

        snprintf(tag, sizeof(tag), "render %s", w->tag);
        check(tag,
            strcmp(fx->tag, w->tag) == 0 && render(fx));
        wsjtx_wsprsync_condition(s, pcm, idat, qdat);
        wsjtx_wsprsync_spectra(s, idat, qdat,
            WSJTX_WSPR_NFFT2);
        npk = wsjtx_wsprsync_candidates(s, &opts, coarse,
            WSJTX_WSPR_NCAND);
        snprintf(tag, sizeof(tag), "npk %s", w->tag);
        check(tag, npk == w->npk);
        for (i = 0; i < npk; i++) {
            float f = coarse[i].freq;
            int shift = coarse[i].shift;
            float drift = coarse[i].drift;
            float sync = coarse[i].sync;

            wsjtx_wsprdemod_refine(idat, qdat,
                WSJTX_WSPR_NFFT2, &f, &shift, &drift,
                &sync, 0);
            rf[i] = f;
            rshift[i] = shift;
            rdrift[i] = drift;
            snprintf(tag, sizeof(tag), "%s r0 %d", w->tag,
                i);
            check_refine(tag, &w->r0[i], f, coarse[i].snr,
                shift, drift, sync);
            f = coarse[i].freq;
            shift = coarse[i].shift;
            drift = coarse[i].drift;
            sync = coarse[i].sync;
            wsjtx_wsprdemod_refine(idat, qdat,
                WSJTX_WSPR_NFFT2, &f, &shift, &drift,
                &sync, 2);
            snprintf(tag, sizeof(tag), "%s r2 %d", w->tag,
                i);
            check_refine(tag, &w->r2[i], f, coarse[i].snr,
                shift, drift, sync);
        }
        ok = 1;
        for (d = 0; d < w->ndet; d++) {
            const wsprdemoddet_vec_t *e = &w->det[d];

            wsjtx_wsprdemod_detect(idat, qdat,
                WSJTX_WSPR_NFFT2, symbols, rf[e->cand],
                rshift[e->cand] + e->ii, rdrift[e->cand],
                50, e->block, e->bitm);
            {
                int nd = 0;
                int bad = 0;
                int k;

                for (k = 0; k < 162; k++) {
                    int dd = abs((int)symbols[k] -
                        (int)e->sym[k]);

                    if (dd > 1)
                        bad++;
                    else
                        nd += dd;
                }
                ok &= (bad == 0 && nd <= 8 && closef(
                    wsjtx_wsprdemod_rms(symbols), e->rms));
            }
        }
        snprintf(tag, sizeof(tag), "detect %s", w->tag);
        check(tag, ok);
    }
    wsjtx_wsprsync_free(s);
    if (fails == 0)
        printf("wsprdemod: all ok\n");
    return fails != 0;
}
