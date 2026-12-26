/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/fst4code.h>
#include <wsjtx/fst4demod.h>
#include <wsjtx/fst4sync.h>
#include <wsjtx/jt77code.h>
#include "synth.h"
#include "fst4demod_vectors.inc"

/* Spectral tolerances. kissfft-vs-FFTW diffs plus libm
 * differences: tone powers match to 1e-3 relative except
 * deep nulls tens of dB down, where cancellation spreads
 * them to 1e-2 relative; the absolute floor covers those.
 * Normalized bit LLRs match to 1e-2 absolute and
 * relative. */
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
static float worst_rel_got;
static float worst_rel_want;

static int closetol(float got, float want, float abstol,
    float reltol)
{
    float d;

    if (isnan(got) || isnan(want))
        return isnan(got) && isnan(want);
    d = fabsf(got - want);
    if (d > worst_abs)
        worst_abs = d;
    if (fabsf(want) > 1e-30f && d / fabsf(want) > worst_rel) {
        worst_rel = d / fabsf(want);
        worst_rel_got = got;
        worst_rel_want = want;
    }
    return d <= abstol + reltol * fabsf(want);
}

static void make_tones(wsjtx_jt77code_t *jc, wsjtx_fst4code_t *fc,
    const char *msg, int tones[160])
{
    char c77[77];
    int8_t msgbits[101];
    int codeword[240];
    int iwspr = 0;
    int i3 = -1, n3 = -1;

    wsjtx_jt77code_pack77(jc, msg, &i3, &n3, c77);
    wsjtx_fst4code_encode(fc, c77, i3, n3, tones, codeword,
        msgbits, &iwspr);
}

static void render(const char *name, int ntrperiod,
    const int *tonestd, const int *tonecq, int16_t *iwave)
{
    int n = ntrperiod * 12000;

    if (strncmp(name, "s15", 3) == 0)
        wsjtx_synth_fst4(tonestd, 15, 1500.0f, 5.0f, 0.0f,
            11, iwave);
    else if (strncmp(name, "w15", 3) == 0)
        wsjtx_synth_fst4(tonestd, 15, 1500.0f, -8.0f, 0.0f,
            12, iwave);
    else if (strncmp(name, "d15", 3) == 0)
        wsjtx_synth_fst4mix(tonestd, 15, 1500.0f, 5.0f,
            tonecq, 1570.0f, 0.0f, 15, iwave);
    else if (strncmp(name, "n15", 3) == 0)
        wsjtx_synth_noisen(21, iwave, n);
    else if (strncmp(name, "s60", 3) == 0)
        wsjtx_synth_fst4(tonestd, 60, 1500.0f, 5.0f, 0.0f,
            13, iwave);
    else
        wsjtx_synth_fst4(tonestd, 300, 1500.0f, 5.0f, 0.0f,
            14, iwave);
}

int main(void)
{
    wsjtx_jt77code_t *jc = wsjtx_jt77code_alloc();
    wsjtx_fst4code_t *fc = wsjtx_fst4code_alloc();
    wsjtx_fst4sync_t *fs = wsjtx_fst4sync_alloc();
    wsjtx_fst4demod_t *fd = wsjtx_fst4demod_alloc();
    int tonestd[160];
    int tonecq[160];
    int v;

    check("alloc",
        jc != NULL && fc != NULL && fs != NULL && fd != NULL);
    if (jc == NULL || fc == NULL || fs == NULL || fd == NULL) {
        wsjtx_jt77code_free(jc);
        wsjtx_fst4code_free(fc);
        wsjtx_fst4sync_free(fs);
        wsjtx_fst4demod_free(fd);
        return 1;
    }
    check("bad nss", wsjtx_fst4demod_setup(fd, 0) != 0);
    make_tones(jc, fc, "KA1ABC WB9XYZ EN34", tonestd);
    make_tones(jc, fc, "CQ WB9XYZ EN34", tonecq);
    for (v = 0; v < fst4demod_nvec; v++) {
        const fst4demod_vec_t *w = &fst4demod_vec[v];
        wsjtx_complex_f *c2;
        int16_t *iwave;
        float bitmetrics[4 * 320];
        float s4[160 * 4];
        char tag[96];
        int n, nss, nfft2, is0, iend, ioffset;
        int nsync_qual = -1, badsync = -1;
        int i, c, ok = 1;

        n = w->ntrperiod * 12000;
        iwave = (int16_t *)malloc((size_t)n * sizeof(*iwave));
        if (iwave == NULL) {
            snprintf(tag, sizeof(tag), "malloc %s", w->name);
            check(tag, 0);
            continue;
        }
        render(w->name, w->ntrperiod, tonestd, tonecq, iwave);
        ok = wsjtx_fst4sync_setup(fs, w->ntrperiod, w->nfa,
            w->nfb, w->nfqso, 0, 0.0f) == 0;
        snprintf(tag, sizeof(tag), "setup %s", w->name);
        check(tag, ok);
        if (!ok) {
            free(iwave);
            continue;
        }
        wsjtx_fst4sync_search(fs, iwave, 0);
        free(iwave);
        nss = wsjtx_fst4sync_nss(fs);
        nfft2 = wsjtx_fst4sync_nfft2(fs);
        if (wsjtx_fst4demod_setup(fd, nss) != 0) {
            snprintf(tag, sizeof(tag), "dsetup %s", w->name);
            check(tag, 0);
            continue;
        }
        c2 = (wsjtx_complex_f *)malloc(
            (size_t)nfft2 * sizeof(*c2));
        if (c2 == NULL) {
            snprintf(tag, sizeof(tag), "malloc2 %s", w->name);
            check(tag, 0);
            continue;
        }
        wsjtx_fst4sync_downsample(fs, w->fc_sync, c2);
        ioffset = 0;
        if (w->ijitter == 1)
            ioffset = 1;
        else if (w->ijitter == 2)
            ioffset = -1;
        is0 = w->isbest + ioffset;
        iend = is0 + 160 * nss - 1;
        snprintf(tag, sizeof(tag), "framing %s", w->name);
        check(tag, is0 >= 0 && iend <= nfft2 - 1);
        if (is0 < 0 || iend > nfft2 - 1) {
            free(c2);
            continue;
        }
        memset(bitmetrics, 0, sizeof(bitmetrics));
        wsjtx_fst4demod_demod(fd, c2 + is0, bitmetrics, s4,
            &nsync_qual, &badsync);
        free(c2);
        snprintf(tag, sizeof(tag), "gates %s", w->name);
        if (badsync)
            check(tag, w->badsync == 1);
        else
            check(tag, w->badsync == 0 &&
                nsync_qual == w->nsync_qual);
        if (badsync != w->badsync)
            continue;
        ok = 1;
        for (i = 0; i < 160; i++) {
            for (c = 0; c < 4; c++) {
                ok &= closetol(s4[i * 4 + c], w->s4[i][c],
                    1e9f, 1e-3f);
            }
        }
        snprintf(tag, sizeof(tag), "s4 %s", w->name);
        check(tag, ok);
        ok = 1;
        for (i = 0; i < 320; i++) {
            for (c = 0; c < 4; c++) {
                ok &= closetol(bitmetrics[c * 320 + i],
                    w->bitmetrics[i][c], 1e-2f, 1e-2f);
            }
        }
        snprintf(tag, sizeof(tag), "bitmetrics %s", w->name);
        check(tag, ok);
    }
    {
        /* The data-bit gather over vector bits. */
        static const int src[4] = { 16, 92, 168, 244 };
        const fst4demod_vec_t *w = &fst4demod_vec[0];
        float flat[4 * 320];
        float llrs[4 * 240];
        int c, b, i, ok = 1;

        for (i = 0; i < 320; i++) {
            for (c = 0; c < 4; c++)
                flat[c * 320 + i] = w->bitmetrics[i][c];
        }
        wsjtx_fst4demod_llrs(flat, llrs);
        for (c = 0; c < 4; c++) {
            for (b = 0; b < 4; b++) {
                for (i = 0; i < 60; i++) {
                    if (llrs[c * 240 + b * 60 + i] !=
                        w->bitmetrics[src[b] + i][c])
                        ok = 0;
                }
            }
        }
        check("llrs gather", ok);
    }
    printf("worst abs %.3g rel %.3g\n", worst_abs, worst_rel);
    printf("worst rel entry got %.7g want %.7g\n",
        worst_rel_got, worst_rel_want);
    wsjtx_jt77code_free(jc);
    wsjtx_fst4code_free(fc);
    wsjtx_fst4sync_free(fs);
    wsjtx_fst4demod_free(fd);
    if (fails == 0)
        printf("fst4demod: all ok\n");
    return fails != 0;
}
