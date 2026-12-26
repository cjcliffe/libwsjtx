/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/fst4ap.h>
#include <wsjtx/fst4code.h>
#include <wsjtx/fst4decode.h>
#include <wsjtx/fst4demod.h>
#include <wsjtx/fst4sync.h>
#include <wsjtx/jt77code.h>
#include "synth.h"
#include "fst4sync_vectors.inc"
#include "fst4ap_vectors.inc"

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

static void make_calls(const char *my, const char *hi,
    char my12[12], char hi12[12])
{
    memset(my12, ' ', 12);
    memcpy(my12, my, strlen(my));
    memset(hi12, ' ', 12);
    memcpy(hi12, hi, strlen(hi));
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
    if (dd == NULL) {
        wsjtx_jt77code_free(jc);
        wsjtx_fst4code_free(fc);
        wsjtx_fst4sync_free(fs);
        wsjtx_fst4demod_free(fd);
        return 1;
    }
    for (v = 0; v < fst4apbits_nvec; v++) {
        const fst4apbits_vec_t *w = &fst4apbits_vec[v];
        char my12[12], hi12[12];
        char tag[96];
        int apbits[77];
        int i, ok;

        make_calls(w->mycall, w->hiscall, my12, hi12);
        wsjtx_fst4ap_encode(jc, my12, hi12, apbits);
        ok = 1;
        for (i = 0; i < 77; i++)
            ok &= (apbits[i] == w->apbits[i]);
        snprintf(tag, sizeof(tag), "apbits %s/%s",
            w->mycall, w->hiscall);
        check(tag, ok);
    }
    for (v = 0; v < 6; v++) {
        char tag[96];
        int p, ok;

        snprintf(tag, sizeof(tag), "npasses %d", v);
        check(tag, wsjtx_fst4ap_npasses(v) ==
            fst4ap_nappasses[v]);
        ok = 1;
        for (p = 1; p <= 4; p++) {
            ok &= (wsjtx_fst4ap_iaptype(v, p, 0) ==
                fst4ap_naptypes[v][p - 1]);
            ok &= (wsjtx_fst4ap_iaptype(v, p, 1) == 1);
        }
        ok &= (wsjtx_fst4ap_iaptype(v, 0, 0) == 0);
        ok &= (wsjtx_fst4ap_iaptype(v, 5, 0) == 0);
        snprintf(tag, sizeof(tag), "iaptype %d", v);
        check(tag, ok);
    }
    check("npasses range",
        wsjtx_fst4ap_npasses(-1) == 0 &&
        wsjtx_fst4ap_npasses(6) == 0);
    check("iaptype range",
        wsjtx_fst4ap_iaptype(-1, 1, 0) == 0 &&
        wsjtx_fst4ap_iaptype(6, 1, 0) == 0);
    {
        char my12[12], hi12[12];
        float llr[240];
        int8_t apmask[240];
        int apbits[77];
        int i, ok, rc;
        static const int tails[3] = { 4, 5, 6 };

        make_calls("", "", my12, hi12);
        wsjtx_fst4ap_encode(jc, my12, hi12, apbits);
        for (i = 0; i < 240; i++) {
            llr[i] = 0.0f;
            apmask[i] = 0;
        }
        rc = wsjtx_fst4ap_apply(apbits, 1, 1.0f, llr,
            apmask);
        ok = (rc == 1);
        for (i = 0; i < 240; i++) {
            if (i < 29)
                ok &= (apmask[i] == 1 &&
                    llr[i] == (float)fst4ap_mcq[i]);
            else
                ok &= (apmask[i] == 0 && llr[i] == 0.0f);
        }
        check("mcq", ok);
        make_calls("KA1ABC", "WB9XYZ", my12, hi12);
        wsjtx_fst4ap_encode(jc, my12, hi12, apbits);
        for (v = 0; v < 3; v++) {
            const int *want;
            char tag[96];

            if (tails[v] == 4)
                want = fst4ap_mrrr;
            else if (tails[v] == 5)
                want = fst4ap_m73;
            else
                want = fst4ap_mrr73;
            for (i = 0; i < 240; i++) {
                llr[i] = 0.0f;
                apmask[i] = 0;
            }
            rc = wsjtx_fst4ap_apply(apbits, tails[v], 1.0f,
                llr, apmask);
            ok = (rc == 1);
            for (i = 0; i < 240; i++) {
                if (i < 58)
                    ok &= (apmask[i] == 1 &&
                        llr[i] == (float)apbits[i]);
                else if (i < 77)
                    ok &= (apmask[i] == 1 &&
                        llr[i] == (float)want[i - 58]);
                else
                    ok &= (apmask[i] == 0 &&
                        llr[i] == 0.0f);
            }
            snprintf(tag, sizeof(tag), "tail %d", tails[v]);
            check(tag, ok);
        }
        make_calls("", "", my12, hi12);
        wsjtx_fst4ap_encode(jc, my12, hi12, apbits);
        for (i = 0; i < 240; i++) {
            llr[i] = 3.0f;
            apmask[i] = 1;
        }
        check("apply skip",
            wsjtx_fst4ap_apply(apbits, 2, 5.5f, llr,
                apmask) == 0 &&
            wsjtx_fst4ap_apply(apbits, 3, 5.5f, llr,
                apmask) == 0 &&
            wsjtx_fst4ap_apply(apbits, -1, 5.5f, llr,
                apmask) == 0 &&
            wsjtx_fst4ap_apply(apbits, 7, 5.5f, llr,
                apmask) == 0);
        ok = 1;
        for (i = 0; i < 240; i++)
            ok &= (apmask[i] == 1 && llr[i] == 3.0f);
        check("apply skip untouched", ok);
        check("apply clear",
            wsjtx_fst4ap_apply(apbits, 0, 5.5f, llr,
                apmask) == 1);
        ok = 1;
        for (i = 0; i < 240; i++)
            ok &= (apmask[i] == 0 && llr[i] == 3.0f);
        check("apply clear mask", ok);
    }
    for (v = 0; v < fst4apdirect_nvec; v++) {
        const fst4apdirect_vec_t *w = &fst4apdirect_vec[v];
        float llr[240];
        char c77[77];
        char msg[37];
        char my12[12], hi12[12];
        char tag[96];
        int apbits[77];
        int m101[101];
        int cw[240];
        int8_t apmask[240];
        int i3 = -1, n3 = -1, iwspr = 0;
        int codeword[240];
        int8_t msgbits[101];
        int tones[160];
        int ntype, nhard = -1;
        float dmin = 0.0f;
        float best = 0.0f;
        int i, ok, rc;

        wsjtx_jt77code_pack77(jc, w->msg0, &i3, &n3, c77);
        wsjtx_fst4code_encode(fc, c77, i3, n3, tones,
            codeword, msgbits, &iwspr);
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
        for (i = 0; i < 240; i++) {
            float a = (llr[i] >= 0.0f) ? llr[i] : -llr[i];

            if (a > best)
                best = a;
        }
        make_calls(w->mycall, w->hiscall, my12, hi12);
        wsjtx_fst4ap_encode(jc, my12, hi12, apbits);
        for (i = 0; i < 240; i++)
            apmask[i] = 0;
        rc = wsjtx_fst4ap_apply(apbits, w->iaptype,
            best * 1.1f, llr, apmask);
        snprintf(tag, sizeof(tag), "direct guard %s",
            w->tag);
        check(tag, (rc == 0) == (w->askip != 0));
        if (w->askip)
            continue;
        memset(msg, ' ', sizeof(msg));
        ntype = wsjtx_fst4decode_decode(dd, llr, w->keff,
            w->maxosd, w->norder, apmask, m101, cw,
            &nhard, &dmin);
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
        ok &= (ntype == w->ntype);
        ok &= (nhard == w->nhard && dmin == w->dmin &&
            memcmp(msg, w->msg, 37) == 0);
        for (i = 0; i < 240; i++)
            ok &= (cw[i] == w->cw[i]);
        snprintf(tag, sizeof(tag), "direct %s", w->tag);
        check(tag, ok);
    }
    for (v = 0; v < fst4apchain_nvec; v++) {
        const fst4apchain_vec_t *w = &fst4apchain_vec[v];
        const fst4sync_vec_t *sv;
        wsjtx_complex_f *c2;
        int16_t *iwave;
        float bitmetrics[4 * 320];
        float s4[160 * 4];
        float llrs[4 * 240];
        float llr[240];
        char my12[12], hi12[12];
        char tag[96];
        int tonestd[160];
        int tonecq[160];
        int apbits[77];
        int8_t apmask[240];
        int n, nss, nfft2, is0, iend, ioffset;
        int nsync_qual = -1, badsync = -1;
        float fc_sync;
        float best = 0.0f;
        float apmag;
        int isbest, i, p;

        {
            char c77[77];
            int8_t msgbits[101];
            int codeword[240];
            int iwspr = 0;
            int i3 = -1, n3 = -1;

            wsjtx_jt77code_pack77(jc, "KA1ABC WB9XYZ EN34",
                &i3, &n3, c77);
            wsjtx_fst4code_encode(fc, c77, i3, n3, tonestd,
                codeword, msgbits, &iwspr);
            i3 = -1;
            n3 = -1;
            wsjtx_jt77code_pack77(jc, "CQ WB9XYZ EN34", &i3,
                &n3, c77);
            wsjtx_fst4code_encode(fc, c77, i3, n3, tonecq,
                codeword, msgbits, &iwspr);
        }
        sv = sync_vec(w->name);
        if (sv == NULL ||
            w->icand < 1 || w->icand > sv->ncand) {
            snprintf(tag, sizeof(tag), "syncvec %s",
                w->name);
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
        if (w->icand == 1)
            wsjtx_synth_fst4(tonestd, 15, 1500.0f, 5.0f,
                0.0f, 11, iwave);
        else
            wsjtx_synth_fst4mix(tonestd, 15, 1500.0f, 5.0f,
                tonecq, 1570.0f, 0.0f, 15, iwave);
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
            snprintf(tag, sizeof(tag), "malloc2 %s",
                w->name);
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
            snprintf(tag, sizeof(tag), "framing %s",
                w->name);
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
        for (i = 0; i < 240; i++) {
            float a = llrs[3 * 240 + i];

            if (a < 0.0f)
                a = -a;
            if (a > best)
                best = a;
        }
        apmag = best * 1.1f;
        make_calls(w->mycall, w->hiscall, my12, hi12);
        wsjtx_fst4ap_encode(jc, my12, hi12, apbits);
        snprintf(tag, sizeof(tag), "npass %s", w->name);
        check(tag,
            wsjtx_fst4ap_npasses(w->nqso) == w->npass);
        for (p = 0; p < w->npass; p++) {
            const fst4aptry_t *t = &w->tries[p];
            char c77[77];
            char msg[37];
            int m101[101];
            int cw[240];
            int nhard = -1;
            float dmin = 0.0f;
            int ntype, iap, ok, rc;

            iap = wsjtx_fst4ap_iaptype(w->nqso, p + 1,
                w->lapcqonly);
            snprintf(tag, sizeof(tag), "sched %s/%d",
                w->name, p + 1);
            check(tag,
                iap == t->iaptype && p + 1 == t->ipass);
            for (i = 0; i < 240; i++) {
                llr[i] = llrs[3 * 240 + i];
                apmask[i] = 0;
            }
            rc = wsjtx_fst4ap_apply(apbits, iap, apmag,
                llr, apmask);
            snprintf(tag, sizeof(tag), "guard %s/%d",
                w->name, p + 1);
            check(tag, (rc == 0) == (t->askip != 0));
            if (t->askip)
                continue;
            memset(msg, ' ', sizeof(msg));
            ntype = wsjtx_fst4decode_decode(dd, llr, 91, 2,
                3, apmask, m101, cw, &nhard, &dmin);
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
            ok &= (ntype == t->ntype && nhard == t->nhard &&
                memcmp(msg, t->msg, 37) == 0);
            if (t->ntype == 1)
                ok &= (dmin == 0.0f);
            else
                ok &= closetol(dmin, t->dmin, 1e-2f,
                    1e-4f);
            snprintf(tag, sizeof(tag), "chain %s/%d",
                w->name, p + 1);
            check(tag, ok);
        }
    }
    printf("worst abs %.3g rel %.3g\n", worst_abs, worst_rel);
    wsjtx_jt77code_free(jc);
    wsjtx_fst4code_free(fc);
    wsjtx_fst4sync_free(fs);
    wsjtx_fst4demod_free(fd);
    wsjtx_fst4decode_free(dd);
    if (fails == 0)
        printf("fst4ap: all ok\n");
    return fails != 0;
}
