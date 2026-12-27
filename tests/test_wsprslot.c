/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/wsprcode.h>
#include <wsjtx/wsprslot.h>
#include <wsjtx/wsprsync.h>
#include "synth.h"
#include "wsprslot_vectors.inc"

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

static const char *msgs[4] = {
    "K1ABC FN42 33",
    "W9XYZ EN50 30",
    "PJ4/K1ABC 37",
    "<PJ4/K1ABC> FK52UD 37"
};

static int16_t pcm[WSJTX_SYNTH_WSPRN];
static int16_t pcm15[WSJTX_SYNTH_WSPR15N];
static float idat[WSJTX_WSPR_NFFT2];
static float qdat[WSJTX_WSPR_NFFT2];
static float idat2[WSJTX_WSPR_NFFT2];
static float qdat2[WSJTX_WSPR_NFFT2];
static float idat3[WSJTX_WSPR_NFFT2];
static float qdat3[WSJTX_WSPR_NFFT2];

static int render(const wsprslotrun_vec_t *w)
{
    int itone[WSJTX_SYNTH_WSPRNSYM];
    int itone2[WSJTX_SYNTH_WSPRNSYM];

    if (w->kind == 0) {
        if (!wsjtx_wsprcode_channel_symbols(msgs[w->msgidx],
            itone))
            return 0;
        wsjtx_synth_wspr(itone, w->f0, w->snr, w->xdt,
            w->drift, w->seed, pcm);
    } else if (w->kind == 1 || w->kind == 4) {
        if (!wsjtx_wsprcode_channel_symbols(
            msgs[w->msgidx], itone))
            return 0;
        if (!wsjtx_wsprcode_channel_symbols(
            msgs[w->msgidx2], itone2))
            return 0;
        wsjtx_synth_wsprmix(itone, w->f1, w->snr1, itone2,
            w->f2, w->snr2, w->seed, pcm);
    } else if (w->kind == 3) {
        if (!wsjtx_wsprcode_channel_symbols(msgs[w->msgidx],
            itone))
            return 0;
        wsjtx_synth_wspr15(itone, w->f0, w->snr, w->xdt,
            w->drift, w->seed, pcm15);
    } else {
        wsjtx_synth_noisen(w->seed, pcm, WSJTX_SYNTH_WSPRN);
    }
    return 1;
}

static wsprslotpass_vec_t gotpass[3];
static int ngotpass;

static void pass_cb(void *ctx, int ipass, int npk, int ncand,
    const wsjtx_wsprsync_cand_t *ca)
{
    int i;

    (void)ctx;
    if (ngotpass >= 3 || ncand > 8)
        return;
    gotpass[ngotpass].ipass = ipass;
    gotpass[ngotpass].npk = npk;
    gotpass[ngotpass].nwat = ncand;
    for (i = 0; i < ncand; i++) {
        gotpass[ngotpass].cand[i].freq = ca[i].freq;
        gotpass[ngotpass].cand[i].snr = ca[i].snr;
        gotpass[ngotpass].cand[i].shift = ca[i].shift;
        gotpass[ngotpass].cand[i].drift = ca[i].drift;
        gotpass[ngotpass].cand[i].sync = ca[i].sync;
    }
    ngotpass++;
}

static wsprslotrep_vec_t gotrep[WSJTX_WSPRSLOT_MAXDEC];
static int ngotrep;

static void rep_cb(void *ctx, float sync, float snr, float dt,
    double freq, const char *message, float drift,
    int ipass, int blocksize, int jitter, int decodetype,
    int nhardmin, unsigned int cycles, unsigned int metric)
{
    wsprslotrep_vec_t *r;

    (void)ctx;
    if (ngotrep >= WSJTX_WSPRSLOT_MAXDEC)
        return;
    r = &gotrep[ngotrep];
    r->sync = sync;
    r->snr = snr;
    r->dt = dt;
    r->freq = freq;
    snprintf(r->message, sizeof(r->message), "%s", message);
    r->drift = drift;
    r->ipass = ipass;
    r->blocksize = blocksize;
    r->jitter = jitter;
    r->decodetype = decodetype;
    r->nhardmin = nhardmin;
    r->cycles = cycles;
    r->metric = metric;
    ngotrep++;
}

static void check_try(const wsprslotrun_vec_t *w,
    wsjtx_wsprslot_t *s)
{
    const wsprslotpass_vec_t *p0 = NULL;
    char *hashtab, *loctab;
    char tag[64];
    int i, ok = 1;

    for (i = 0; i < w->npass; i++) {
        if (w->pass[i].ipass == 0)
            p0 = &w->pass[i];
    }
    if (p0 == NULL) {
        snprintf(tag, sizeof(tag), "trypass %s", w->tag);
        check(tag, w->ntry == 0);
        return;
    }
    wsjtx_wsprslot_clear_tables(s);
    if (w->seedcall[0] != 0)
        wsjtx_wsprslot_seed(s, w->seedcall, w->seedgrid);
    wsjtx_wsprslot_tables(s, &hashtab, &loctab);
    memcpy(idat3, idat, sizeof(idat));
    memcpy(qdat3, qdat, sizeof(qdat));
    ok &= (w->ntry == p0->nwat);
    for (i = 0; i < w->ntry; i++) {
        const wsprslottry_vec_t *t = &w->trys[i];
        wsjtx_wsprsync_cand_t cand;
        wsjtx_wsprslot_one_t one;

        cand.freq = p0->cand[i].freq;
        cand.snr = p0->cand[i].snr;
        cand.shift = p0->cand[i].shift;
        cand.drift = p0->cand[i].drift;
        cand.sync = p0->cand[i].sync;
        wsjtx_wsprslot_oneshot(s, idat3, qdat3,
            WSJTX_WSPR_NFFT2, &cand, hashtab, loctab, 1,
            w->stack, w->ndepth, w->quick, w->maxcycles,
            w->bias, &one);
        ok &= (one.decoded == t->dec);
        ok &= (one.noprint == t->noprint);
        ok &= (one.osd == t->osd);
        ok &= (strcmp(one.message, t->msg) == 0);
        ok &= (strcmp(one.callsign, t->call) == 0);
        ok &= (one.metric == t->metric);
        ok &= (one.cycles == t->cycles);
        ok &= (one.nhardmin == t->nhardmin);
        ok &= (one.jitter == t->jitter);
        ok &= (one.blocksize == t->blocksize);
        ok &= (one.bitmetric == t->bitmetric);
        if (one.decoded && w->subtraction && !one.noprint) {
            int tones[162];

            if (wsjtx_wsprcode_channel_symbols(one.message,
                tones)) {
                unsigned char ch[162];
                int k;

                for (k = 0; k < 162; k++)
                    ch[k] = (unsigned char)tones[k];
                wsjtx_wsprslot_subtract(s, idat3, qdat3,
                    WSJTX_WSPR_NFFT2, cand.freq,
                    cand.shift, cand.drift, ch);
            } else {
                break;
            }
        }
    }
    snprintf(tag, sizeof(tag), "try %s", w->tag);
    check(tag, ok);
}

static void check_run(const wsprslotrun_vec_t *w,
    wsjtx_wsprslot_t *s)
{
    wsjtx_wsprslot_opts_t opts;
    const char *calls[1], *grids[1];
    char *hashtab, *loctab;
    char tag[64];
    int i, j, ok;

    opts.fmin = w->fmin;
    opts.fmax = w->fmax;
    opts.dialfreq = w->dialfreq;
    opts.dialerr = w->dialerr;
    opts.npasses = w->npasses;
    opts.subtraction = w->subtraction;
    opts.more = w->more;
    opts.stack = w->stack;
    opts.ndepth = w->ndepth;
    opts.quick = w->quick;
    opts.verbose = w->verbose;
    opts.wspr15 = w->wspr15;
    opts.maxcycles = w->maxcycles;
    opts.bias = w->bias;
    opts.pass_cb = pass_cb;
    if (w->seedcall[0] != 0) {
        calls[0] = w->seedcall;
        grids[0] = w->seedgrid;
        opts.hash_calls = calls;
        opts.hash_grids = grids;
        opts.hash_n = 1;
    } else {
        opts.hash_calls = NULL;
        opts.hash_grids = NULL;
        opts.hash_n = 0;
    }
    memcpy(idat2, idat, sizeof(idat));
    memcpy(qdat2, qdat, sizeof(qdat));
    ngotpass = 0;
    ngotrep = 0;
    wsjtx_wsprslot_decode(s, idat2, qdat2,
        WSJTX_WSPR_NFFT2, &opts, rep_cb, NULL);
    ok = (ngotpass == w->npass);
    for (i = 0; i < w->npass && i < ngotpass; i++) {
        ok &= (gotpass[i].ipass == w->pass[i].ipass);
        ok &= (gotpass[i].npk == w->pass[i].npk);
        ok &= (gotpass[i].nwat == w->pass[i].nwat);
        for (j = 0; j < w->pass[i].nwat; j++) {
            ok &= (gotpass[i].cand[j].freq ==
                w->pass[i].cand[j].freq);
            ok &= closef(gotpass[i].cand[j].snr,
                w->pass[i].cand[j].snr);
            ok &= (gotpass[i].cand[j].shift ==
                w->pass[i].cand[j].shift);
            ok &= (gotpass[i].cand[j].drift ==
                w->pass[i].cand[j].drift);
            ok &= closef(gotpass[i].cand[j].sync,
                w->pass[i].cand[j].sync);
        }
    }
    snprintf(tag, sizeof(tag), "pass %s", w->tag);
    check(tag, ok);
    ok = (ngotrep == w->nrep);
    for (i = 0; i < w->nrep && i < ngotrep; i++) {
        ok &= closef(gotrep[i].sync, w->reps[i].sync);
        ok &= closef(gotrep[i].snr, w->reps[i].snr);
        ok &= (gotrep[i].dt == w->reps[i].dt);
        ok &= (gotrep[i].freq == w->reps[i].freq);
        ok &= (strcmp(gotrep[i].message,
            w->reps[i].message) == 0);
        ok &= (gotrep[i].drift == w->reps[i].drift);
        ok &= (gotrep[i].ipass == w->reps[i].ipass);
        ok &= (gotrep[i].blocksize == w->reps[i].blocksize);
        ok &= (gotrep[i].jitter == w->reps[i].jitter);
        ok &= (gotrep[i].decodetype ==
            w->reps[i].decodetype);
        ok &= (gotrep[i].nhardmin == w->reps[i].nhardmin);
        ok &= (gotrep[i].cycles == w->reps[i].cycles);
        ok &= (gotrep[i].metric == w->reps[i].metric);
    }
    snprintf(tag, sizeof(tag), "rep %s", w->tag);
    check(tag, ok);
    wsjtx_wsprslot_tables(s, &hashtab, &loctab);
    ok = 1;
    j = 0;
    for (i = 0; i < 32768 && j < w->nhash; i++) {
        if (hashtab[i * 13] != 0) {
            ok &= (i == w->hashs[j].nh);
            ok &= (strcmp(hashtab + i * 13,
                w->hashs[j].call) == 0);
            ok &= (strcmp(loctab + i * 5,
                w->hashs[j].grid) == 0);
            j++;
        }
    }
    ok &= (j == w->nhash);
    for (; i < 32768; i++)
        ok &= (hashtab[i * 13] == 0);
    snprintf(tag, sizeof(tag), "hash %s", w->tag);
    check(tag, ok);
}

int main(void)
{
    wsjtx_wsprsync_t *sc = wsjtx_wsprsync_alloc();
    wsjtx_wsprsync_t *s15 = wsjtx_wsprsync_alloc15();
    int v;

    wsjtx_wsprslot_free(NULL);
    if (sc == NULL || s15 == NULL) {
        printf("FAIL alloc\n");
        return 1;
    }
    for (v = 0; v < wsprslotrun_nvec; v++) {
        const wsprslotrun_vec_t *w = &wsprslotrun_vec[v];
        wsjtx_wsprslot_t *s = w->kind == 3 ?
            wsjtx_wsprslot_alloc15() :
            wsjtx_wsprslot_alloc();
        char tag[64];
        int n;

        if (s == NULL) {
            printf("FAIL alloc\n");
            return 1;
        }
        snprintf(tag, sizeof(tag), "render %s", w->tag);
        check(tag, render(w));
        if (w->kind == 3)
            n = wsjtx_wsprsync_condition15(s15, pcm15,
                idat, qdat);
        else
            n = wsjtx_wsprsync_condition(sc, pcm, idat,
                qdat);
        snprintf(tag, sizeof(tag), "condn %s", w->tag);
        check(tag, n == WSJTX_WSPR_NFFT2);
        check_try(w, s);
        check_run(w, s);
        wsjtx_wsprslot_free(s);
    }
    wsjtx_wsprsync_free(sc);
    wsjtx_wsprsync_free(s15);
    if (fails == 0)
        printf("wsprslot: all ok\n");
    return fails != 0;
}
