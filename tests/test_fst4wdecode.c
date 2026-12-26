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
#include <wsjtx/fst4wdecode.h>
#include <wsjtx/jt77code.h>
#include "synth.h"
#include "fst4wdecode_vectors.inc"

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

static void wmessage(wsjtx_jt77code_t *jc, const int *m74,
    char c77[77], char msg[37])
{
    int i;

    for (i = 0; i < 50; i++)
        c77[i] = m74[i] == 1 ? '1' : '0';
    memcpy(c77 + 50, "000000000000000000000110000", 27);
    memset(msg, ' ', 37);
    wsjtx_jt77code_unpack77(jc, c77, 1, msg);
}

int main(void)
{
    wsjtx_jt77code_t *jc = wsjtx_jt77code_alloc();
    wsjtx_fst4code_t *fc = wsjtx_fst4code_alloc();
    wsjtx_fst4sync_t *fs = wsjtx_fst4sync_alloc();
    wsjtx_fst4demod_t *fd = wsjtx_fst4demod_alloc();
    wsjtx_fst4wdecode_t *wd = NULL;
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
    wd = wsjtx_fst4wdecode_alloc(fc);
    check("wdecode alloc", wd != NULL);
    check("wdecode alloc null",
        wsjtx_fst4wdecode_alloc(NULL) == NULL);
    wsjtx_fst4wdecode_free(NULL);
    if (wd == NULL) {
        wsjtx_jt77code_free(jc);
        wsjtx_fst4code_free(fc);
        wsjtx_fst4sync_free(fs);
        wsjtx_fst4demod_free(fd);
        return 1;
    }
    {
        float llr[240];
        int m74[74];
        int cw[240];
        int nhard = -1;
        float dmin = 0.0f;
        int i;

        for (i = 0; i < 240; i++)
            llr[i] = 5.0f;
        check("bad keff",
            wsjtx_fst4wdecode_decode(wd, llr, 49, 2, 3, m74,
                cw, &nhard, &dmin) == -1 &&
            wsjtx_fst4wdecode_decode(wd, llr, 75, 2, 3, m74,
                cw, &nhard, &dmin) == -1);
        check("bad norder",
            wsjtx_fst4wdecode_decode(wd, llr, 66, 2, -1, m74,
                cw, &nhard, &dmin) == -1 &&
            wsjtx_fst4wdecode_decode(wd, llr, 66, 2, 5, m74,
                cw, &nhard, &dmin) == -1);
        check("keff edges",
            wsjtx_fst4wdecode_decode(wd, llr, 50, 2, 3, m74,
                cw, &nhard, &dmin) != -1 &&
            wsjtx_fst4wdecode_decode(wd, llr, 74, 2, 3, m74,
                cw, &nhard, &dmin) != -1);
    }
    for (v = 0; v < fst4wdirect_nvec; v++) {
        const fst4wdirect_vec_t *w = &fst4wdirect_vec[v];
        float llr[240];
        char c77[77];
        char msg[37];
        char tag[96];
        int m74[74];
        int cw[240];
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
        ok = (iwspr == 1);
        for (i = 0; i < 240; i++)
            llr[i] = (codeword[i] == 1) ? 5.0f : -5.0f;
        if (w->f1b >= w->f1a) {
            for (i = w->f1a; i <= w->f1b; i++)
                llr[i - 1] = -llr[i - 1];
        }
        if (w->f2b >= w->f2a) {
            for (i = w->f2a; i <= w->f2b; i++)
                llr[i - 1] = -llr[i - 1];
        }
        ntype = wsjtx_fst4wdecode_decode(wd, llr, w->keff,
            w->maxosd, w->norder, m74, cw, &nhard, &dmin);
        snprintf(tag, sizeof(tag), "direct %s", w->tag);
        if (w->ntype == 0) {
            check(tag,
                ok && ntype == 0 && nhard == w->nhard &&
                dmin == w->dmin);
            continue;
        }
        for (i = 0; i < 240; i++) {
            if (cw[i] == 1)
                break;
        }
        if (i == 240)
            nhard = -nhard;
        else {
            char c2[77];

            wmessage(jc, m74, c2, msg);
            ok &= wsjtx_jt77code_unpack77(jc, c2, 1,
                msg) != 0;
        }
        ok &= (ntype == w->ntype);
        ok &= (nhard == w->nhard && dmin == w->dmin &&
            memcmp(msg, w->msg, 37) == 0);
        for (i = 0; i < 240; i++)
            ok &= (cw[i] == w->cw[i]);
        check(tag, ok);
    }
    for (v = 0; v < fst4wchain_nvec; v++) {
        const fst4wchain_vec_t *w = &fst4wchain_vec[v];
        wsjtx_complex_f *c2;
        int16_t *iwave;
        float bitmetrics[4 * 320];
        float s4[160 * 4];
        float llrs[4 * 240];
        float llr[240];
        char tag[96];
        int tones[160];
        int n, nss, nfft2, is0, iend, ioffset;
        int nsync_qual = -1, badsync = -1;
        int firstok = 0;
        float xsnr = 0.0f;
        int nsnr = 0;
        int itone[160];
        int i, itry;

        {
            char c77[77];
            int8_t msgbits[101];
            int codeword[240];
            int iwspr = 0;
            int i3 = -1, n3 = -1;

            wsjtx_jt77code_pack77(jc, "K1JT EN50 30", &i3,
                &n3, c77);
            wsjtx_fst4code_encode(fc, c77, i3, n3, tones,
                codeword, msgbits, &iwspr);
        }
        n = w->ntrperiod * 12000;
        iwave = (int16_t *)malloc((size_t)n * sizeof(*iwave));
        if (iwave == NULL) {
            snprintf(tag, sizeof(tag), "malloc %s", w->tag);
            check(tag, 0);
            continue;
        }
        wsjtx_synth_fst4(tones, w->ntrperiod, w->freq,
            w->snr, 0.0f, (uint32_t)w->seed, iwave);
        if (wsjtx_fst4sync_setup(fs, w->ntrperiod, 1400,
            1600, 1500, 0, 0.0f) != 0) {
            snprintf(tag, sizeof(tag), "setup %s", w->tag);
            check(tag, 0);
            free(iwave);
            continue;
        }
        wsjtx_fst4sync_search(fs, iwave, 0);
        free(iwave);
        if (w->icand > wsjtx_fst4sync_ncand(fs)) {
            snprintf(tag, sizeof(tag), "ncand %s", w->tag);
            check(tag, 0);
            continue;
        }
        nss = wsjtx_fst4sync_nss(fs);
        nfft2 = wsjtx_fst4sync_nfft2(fs);
        if (wsjtx_fst4demod_setup(fd, nss) != 0) {
            snprintf(tag, sizeof(tag), "dsetup %s", w->tag);
            check(tag, 0);
            continue;
        }
        c2 = (wsjtx_complex_f *)malloc(
            (size_t)nfft2 * sizeof(*c2));
        if (c2 == NULL) {
            snprintf(tag, sizeof(tag), "malloc2 %s",
                w->tag);
            check(tag, 0);
            continue;
        }
        {
            const wsjtx_fst4sync_cand_t *c =
                &wsjtx_fst4sync_cands(fs)[w->icand - 1];

            wsjtx_fst4sync_downsample(fs, c->fc_sync, c2);
            is0 = c->isbest;
        }
        ioffset = 0;
        if (w->ijitter == 1)
            ioffset = 1;
        else if (w->ijitter == 2)
            ioffset = -1;
        is0 += ioffset;
        iend = is0 + 160 * nss - 1;
        if (is0 < 0 || iend > nfft2 - 1) {
            snprintf(tag, sizeof(tag), "framing %s",
                w->tag);
            check(tag, 0);
            free(c2);
            continue;
        }
        memset(bitmetrics, 0, sizeof(bitmetrics));
        wsjtx_fst4demod_demod(fd, c2 + is0, bitmetrics, s4,
            &nsync_qual, &badsync);
        free(c2);
        snprintf(tag, sizeof(tag), "gates %s", w->tag);
        check(tag, badsync == 0);
        if (badsync != 0)
            continue;
        wsjtx_fst4demod_llrs(bitmetrics, llrs);
        for (itry = 0; itry < 4; itry++) {
            const fst4wtry_t *t = &w->tries[itry];
            char msg[37];
            int m74[74];
            int cw[240];
            int nhard = -1;
            float dmin = 0.0f;
            int ntype, ok;

            for (i = 0; i < 240; i++)
                llr[i] = llrs[itry * 240 + i];
            memset(msg, ' ', sizeof(msg));
            ntype = wsjtx_fst4wdecode_decode(wd, llr, w->keff,
                w->maxosd, w->norder, m74, cw, &nhard,
                &dmin);
            ok = 1;
            for (i = 0; i < 240; i++) {
                if (cw[i] == 1)
                    break;
            }
            if (t->ntype == 0) {
                snprintf(tag, sizeof(tag), "chain %s/%d",
                    w->tag, itry + 1);
                check(tag,
                    ntype == 0 && nhard == t->nhard &&
                    dmin == t->dmin);
                continue;
            }
            if (i == 240)
                nhard = -nhard;
            else {
                char cbits[77];

                wmessage(jc, m74, cbits, msg);
                ok &= wsjtx_jt77code_unpack77(jc, cbits, 1,
                    msg) != 0;
            }
            ok &= (ntype == t->ntype && nhard == t->nhard &&
                memcmp(msg, t->msg, 37) == 0);
            if (t->dmin == 0.0f)
                ok &= (dmin == 0.0f);
            else
                ok &= closetol(dmin, t->dmin, 1e-2f, 1e-4f);
            snprintf(tag, sizeof(tag), "chain %s/%d", w->tag,
                itry + 1);
            check(tag, ok);
            if (firstok == 0 && nhard >= 0) {
                int8_t m8[101];
                int q;

                firstok = itry + 1;
                for (q = 0; q < 74; q++)
                    m8[q] = (int8_t)m74[q];
                wsjtx_fst4code_tones(fc, m8, 1, itone);
            }
        }
        if (firstok != 0) {
            const wsjtx_fst4sync_cand_t *c =
                &wsjtx_fst4sync_cands(fs)[w->icand - 1];

            wsjtx_fst4decode_snr(w->ntrperiod,
                wsjtx_fst4sync_nsps(fs), s4, itone, c->sbase,
                &xsnr, &nsnr);
        }
        snprintf(tag, sizeof(tag), "snr %s", w->tag);
        check(tag,
            firstok != 0 && nsnr == w->nsnr &&
            closetol(xsnr, w->xsnr, 1e-2f, 1e-4f));
    }
    printf("worst abs %.3g rel %.3g\n", worst_abs, worst_rel);
    wsjtx_jt77code_free(jc);
    wsjtx_fst4code_free(fc);
    wsjtx_fst4sync_free(fs);
    wsjtx_fst4demod_free(fd);
    wsjtx_fst4wdecode_free(wd);
    if (fails == 0)
        printf("fst4wdecode: all ok\n");
    return fails != 0;
}
