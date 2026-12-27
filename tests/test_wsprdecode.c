/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/wsprcode.h>
#include <wsjtx/wsprdecode.h>
#include <wsjtx/wsprdemod.h>
#include <wsjtx/wsprsync.h>
#include "synth.h"
#include "wsprdecode_vectors.inc"
#include "wsprdecode_osd_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

static const char *msgs[4] = {
    "K1ABC FN42 33",
    "W9XYZ EN50 30",
    "PJ4/K1ABC 37",
    "<PJ4/K1ABC> FK52UD 37"
};

typedef struct {
    const char *tag;
    int kind;
    float f0, snr, xdt, drift;
    float f1, snr1, f2, snr2;
    unsigned seed;
    int msgidx;
    const char *seedcall;
} fix_t;

static const fix_t fixes[8] = {
    { "strong", 0, 1540.0f, -5.0f, 0.0f, 0.0f,
      0, 0, 0, 0, 11u, 0, NULL },
    { "weak", 0, 1560.0f, -28.0f, 1.0f, 0.0f,
      0, 0, 0, 0, 12u, 0, NULL },
    { "drift", 0, 1440.0f, -10.0f, 0.0f, 1.0f,
      0, 0, 0, 0, 13u, 0, NULL },
    { "dual", 1, 0, 0, 0, 0, 1440.0f, -15.0f, 1560.0f,
      -20.0f, 14u, 0, NULL },
    { "noise", 2, 0, 0, 0, 0, 0, 0, 0, 0, 15u, 0, NULL },
    { "type2", 0, 1540.0f, -10.0f, 0.0f, 0.0f,
      0, 0, 0, 0, 16u, 2, NULL },
    { "type3", 0, 1440.0f, -10.0f, 0.0f, 0.0f,
      0, 0, 0, 0, 17u, 3, NULL },
    { "type3seed", 0, 1440.0f, -10.0f, 0.0f, 0.0f,
      0, 0, 0, 0, 17u, 3, "PJ4/K1ABC" }
};

static int16_t pcm[WSJTX_SYNTH_WSPRN];
static float idat[WSJTX_WSPR_NFFT2];
static float qdat[WSJTX_WSPR_NFFT2];
static char hashtab[32768 * 13];
static char loctab[32768 * 5];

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

static int mettab[2][256];
static wsjtx_wsprdecode_snode_t *stackbuf;

static void check_direct(const wsprdecdir_vec_t *w)
{
    unsigned char sym[162];
    unsigned char decdata[11];
    unsigned int metric, cycles, maxnp;
    char msg[23], call[13];
    char tag[64];
    int ret, ok;

    memcpy(sym, w->sym, sizeof(sym));
    wsjtx_wsprcode_deinterleave(sym);
    memset(hashtab, 0, sizeof(hashtab));
    memset(loctab, 0, sizeof(loctab));
    memset(decdata, 0, sizeof(decdata));
    ret = wsjtx_wsprdecode_fano(&metric, &cycles, &maxnp,
        decdata, sym, 81, mettab, 60, 10000);
    ok = (ret == w->fano.ret && metric == w->fano.metric &&
        cycles == w->fano.cycles && maxnp == w->fano.maxnp &&
        memcmp(decdata, w->fano.data, 11) == 0);
    if (ret == 0) {
        int good = wsjtx_wsprdecode_message(decdata,
            hashtab, loctab, msg, call);

        ok &= ((good != 0) == (w->fano.noprint == 0));
        if (good != 0)
            ok &= (strcmp(msg, w->fano.msg) == 0 &&
                strcmp(call, w->fano.call) == 0);
    }
    snprintf(tag, sizeof(tag), "dir %s fano", w->tag);
    check(tag, ok);
    memset(decdata, 0, sizeof(decdata));
    ret = wsjtx_wsprdecode_stack(&metric, &cycles, decdata,
        sym, 81, 200000, stackbuf, mettab, 10000);
    ok = (ret == w->stack.ret &&
        metric == w->stack.metric &&
        cycles == w->stack.cycles &&
        memcmp(decdata, w->stack.data, 11) == 0);
    if (ret == 0) {
        int good = wsjtx_wsprdecode_message(decdata,
            hashtab, loctab, msg, call);

        ok &= ((good != 0) == (w->stack.noprint == 0));
        if (good != 0)
            ok &= (strcmp(msg, w->stack.msg) == 0 &&
                strcmp(call, w->stack.call) == 0);
    }
    snprintf(tag, sizeof(tag), "dir %s stack", w->tag);
    check(tag, ok);
}

static void check_osd(const wsprosdrun_vec_t *w)
{
    unsigned char sym[162];
    unsigned char decdata[11];
    unsigned int metric, cycles, maxnp;
    int8_t cw[162];
    char msg[23], call[13];
    char tag[96];
    int nhardmin, ret, ok, i, good;
    float dmin;

    memset(hashtab, 0, sizeof(hashtab));
    memset(loctab, 0, sizeof(loctab));
    if (w->seedcall[0] != 0) {
        uint32_t h = wsjtx_wsprcode_nhash(w->seedcall);

        snprintf(hashtab + h * 13, 13, "%s", w->seedcall);
        snprintf(loctab + h * 5, 5, "%s", w->seedgrid);
    }
    memcpy(sym, w->sym, sizeof(sym));
    wsjtx_wsprcode_deinterleave(sym);
    ok = (wsjtx_wsprdecode_osd(sym, w->mask, w->ndepth,
        cw, &nhardmin, &dmin) == 0);
    ok &= (nhardmin == w->nhardmin);
    ok &= (dmin == w->dmin);
    good = 1;
    for (i = 0; i < 162; i++)
        good &= (cw[i] == w->cw[i]);
    ok &= good;
    snprintf(tag, sizeof(tag), "osd %s", w->tag);
    check(tag, ok);
    for (i = 0; i < 162; i++)
        sym[i] = (unsigned char)(255 * cw[i]);
    memset(decdata, 0, sizeof(decdata));
    ret = wsjtx_wsprdecode_fano(&metric, &cycles, &maxnp,
        decdata, sym, 81, mettab, 60, 10000);
    ok = (ret == w->rret && metric == w->rmetric &&
        cycles == w->rcycles && maxnp == w->rmaxnp &&
        memcmp(decdata, w->rdata, 11) == 0);
    ok &= (wsjtx_wsprdecode_osd_accept(decdata, hashtab,
        loctab) == w->accept);
    good = wsjtx_wsprdecode_message(decdata, hashtab,
        loctab, msg, call);
    ok &= ((good != 0) == (w->rnoprint == 0));
    if (good != 0)
        ok &= (strcmp(msg, w->rmsg) == 0 &&
            strcmp(call, w->rcall) == 0);
    snprintf(tag, sizeof(tag), "osdretry %s", w->tag);
    check(tag, ok);
}

static void check_acc(const wspraccrun_vec_t *w)
{
    char tag[96];
    int ok;

    memset(hashtab, 0, sizeof(hashtab));
    memset(loctab, 0, sizeof(loctab));
    if (w->seedcall[0] != 0) {
        uint32_t h = wsjtx_wsprcode_nhash(w->seedcall);

        snprintf(hashtab + h * 13, 13, "%s", w->seedcall);
        snprintf(loctab + h * 5, 5, "%s", w->seedgrid);
    }
    ok = (wsjtx_wsprdecode_osd_accept(w->data, hashtab,
        loctab) == w->accept);
    snprintf(tag, sizeof(tag), "acc %s", w->tag);
    check(tag, ok);
}

int main(void)
{
    wsjtx_wsprsync_t *s = wsjtx_wsprsync_alloc();
    wsjtx_wsprsync_cand_t coarse[WSJTX_WSPR_NCAND];
    wsjtx_wsprsync_opts_t opts;
    int v, i;

    if (s == NULL) {
        printf("FAIL alloc\n");
        return 1;
    }
    stackbuf = (wsjtx_wsprdecode_snode_t *)calloc(200000,
        sizeof(*stackbuf));
    if (stackbuf == NULL) {
        printf("FAIL stackalloc\n");
        return 1;
    }
    wsjtx_wsprdecode_metrics(mettab, 0.45f);
    check("met45", memcmp(mettab, wsprmet45,
        sizeof(mettab)) == 0);
    wsjtx_wsprdecode_metrics(mettab, 0.30f);
    check("met30", memcmp(mettab, wsprmet30,
        sizeof(mettab)) == 0);
    wsjtx_wsprdecode_metrics(mettab, 0.45f);
    {
        unsigned char dd[11];
        unsigned char sy[162];
        unsigned int m, c;

        memset(sy, 128, sizeof(sy));
        check("stackguard",
            wsjtx_wsprdecode_stack(&m, &c, dd, sy, 0,
            200000, stackbuf, mettab, 10000) == -1 &&
            wsjtx_wsprdecode_stack(&m, &c, dd, sy, 82,
            200000, stackbuf, mettab, 10000) == -1);
    }
    for (v = 0; v < wsprdecdir_nvec; v++)
        check_direct(&wsprdecdir_vec[v]);
    opts.fmin = -110.0f;
    opts.fmax = 110.0f;
    opts.maxdrift = 4;
    opts.more = 0;
    opts.wspr15 = 0;
    for (v = 0; v < wsprdecpipe_nvec; v++) {
        const wsprdecpipe_vec_t *w = &wsprdecpipe_vec[v];
        const fix_t *fx = &fixes[v];
        unsigned char sym[162];
        unsigned char decdata[11];
        unsigned int metric, cycles, maxnp;
        char msg[23], call[13];
        char tag[64];
        int tones[162];
        int npk, ret, ok;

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
        memset(hashtab, 0, sizeof(hashtab));
        memset(loctab, 0, sizeof(loctab));
        if (fx->seedcall != NULL) {
            uint32_t h = wsjtx_wsprcode_nhash(fx->seedcall);

            snprintf(hashtab + h * 13, 13, "%s",
                fx->seedcall);
            snprintf(loctab + h * 5, 5, "%s", "xxxx");
        }
        for (i = 0; i < npk; i++) {
            float f = coarse[i].freq;
            int shift = coarse[i].shift;
            float drift = coarse[i].drift;
            float sync = coarse[i].sync;

            wsjtx_wsprdemod_refine(idat, qdat,
                WSJTX_WSPR_NFFT2, &f, &shift, &drift,
                &sync, 0);
            wsjtx_wsprdemod_detect(idat, qdat,
                WSJTX_WSPR_NFFT2, sym, f, shift, drift,
                50, 1, 0);
            wsjtx_wsprcode_deinterleave(sym);
            memset(decdata, 0, sizeof(decdata));
            ret = wsjtx_wsprdecode_fano(&metric, &cycles,
                &maxnp, decdata, sym, 81, mettab, 60,
                10000);
            ok = (ret == w->fano[i].ret);
            if (ret == 0) {
                int good;

                ok &= (memcmp(decdata, w->fano[i].data,
                    11) == 0);
                good = wsjtx_wsprdecode_message(decdata,
                    hashtab, loctab, msg, call);
                ok &= ((good != 0) ==
                    (w->fano[i].noprint == 0));
                if (good != 0)
                    ok &= (strcmp(msg, w->fano[i].msg) ==
                        0 &&
                        strcmp(call, w->fano[i].call) ==
                        0);
                if (w->fano[i].hardok != -1 &&
                    good != 0) {
                    wsjtx_wsprcode_channel_symbols(msg,
                        tones);
                    ok &= (wsjtx_wsprdecode_hard_errors(
                        sym, tones) == w->fano[i].hardn);
                }
            }
            snprintf(tag, sizeof(tag), "pipe %s fano %d",
                w->tag, i);
            check(tag, ok);
            memset(decdata, 0, sizeof(decdata));
            ret = wsjtx_wsprdecode_stack(&metric, &cycles,
                decdata, sym, 81, 200000, stackbuf,
                mettab, 10000);
            ok = (ret == w->stack[i].ret);
            if (ret == 0) {
                int good;

                ok &= (memcmp(decdata, w->stack[i].data,
                    11) == 0);
                good = wsjtx_wsprdecode_message(decdata,
                    hashtab, loctab, msg, call);
                ok &= ((good != 0) ==
                    (w->stack[i].noprint == 0));
                if (good != 0)
                    ok &= (strcmp(msg, w->stack[i].msg) ==
                        0 &&
                        strcmp(call, w->stack[i].call) ==
                        0);
                if (w->stack[i].hardok != -1 &&
                    good != 0) {
                    wsjtx_wsprcode_channel_symbols(msg,
                        tones);
                    ok &= (wsjtx_wsprdecode_hard_errors(
                        sym, tones) == w->stack[i].hardn);
                }
            }
            snprintf(tag, sizeof(tag), "pipe %s stack %d",
                w->tag, i);
            check(tag, ok);
        }
    }
    for (v = 0; v < wsprosdrun_nvec; v++)
        check_osd(&wsprosdrun_vec[v]);
    for (v = 0; v < wspraccrun_nvec; v++)
        check_acc(&wspraccrun_vec[v]);
    free(stackbuf);
    wsjtx_wsprsync_free(s);
    if (fails == 0)
        printf("wsprdecode: all ok\n");
    return fails != 0;
}
