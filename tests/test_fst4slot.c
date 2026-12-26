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
#include "fst4slot_vectors.inc"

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
    got_row_t rows[8];
    int nrow;
    wsjtx_fst4slot_rep_t reps[16];
    int nrep;
} capture_t;

static void row_cb(void *ctx, int nutc, float sync, int nsnr,
    float xdt, float freq, const char msg[38], int nap,
    float qual, int ntrperiod, float fmid, float w50)
{
    capture_t *c = (capture_t *)ctx;

    if (c->nrow < 8) {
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

    if (c->nrep < 16)
        c->reps[c->nrep++] = *rep;
}

static void make_tones(wsjtx_jt77code_t *jc,
    wsjtx_fst4code_t *fc, const char *msg, int tones[160])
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

static void render(wsjtx_jt77code_t *jc, wsjtx_fst4code_t *fc,
    const fst4slot_vec_t *w, int16_t *pcm)
{
    if (w->kind == 1) {
        int t1[160], t2[160];

        make_tones(jc, fc, w->msg1, t1);
        make_tones(jc, fc, w->msg2, t2);
        wsjtx_synth_fst4mix(t1, w->ntrperiod, w->f1,
            w->snr1, t2, w->f2, w->snr2,
            (uint32_t)w->seed, pcm);
    } else if (w->kind == 2) {
        wsjtx_synth_noisen((uint32_t)w->seed, pcm,
            w->ntrperiod * 12000);
    } else {
        int tones[160];

        make_tones(jc, fc, w->msg1, tones);
        wsjtx_synth_fst4(tones, w->ntrperiod, w->f1,
            w->snr1, w->xdt, (uint32_t)w->seed, pcm);
    }
}

static int run_case(wsjtx_jt77code_t *jc, wsjtx_fst4code_t *fc,
    const fst4slot_vec_t *w, int null_calls, int null_rep,
    capture_t *cap)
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
    render(jc, fc, w, pcm);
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
    opts.mycall = null_calls ? NULL : w->mycall;
    opts.hiscall = null_calls ? NULL : w->hiscall;
    cap->nrow = 0;
    cap->nrep = 0;
    rc = wsjtx_fst4slot_decode(slot, pcm, &opts, row_cb,
        null_rep ? NULL : rep_cb, cap);
    free(pcm);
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
    check("nmax",
        wsjtx_fst4slot_nmax(15) == 180000 &&
        wsjtx_fst4slot_nmax(30) == 360000 &&
        wsjtx_fst4slot_nmax(60) == 720000 &&
        wsjtx_fst4slot_nmax(120) == 1440000 &&
        wsjtx_fst4slot_nmax(300) == 3600000 &&
        wsjtx_fst4slot_nmax(900) == 10800000 &&
        wsjtx_fst4slot_nmax(1800) == 21600000 &&
        wsjtx_fst4slot_nmax(0) < 0 &&
        wsjtx_fst4slot_nmax(45) < 0);
    {
        wsjtx_fst4slot_t *slot = wsjtx_fst4slot_alloc();
        wsjtx_fst4slot_opts_t opts;
        int16_t one[1] = { 0 };
        int rc;

        memset(&opts, 0, sizeof(opts));
        opts.ndepth = 2;
        opts.ntrperiod = 15;
        rc = (slot == NULL);
        if (slot != NULL) {
            rc |= (wsjtx_fst4slot_decode(NULL, one, &opts,
                row_cb, NULL, NULL) == 0);
            rc |= (wsjtx_fst4slot_decode(slot, NULL, &opts,
                row_cb, NULL, NULL) == 0);
            rc |= (wsjtx_fst4slot_decode(slot, one, NULL,
                row_cb, NULL, NULL) == 0);
            rc |= (wsjtx_fst4slot_decode(slot, one, &opts,
                NULL, NULL, NULL) == 0);
            opts.ndepth = 0;
            rc |= (wsjtx_fst4slot_decode(slot, one, &opts,
                row_cb, NULL, NULL) == 0);
            opts.ndepth = 4;
            rc |= (wsjtx_fst4slot_decode(slot, one, &opts,
                row_cb, NULL, NULL) == 0);
            opts.ndepth = 2;
            opts.nqso = -1;
            rc |= (wsjtx_fst4slot_decode(slot, one, &opts,
                row_cb, NULL, NULL) == 0);
            opts.nqso = 6;
            rc |= (wsjtx_fst4slot_decode(slot, one, &opts,
                row_cb, NULL, NULL) == 0);
            opts.nqso = 0;
            opts.ntrperiod = 45;
            rc |= (wsjtx_fst4slot_decode(slot, one, &opts,
                row_cb, NULL, NULL) == 0);
            wsjtx_fst4slot_free(slot);
        }
        check("bad options", rc == 0);
        wsjtx_fst4slot_free(NULL);
    }
    for (v = 0; v < fst4slot_nvec; v++) {
        const fst4slot_vec_t *w = &fst4slot_vec[v];
        capture_t cap;
        char tag[96];
        int i, ok;

        if (run_case(jc, fc, w, 0, 0, &cap) != 0) {
            snprintf(tag, sizeof(tag), "run %s", w->tag);
            check(tag, 0);
            continue;
        }
        snprintf(tag, sizeof(tag), "nrow %s", w->tag);
        check(tag, cap.nrow == w->nrow);
        snprintf(tag, sizeof(tag), "nrep %s", w->tag);
        check(tag, cap.nrep == w->nrep);
        for (i = 0; i < cap.nrow && i < w->nrow; i++) {
            const fst4slot_row_t *t = &w->rows[i];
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
            const fst4slot_rep_t *t = &w->reps[i];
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
    }
    {
        const fst4slot_vec_t *w = &fst4slot_vec[0];
        capture_t cap, cap2;
        char tag[96];
        int i, ok;

        memset(&cap, 0, sizeof(cap));
        memset(&cap2, 0, sizeof(cap2));
        ok = (run_case(jc, fc, w, 1, 0, &cap) == 0 &&
            run_case(jc, fc, w, 0, 1, &cap2) == 0);
        snprintf(tag, sizeof(tag), "null variants %s",
            w->tag);
        check(tag, ok);
        if (ok) {
            ok = (cap.nrow == w->nrow &&
                cap2.nrow == w->nrow && cap2.nrep == 0);
            for (i = 0; i < cap.nrow && i < w->nrow; i++)
                ok &= (memcmp(cap.rows[i].msg,
                    w->rows[i].msg, 37) == 0);
            for (i = 0; i < cap2.nrow && i < w->nrow; i++)
                ok &= (memcmp(cap2.rows[i].msg,
                    w->rows[i].msg, 37) == 0);
            snprintf(tag, sizeof(tag), "null rows %s",
                w->tag);
            check(tag, ok);
        }
    }
    printf("worst abs %.3g rel %.3g\n", worst_abs, worst_rel);
    wsjtx_jt77code_free(jc);
    wsjtx_fst4code_free(fc);
    if (fails == 0)
        printf("fst4slot: all ok\n");
    return fails != 0;
}
