/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/fst4code.h>
#include <wsjtx/fst4decode.h>
#include <wsjtx/fst4demod.h>
#include <wsjtx/fst4sync.h>
#include <wsjtx/jt77code.h>
#include "synth.h"
#include "fst4sync_vectors.inc"
#include "fst4decode_vectors.inc"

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

static int closetol(float got, float want, float abstol,
    float reltol)
{
    float d = fabsf(got - want);

    if (d > worst_abs)
        worst_abs = d;
    if (fabsf(want) > 1e-30f && d / fabsf(want) > worst_rel)
        worst_rel = d / fabsf(want);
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

static void render(const char *name,
    const int *tonestd, const int *tonecq, int16_t *iwave)
{
    if (strncmp(name, "s15", 3) == 0)
        wsjtx_synth_fst4(tonestd, 15, 1500.0f, 5.0f, 0.0f,
            11, iwave);
    else if (strncmp(name, "w15", 3) == 0)
        wsjtx_synth_fst4(tonestd, 15, 1500.0f, -8.0f, 0.0f,
            12, iwave);
    else if (strncmp(name, "d15", 3) == 0)
        wsjtx_synth_fst4mix(tonestd, 15, 1500.0f, 5.0f,
            tonecq, 1570.0f, 0.0f, 15, iwave);
    else if (strncmp(name, "s60", 3) == 0)
        wsjtx_synth_fst4(tonestd, 60, 1500.0f, 5.0f, 0.0f,
            13, iwave);
    else
        wsjtx_synth_fst4(tonestd, 300, 1500.0f, 5.0f, 0.0f,
            14, iwave);
}

static const fst4sync_vec_t *sync_vec(const char *name)
{
    int v;

    for (v = 0; v < fst4sync_nvec; v++) {
        if (strncmp(name, fst4sync_vec[v].name,
            strlen(fst4sync_vec[v].name)) == 0)
            return &fst4sync_vec[v];
    }
    return NULL;
}

int main(void)
{
    wsjtx_jt77code_t *jc = wsjtx_jt77code_alloc();
    wsjtx_fst4code_t *fc = wsjtx_fst4code_alloc();
    wsjtx_fst4sync_t *fs = wsjtx_fst4sync_alloc();
    wsjtx_fst4demod_t *fd = wsjtx_fst4demod_alloc();
    wsjtx_fst4decode_t *dd = NULL;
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
    dd = wsjtx_fst4decode_alloc(fc);
    check("decode alloc", dd != NULL);
    check("decode alloc null",
        wsjtx_fst4decode_alloc(NULL) == NULL);
    if (dd == NULL) {
        wsjtx_jt77code_free(jc);
        wsjtx_fst4code_free(fc);
        wsjtx_fst4sync_free(fs);
        wsjtx_fst4demod_free(fd);
        return 1;
    }
    {
        float llr[240];
        int m101[101];
        int cw[240];
        int nhard = 0;
        float dmin = 0.0f;

        for (v = 0; v < 240; v++)
            llr[v] = 5.0f;
        check("keff low",
            wsjtx_fst4decode_decode(dd, llr, 76, 2, 3, NULL,
                m101, cw, &nhard, &dmin) == -1);
        check("keff high",
            wsjtx_fst4decode_decode(dd, llr, 102, 2, 3, NULL,
                m101, cw, &nhard, &dmin) == -1);
        check("norder low",
            wsjtx_fst4decode_decode(dd, llr, 91, 2, -1, NULL,
                m101, cw, &nhard, &dmin) == -1);
        check("norder high",
            wsjtx_fst4decode_decode(dd, llr, 91, 2, 7, NULL,
                m101, cw, &nhard, &dmin) == -1);
    }
    make_tones(jc, fc, "KA1ABC WB9XYZ EN34", tonestd);
    make_tones(jc, fc, "CQ WB9XYZ EN34", tonecq);
    for (v = 0; v < fst4chain_nvec; v++) {
        const fst4chain_vec_t *w = &fst4chain_vec[v];
        const fst4sync_vec_t *sv = sync_vec(w->name);
        wsjtx_complex_f *c2;
        int16_t *iwave;
        float bitmetrics[4 * 320];
        float s4[160 * 4];
        float llrs[4 * 240];
        char tag[96];
        int n, nss, nfft2, is0, iend, ioffset;
        int nsync_qual = -1, badsync = -1;
        int itry, firstok = 0;
        float fc_sync;
        int isbest;

        if (sv == NULL ||
            w->icand < 1 || w->icand > sv->ncand) {
            snprintf(tag, sizeof(tag), "syncvec %s", w->name);
            check(tag, 0);
            continue;
        }
        fc_sync = sv->cand[w->icand - 1][2];
        isbest = sv->isbest[w->icand - 1];
        n = w->ntrperiod * 12000;
        iwave = (int16_t *)malloc((size_t)n * sizeof(*iwave));
        if (iwave == NULL) {
            snprintf(tag, sizeof(tag), "malloc %s", w->name);
            check(tag, 0);
            continue;
        }
        render(w->name, tonestd, tonecq, iwave);
        if (wsjtx_fst4sync_setup(fs, w->ntrperiod, w->nfa,
            w->nfb, w->nfqso, 0, 0.0f) != 0) {
            snprintf(tag, sizeof(tag), "setup %s", w->name);
            check(tag, 0);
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
        wsjtx_fst4sync_downsample(fs, fc_sync, c2);
        ioffset = 0;
        if (w->ijitter == 1)
            ioffset = 1;
        else if (w->ijitter == 2)
            ioffset = -1;
        is0 = isbest + ioffset;
        iend = is0 + 160 * nss - 1;
        if (is0 < 0 || iend > nfft2 - 1) {
            snprintf(tag, sizeof(tag), "framing %s", w->name);
            check(tag, 0);
            free(c2);
            continue;
        }
        memset(bitmetrics, 0, sizeof(bitmetrics));
        wsjtx_fst4demod_demod(fd, c2 + is0, bitmetrics, s4,
            &nsync_qual, &badsync);
        free(c2);
        snprintf(tag, sizeof(tag), "gates %s", w->name);
        check(tag, badsync == 0);
        if (badsync != 0)
            continue;
        wsjtx_fst4demod_llrs(bitmetrics, llrs);
        for (itry = 0; itry < 4; itry++) {
            const fst4try_t *t = &w->tries[itry];
            char c77[77];
            char msg[37];
            int8_t m8[101];
            int m101[101];
            int cw[240];
            int itone[160];
            int nhard = -1;
            float dmin = 0.0f;
            int ntype, i, ok;

            memset(msg, ' ', sizeof(msg));
            ntype = wsjtx_fst4decode_decode(dd,
                llrs + itry * 240, 91, 2, 3, NULL, m101, cw,
                &nhard, &dmin);
            ok = 1;
            for (i = 0; i < 240; i++) {
                if (cw[i] == 1)
                    break;
            }
            if (i == 240)
                nhard = -nhard;
            else {
                wsjtx_fst4code_unwhiten(m101, c77);
                ok &= wsjtx_jt77code_unpack77(jc, c77, 1,
                    msg) != 0;
            }
            snprintf(tag, sizeof(tag), "try %s/%d", w->name,
                itry);
            check(tag,
                ntype == t->ntype && nhard == t->nhard &&
                dmin == t->dmin &&
                memcmp(msg, t->msg, 37) == 0 && ok);
            if (firstok == 0 && nhard >= 0 && ok &&
                i < 240) {
                float xsnr = 0.0f;
                int nsnr = 0;

                firstok = itry + 1;
                for (i = 0; i < 101; i++)
                    m8[i] = (int8_t)m101[i];
                wsjtx_fst4code_tones(fc, m8, 0, itone);
                wsjtx_fst4decode_snr(w->ntrperiod,
                    wsjtx_fst4sync_nsps(fs), s4, itone,
                    sv->cand[w->icand - 1][4], &xsnr, &nsnr);
                snprintf(tag, sizeof(tag), "snr %s", w->name);
                check(tag,
                    firstok == w->firstok && nsnr == w->nsnr &&
                    closetol(xsnr, w->xsnr, 1e-2f, 1e-4f));
            }
        }
        if (firstok == 0) {
            snprintf(tag, sizeof(tag), "firstok %s", w->name);
            check(tag, w->firstok == 0);
        }
    }
    for (v = 0; v < fst4direct_nvec; v++) {
        const fst4direct_vec_t *w = &fst4direct_vec[v];
        float llr[240];
        char c77[77];
        char msg[37];
        int m101[101];
        int cw[240];
        char tag[96];
        int i3 = -1, n3 = -1, iwspr = 0;
        int codeword[240];
        int8_t msgbits[101];
        int tones[160];
        int ntype, nhard = -1;
        float dmin = 0.0f;
        int i, ok;

        wsjtx_jt77code_pack77(jc, w->msg0, &i3, &n3, c77);
        wsjtx_fst4code_encode(fc, c77, i3, n3, tones,
            codeword, msgbits, &iwspr);
        for (i = 0; i < 240; i++)
            llr[i] = (codeword[i] == 1) ? 5.0f : -5.0f;
        for (i = 0; i < w->nflip; i++)
            llr[i] = -llr[i];
        memset(msg, ' ', sizeof(msg));
        ntype = wsjtx_fst4decode_decode(dd, llr, w->keff,
            w->maxosd, w->norder, NULL, m101, cw, &nhard,
            &dmin);
        ok = 1;
        for (i = 0; i < 240; i++) {
            if (cw[i] == 1)
                break;
        }
        if (w->ntype == 0) {
            snprintf(tag, sizeof(tag), "direct %s", w->tag);
            check(tag,
                ntype == 0 && nhard == w->nhard &&
                dmin == w->dmin);
            continue;
        }
        if (i == 240)
            nhard = -nhard;
        else {
            wsjtx_fst4code_unwhiten(m101, c77);
            ok &= wsjtx_jt77code_unpack77(jc, c77, 1,
                msg) != 0;
        }
        if (strcmp(w->tag, "rescue") == 0)
            ok &= (ntype == 2 || ntype == 3);
        else
            ok &= (ntype == w->ntype);
        ok &= (nhard == w->nhard && dmin == w->dmin &&
            memcmp(msg, w->msg, 37) == 0);
        for (i = 0; i < 240; i++)
            ok &= (cw[i] == w->cw[i]);
        snprintf(tag, sizeof(tag), "direct %s", w->tag);
        check(tag, ok);
    }
    printf("worst abs %.3g rel %.3g\n", worst_abs, worst_rel);
    wsjtx_jt77code_free(jc);
    wsjtx_fst4code_free(fc);
    wsjtx_fst4sync_free(fs);
    wsjtx_fst4demod_free(fd);
    wsjtx_fst4decode_free(dd);
    if (fails == 0)
        printf("fst4decode: all ok\n");
    return fails != 0;
}
