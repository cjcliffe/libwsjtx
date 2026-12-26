/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/fst4code.h>
#include <wsjtx/fst4slot.h>
#include <wsjtx/jt77code.h>
#include "synth.h"
#include "fst4wslot_vectors.inc"

#define TOL_XDT_ABS 1e-6f
#define TOL_FSIG_ABS 1e-3f
#define TOL_FSIG_REL 1e-6f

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

typedef struct {
    int nutc, nsnr;
    float sync, xdt, fsig, qual, fmid, w50;
    char msg[38];
    int nap, ntrperiod;
} got_row_t;

typedef struct {
    got_row_t rows[4];
    int nrow;
    wsjtx_fst4slot_rep_t reps[8];
    int nrep;
} capture_t;

static void row_cb(void *ctx, int nutc, float sync, int nsnr,
    float xdt, float freq, const char msg[38], int nap,
    float qual, int ntrperiod, float fmid, float w50)
{
    capture_t *c = (capture_t *)ctx;

    if (c->nrow < 4) {
        got_row_t *r = &c->rows[c->nrow];

        r->nutc = nutc;
        r->sync = sync;
        r->nsnr = nsnr;
        r->xdt = xdt;
        r->fsig = freq;
        memcpy(r->msg, msg, 38);
        r->nap = nap;
        r->qual = qual;
        r->ntrperiod = ntrperiod;
        r->fmid = fmid;
        r->w50 = w50;
        c->nrow++;
    }
}

static void rep_cb(void *ctx,
    const wsjtx_fst4slot_rep_t *rep)
{
    capture_t *c = (capture_t *)ctx;

    if (c->nrep < 8)
        c->reps[c->nrep++] = *rep;
}

static int make_tones(wsjtx_jt77code_t *jc,
    wsjtx_fst4code_t *fc, const char *msg, int hints,
    int tones[160])
{
    char c77[77];
    int8_t msgbits[101];
    int codeword[240];
    int iwspr = 0;
    int i3 = -1, n3 = -1;

    if (hints) {
        i3 = 0;
        n3 = 6;
    }
    wsjtx_jt77code_pack77(jc, msg, &i3, &n3, c77);
    wsjtx_fst4code_encode(fc, c77, i3, n3, tones, codeword,
        msgbits, &iwspr);
    return iwspr == 1;
}

static int make_bits(wsjtx_fst4code_t *fc, const char *bits,
    int tones[160])
{
    int8_t m[74];
    int32_t ncrc;
    int i;

    if (strlen(bits) != 50)
        return 0;
    for (i = 0; i < 50; i++) {
        if (bits[i] != '0' && bits[i] != '1')
            return 0;
        m[i] = (int8_t)(bits[i] - '0');
    }
    for (i = 50; i < 74; i++)
        m[i] = 0;
    ncrc = wsjtx_fst4code_crc24(m, 74);
    for (i = 0; i < 24; i++)
        m[50 + i] = (int8_t)((ncrc >> (23 - i)) & 1);
    wsjtx_fst4code_tones(fc, m, 1, tones);
    return 1;
}

static int render(wsjtx_jt77code_t *jc, wsjtx_fst4code_t *fc,
    const fst4wslot_vec_t *w, int16_t *pcm)
{
    if (w->kind == 1) {
        int t1[160], t2[160];
        int ok;

        ok = make_tones(jc, fc, w->msg1, 0, t1);
        ok &= make_tones(jc, fc, w->msg2, 0, t2);
        wsjtx_synth_fst4mix(t1, w->ntrperiod, w->f1,
            w->snr1, t2, w->f2, w->snr2,
            (uint32_t)w->seed, pcm);
        return ok;
    } else {
        int tones[160];
        int ok;

        if (w->kind == 4)
            ok = make_bits(fc, w->msg1, tones);
        else
            ok = make_tones(jc, fc, w->msg1,
                w->kind == 3, tones);
        wsjtx_synth_fst4(tones, w->ntrperiod, w->f1,
            w->snr1, 0.0f, (uint32_t)w->seed, pcm);
        return ok;
    }
}

static int run_case(wsjtx_jt77code_t *jc, wsjtx_fst4code_t *fc,
    const fst4wslot_vec_t *w, capture_t *cap,
    wsjtx_fst4slot_t **keep)
{
    wsjtx_fst4slot_t *slot = wsjtx_fst4slot_alloc();
    wsjtx_fst4slot_opts_t opts;
    int16_t *pcm;
    int nmax, rc;

    if (slot == NULL)
        return -1;
    nmax = wsjtx_fst4slot_nmax(w->ntrperiod);
    if (nmax < 0) {
        wsjtx_fst4slot_free(slot);
        return -1;
    }
    pcm = (int16_t *)malloc((size_t)nmax * sizeof(*pcm));
    if (pcm == NULL) {
        wsjtx_fst4slot_free(slot);
        return -1;
    }
    if (!render(jc, fc, w, pcm)) {
        free(pcm);
        wsjtx_fst4slot_free(slot);
        return -1;
    }
    memset(&opts, 0, sizeof(opts));
    opts.nutc = w->nutc;
    opts.nqso = w->nqso;
    opts.nfa = w->nfa;
    opts.nfb = w->nfb;
    opts.nfqso = w->nfqso;
    opts.ndepth = w->ndepth;
    opts.ntrperiod = w->ntrperiod;
    opts.nexp = w->nexp;
    opts.ntol = w->ntol;
    opts.lapcqonly = w->lapcqonly;
    opts.emedelay = 0.0f;
    opts.mycall = w->mycall;
    opts.hiscall = w->hiscall;
    opts.iwspr = 1;
    opts.lprinthash22 = w->lhash;
    opts.seen = w->nseen > 0 ? w->seen : NULL;
    opts.nseen = w->nseen;
    cap->nrow = 0;
    cap->nrep = 0;
    rc = wsjtx_fst4slot_decode(slot, pcm, &opts, row_cb,
        rep_cb, cap);
    free(pcm);
    if (keep != NULL)
        *keep = slot;
    else
        wsjtx_fst4slot_free(slot);
    return rc;
}

int main(void)
{
    wsjtx_jt77code_t *jc = wsjtx_jt77code_alloc();
    wsjtx_fst4code_t *fc = wsjtx_fst4code_alloc();
    int v;

    check("alloc", jc != NULL && fc != NULL);
    if (jc == NULL || fc == NULL) {
        wsjtx_jt77code_free(jc);
        wsjtx_fst4code_free(fc);
        return 1;
    }
    {
        wsjtx_fst4slot_t *slot = wsjtx_fst4slot_alloc();
        wsjtx_fst4slot_opts_t opts;
        static const char *one[] = { "K1JT EN50" };
        static const char *nul[] = { NULL };
        int16_t pcm0[16] = { 0 };
        int rc;

        memset(&opts, 0, sizeof(opts));
        opts.ndepth = 2;
        opts.ntrperiod = 120;
        opts.nfqso = 1500;
        opts.ntol = 10;
        opts.iwspr = 1;
        rc = (slot == NULL);
        check("wcall null",
            wsjtx_fst4slot_nwcalls(NULL) < 0 &&
            wsjtx_fst4slot_wcall(NULL, 0) == NULL);
        if (slot != NULL) {
            check("wcall empty",
                wsjtx_fst4slot_nwcalls(slot) == 0 &&
                wsjtx_fst4slot_wcall(slot, 0) == NULL &&
                wsjtx_fst4slot_wcall(slot, -1) == NULL);
            opts.iwspr = 2;
            rc |= (wsjtx_fst4slot_decode(slot, pcm0, &opts,
                row_cb, rep_cb, NULL) == 0);
            opts.iwspr = 1;
            opts.nseen = 1;
            opts.seen = NULL;
            rc |= (wsjtx_fst4slot_decode(slot, pcm0, &opts,
                row_cb, rep_cb, NULL) == 0);
            opts.seen = nul;
            rc |= (wsjtx_fst4slot_decode(slot, pcm0, &opts,
                row_cb, rep_cb, NULL) == 0);
            opts.nseen = -1;
            opts.seen = one;
            rc |= (wsjtx_fst4slot_decode(slot, pcm0, &opts,
                row_cb, rep_cb, NULL) == 0);
            opts.nseen = 0;
            opts.seen = NULL;
            wsjtx_fst4slot_free(slot);
        }
        check("bad w options", rc == 0);
    }
    for (v = 0; v < fst4wslot_nvec; v++) {
        const fst4wslot_vec_t *w = &fst4wslot_vec[v];
        wsjtx_fst4slot_t *slot = NULL;
        capture_t cap;
        char tag[96];
        int i, ok;

        memset(&cap, 0, sizeof(cap));
        if (run_case(jc, fc, w, &cap, &slot) != 0) {
            snprintf(tag, sizeof(tag), "run %s", w->tag);
            check(tag, 0);
            continue;
        }
        snprintf(tag, sizeof(tag), "nrow %s", w->tag);
        check(tag, cap.nrow == w->nrow);
        snprintf(tag, sizeof(tag), "nrep %s", w->tag);
        check(tag, cap.nrep == w->nrep);
        for (i = 0; i < cap.nrow && i < w->nrow; i++) {
            const fst4wslot_row_t *t = &w->rows[i];
            const got_row_t *g = &cap.rows[i];

            ok = (g->nutc == t->nutc &&
                g->nsnr == t->nsnr &&
                memcmp(g->msg, t->msg, 37) == 0 &&
                g->msg[37] == '\0' && g->nap == t->nap &&
                g->qual == 0.0f && g->ntrperiod ==
                w->ntrperiod && g->fmid == -999.0f &&
                g->w50 == 0.0f && g->sync > 1.0f);
            ok &= closetol(g->xdt, t->xdt, TOL_XDT_ABS,
                TOL_XDT_ABS);
            ok &= closetol(g->fsig, t->fsig, TOL_FSIG_ABS,
                TOL_FSIG_REL);
            snprintf(tag, sizeof(tag), "row %s/%d", w->tag,
                i);
            check(tag, ok);
        }
        for (i = 0; i < cap.nrep && i < w->nrep; i++) {
            const fst4wslot_rep_t *t = &w->reps[i];
            const wsjtx_fst4slot_rep_t *g = &cap.reps[i];

            snprintf(tag, sizeof(tag), "rep %s/%d", w->tag,
                i);
            check(tag,
                g->inb == t->inb && g->icand == t->icand &&
                g->ijitter == t->ijitter &&
                g->itry == t->itry &&
                g->iaptype == t->iaptype &&
                g->ntype == t->ntype && g->nhard == t->nhard &&
                memcmp(g->msg, t->msg, 37) == 0 &&
                g->msg[37] == '\0');
        }
        snprintf(tag, sizeof(tag), "nlearn %s", w->tag);
        ok = (wsjtx_fst4slot_nwcalls(slot) == w->nlearn);
        check(tag, ok);
        if (ok) {
            for (i = 0; i < w->nlearn; i++) {
                const char *got =
                    wsjtx_fst4slot_wcall(slot, i);

                ok &= (got != NULL &&
                    strcmp(got, w->learned[i]) == 0);
            }
            ok &= (wsjtx_fst4slot_wcall(slot,
                w->nlearn) == NULL);
            snprintf(tag, sizeof(tag), "learn %s", w->tag);
            check(tag, ok);
        }
        wsjtx_fst4slot_free(slot);
    }
    printf("worst abs %.3g rel %.3g\n", worst_abs, worst_rel);
    wsjtx_jt77code_free(jc);
    wsjtx_fst4code_free(fc);
    if (fails == 0)
        printf("fst4wslot: all ok\n");
    return fails != 0;
}
