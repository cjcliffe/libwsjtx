/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/wsprcode.h>
#include <wsjtx/wsprsync.h>
#include "synth.h"
#include "wsprsync_vectors.inc"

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

static int16_t pcm[WSJTX_SYNTH_WSPRN];
static float idat[WSJTX_WSPR_NFFT2];
static float qdat[WSJTX_WSPR_NFFT2];

static int render(const wsprsync_vec_t *w)
{
    int itone[WSJTX_SYNTH_WSPRNSYM];
    int itone2[WSJTX_SYNTH_WSPRNSYM];

    if (w->kind == 0) {
        if (!wsjtx_wsprcode_channel_symbols(msgs[w->msgidx],
            itone))
            return 0;
        wsjtx_synth_wspr(itone, w->f0, w->snr, w->xdt,
            w->drift, w->seed, pcm);
    } else if (w->kind == 1) {
        if (!wsjtx_wsprcode_channel_symbols(msgs[0],
            itone))
            return 0;
        if (!wsjtx_wsprcode_channel_symbols(msgs[1],
            itone2))
            return 0;
        wsjtx_synth_wsprmix(itone, w->f1, w->snr1, itone2,
            w->f2, w->snr2, w->seed, pcm);
    } else {
        wsjtx_synth_noisen(w->seed, pcm, WSJTX_SYNTH_WSPRN);
    }
    return 1;
}

static void check_peaks(const char *tag,
    const wsprsync_vec_t *w, wsjtx_wsprsync_t *s,
    int base, int count)
{
    char name[64];
    int ok = (wsjtx_wsprsync_npeak(s) == count);
    int i;

    for (i = 0; i < count; i++) {
        float freq = 0.0f, snr = 0.0f;

        wsjtx_wsprsync_peak(s, i, &freq, &snr);
        ok &= (freq == w->cand[base + i].freq &&
            closef(snr, w->cand[base + i].snr));
    }
    snprintf(name, sizeof(name), "peaks %s %s", w->tag, tag);
    check(name, ok);
}

static void check_rows(const char *tag,
    const wsprsync_vec_t *w, wsjtx_wsprsync_cand_t *got,
    int base, int count)
{
    char name[64];
    int ok = 1;
    int i;

    for (i = 0; i < count; i++) {
        const wsprsynccand_vec_t *e = &w->cand[base + i];

        ok &= (got[i].freq == e->freq &&
            closef(got[i].snr, e->snr) &&
            got[i].shift == e->shift &&
            got[i].drift == e->drift &&
            closef(got[i].sync, e->sync));
    }
    snprintf(name, sizeof(name), "rows %s %s", w->tag, tag);
    check(name, ok);
}

int main(void)
{
    wsjtx_wsprsync_t *s = wsjtx_wsprsync_alloc();
    wsjtx_wsprsync_cand_t got[WSJTX_WSPR_NCAND];
    wsjtx_wsprsync_opts_t opts;
    int v;

    if (s == NULL) {
        printf("FAIL alloc\n");
        return 1;
    }
    wsjtx_wsprsync_free(NULL);
    for (v = 0; v < wsprsync_nvec; v++) {
        const wsprsync_vec_t *w = &wsprsync_vec[v];
        const float *psavg;
        const float *smspec;
        char tag[64];
        int n, i, ok, npk;
        double si, sq;

        snprintf(tag, sizeof(tag), "render %s", w->tag);
        check(tag, render(w));
        n = wsjtx_wsprsync_condition(s, pcm, idat, qdat);
        snprintf(tag, sizeof(tag), "condn %s", w->tag);
        check(tag, n == WSJTX_WSPR_NFFT2);
        si = 0.0;
        sq = 0.0;
        for (i = 0; i < n; i++) {
            si += (double)idat[i] * idat[i];
            sq += (double)qdat[i] * qdat[i];
        }
        ok = (closef((float)sqrt(si / n), w->rmsi) &&
            closef((float)sqrt(sq / n), w->rmsq));
        for (i = 0; i < 8; i++)
            ok &= (closef(idat[i < 4 ? i : (i < 6 ?
                n / 2 + i - 4 : n - 8 + i)], w->condi[i]) &&
                closef(qdat[i < 4 ? i : (i < 6 ? n / 2 + i -
                4 : n - 8 + i)], w->condq[i]));
        snprintf(tag, sizeof(tag), "cond %s", w->tag);
        check(tag, ok);
        n = wsjtx_wsprsync_spectra(s, idat, qdat,
            WSJTX_WSPR_NFFT2);
        snprintf(tag, sizeof(tag), "nffts %s", w->tag);
        check(tag, n == WSJTX_WSPR_NFFTS &&
            wsjtx_wsprsync_nffts(s) == n);
        psavg = wsjtx_wsprsync_psavg(s);
        si = 0.0;
        for (i = 0; i < 512; i++)
            si += psavg[i];
        ok = closef((float)(si / 512.0), w->psmean);
        {
            static const int at[7] = { 0, 100, 200, 256,
                300, 400, 511
            };

            for (i = 0; i < 7; i++)
                ok &= closef(psavg[at[i]], w->psavg[i]);
        }
        snprintf(tag, sizeof(tag), "psavg %s", w->tag);
        check(tag, ok);
        opts.fmin = -110.0f;
        opts.fmax = 110.0f;
        opts.maxdrift = 4;
        opts.more = 0;
        npk = wsjtx_wsprsync_candidates(s, &opts, got, 200);
        snprintf(tag, sizeof(tag), "npk %s", w->tag);
        check(tag, npk == w->peak_npk);
        smspec = wsjtx_wsprsync_smspec(s);
        ok = closef(wsjtx_wsprsync_noise(s), w->noise);
        for (i = 0; i < 411; i++)
            ok &= closef(smspec[i], w->smspec[i]);
        snprintf(tag, sizeof(tag), "smspec %s", w->tag);
        check(tag, ok);
        check_peaks("std", w, s, 0, w->peak_npk);
        check_rows("coarse4", w, got, w->peak_npk,
            w->coarse4_npk);
        opts.maxdrift = 0;
        npk = wsjtx_wsprsync_candidates(s, &opts, got, 200);
        snprintf(tag, sizeof(tag), "npk0 %s", w->tag);
        check(tag, npk == w->coarse0_npk);
        check_rows("coarse0", w, got,
            w->peak_npk + w->coarse4_npk, w->coarse0_npk);
        opts.maxdrift = 4;
        opts.more = 1;
        npk = wsjtx_wsprsync_candidates(s, &opts, got, 200);
        snprintf(tag, sizeof(tag), "more %s", w->tag);
        check(tag, npk == w->more_npk);
        check_peaks("more", w, s,
            w->peak_npk + w->coarse4_npk + w->coarse0_npk,
            w->more_npk);
    }
    wsjtx_wsprsync_free(s);
    if (fails == 0)
        printf("wsprsync: all ok\n");
    return fails != 0;
}
