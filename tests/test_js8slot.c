/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/js8slot.h>
#include "synth.h"
#include "js8slot_vectors.inc"

/* Float tolerances mirror the sync and demod tests:
 * sync ratios and snr metrics carry measured slop
 * while counts, flags, frequencies, and messages
 * stay exact. */
#define SYNC_ABS 2e-3f
#define SYNC_REL 2e-3f
#define DMIN_ABS 1e-2f
#define DMIN_REL 1e-3f
#define XSNR_ABS 5e-2f
#define XSNR_REL 1e-3f
#define QUAL_ABS 2e-4f
#define QUAL_REL 2e-5f

#define CAPDEC 128
#define CAPCAND 2048

typedef struct {
    int nsnr;
    float xdt, f1;
    char msg[38];
    int nap;
    float qual;
} capdec_t;

typedef struct {
    capdec_t dec[CAPDEC];
    int ndec;
    wsjtx_js8slot_cand_t cand[CAPCAND];
    int ncand;
} cap_t;

static int fails = 0;

static int closetol(float got, float want, float abstol,
    float reltol)
{
    float d = fabsf(got - want);

    return d <= abstol + reltol * fabsf(want);
}

static void dec_cb(void *ctx, int nsnr, float xdt, float f1,
    const char msg[38], int nap, float qual)
{
    cap_t *c = (cap_t *)ctx;

    if (c->ndec >= CAPDEC)
        return;
    c->dec[c->ndec].nsnr = nsnr;
    c->dec[c->ndec].xdt = xdt;
    c->dec[c->ndec].f1 = f1;
    memcpy(c->dec[c->ndec].msg, msg, 38);
    c->dec[c->ndec].nap = nap;
    c->dec[c->ndec].qual = qual;
    c->ndec++;
}

static void cand_cb(void *ctx,
    const wsjtx_js8slot_cand_t *rep)
{
    cap_t *c = (cap_t *)ctx;

    if (c->ncand >= CAPCAND)
        return;
    c->cand[c->ncand] = *rep;
    c->ncand++;
}

int main(void)
{
    wsjtx_js8slot_t *slot = wsjtx_js8slot_alloc();
    int16_t *raw = NULL;
    int cap = 0;
    int c, i;

    for (c = 0; c < js8slot_ncases; c++) {
        const js8slot_case_t *v = &js8slot_cases[c];
        wsjtx_js8slot_opts_t opts;
        int nmax;
        cap_t got;

        if (!wsjtx_js8slot_setup(slot, v->nsubmode)) {
            printf("FAIL setup-%s\n", v->name);
            fails++;
            continue;
        }
        nmax = wsjtx_js8slot_nmax(slot);
        if (nmax > cap) {
            free(raw);
            raw = malloc((size_t)nmax * sizeof(*raw));
            if (!raw) {
                printf("FAIL alloc-%s\n", v->name);
                fails++;
                break;
            }
            cap = nmax;
        }
        if (v->kind == 0) {
            wsjtx_synth_js8(v->it1, v->nsubmode, v->f0,
                v->snrdb, v->xdt0, (uint32_t)v->seed, raw,
                nmax);
        } else if (v->kind == 1) {
            wsjtx_synth_js8mix(v->it1, v->nsubmode, v->f0,
                v->snrdb, v->it2, v->f0b, v->snrdbb,
                (uint32_t)v->seed, raw, nmax);
        } else {
            wsjtx_synth_noisen((uint32_t)v->seed, raw,
                nmax);
        }
        opts.nsubmode = v->nsubmode;
        opts.nfqso = v->nfqso;
        opts.ndepth = v->ndepth;
        opts.nfa = v->nfa;
        opts.nfb = v->nfb;
        opts.nagain = v->nagain;
        opts.napwid = v->napwid;
        got.ndec = 0;
        got.ncand = 0;
        if (wsjtx_js8slot_decode(slot, raw, &opts, dec_cb,
            v->ncand > 0 ? cand_cb : NULL, &got) != 0) {
            printf("FAIL decode-%s\n", v->name);
            fails++;
            continue;
        }
        if (got.ndec != v->ndec) {
            printf("FAIL ndec-%s got %d want %d\n",
                v->name, got.ndec, v->ndec);
            fails++;
            continue;
        }
        for (i = 0; i < v->ndec; i++) {
            const js8slot_dec_t *w = &v->dec[i];

            if (got.dec[i].nsnr != w->nsnr) {
                printf("FAIL nsnr-%s.%d got %d want %d\n",
                    v->name, i, got.dec[i].nsnr, w->nsnr);
                fails++;
            }
            if (got.dec[i].xdt != w->xdt ||
                got.dec[i].f1 != w->f1) {
                printf("FAIL decpos-%s.%d got %.9g/%.9g"
                    " want %.9g/%.9g\n", v->name, i,
                    got.dec[i].xdt, got.dec[i].f1,
                    w->xdt, w->f1);
                fails++;
            }
            if (memcmp(got.dec[i].msg, w->msg, 37) != 0) {
                printf("FAIL decmsg-%s.%d got %.37s"
                    " want %.37s\n", v->name, i,
                    got.dec[i].msg, w->msg);
                fails++;
            }
            if (got.dec[i].nap != w->nap) {
                printf("FAIL nap-%s.%d got %d want %d\n",
                    v->name, i, got.dec[i].nap, w->nap);
                fails++;
            }
            if (!closetol(got.dec[i].qual, w->qual,
                QUAL_ABS, QUAL_REL)) {
                printf("FAIL qual-%s.%d got %.9g want %.9g\n",
                    v->name, i, got.dec[i].qual, w->qual);
                fails++;
            }
        }
        if (v->ncand > 0) {
            if (got.ncand != v->ncand) {
                printf("FAIL ncand-%s got %d want %d\n",
                    v->name, got.ncand, v->ncand);
                fails++;
                continue;
            }
            for (i = 0; i < v->ncand; i++) {
                const js8slot_cand_t *w = &v->cand[i];
                const wsjtx_js8slot_cand_t *g =
                    &got.cand[i];

                if (g->pass != w->pass ||
                    g->icand != w->icand) {
                    printf("FAIL candix-%s.%d got %d/%d"
                        " want %d/%d\n", v->name, i,
                        g->pass, g->icand, w->pass,
                        w->icand);
                    fails++;
                }
                if (!closetol(g->sync, w->sync, SYNC_ABS,
                    SYNC_REL)) {
                    printf("FAIL sync-%s.%d got %.9g"
                        " want %.9g\n", v->name, i,
                        g->sync, w->sync);
                    fails++;
                }
                if (g->f1g != w->f1g ||
                    g->xdtg != w->xdtg) {
                    printf("FAIL candpos-%s.%d"
                        " got %.9g/%.9g"
                        " want %.9g/%.9g\n",
                        v->name, i, g->f1g, g->xdtg,
                        w->f1g, w->xdtg);
                    fails++;
                }
                /* Refined positions on bailed rows pick
                 * noise peaks and feed nothing downstream;
                 * success and exhausted rows stay exact. */
                if (w->bailed == 0 &&
                    (g->f1r != w->f1r ||
                    g->xdtr != w->xdtr)) {
                    printf("FAIL candref-%s.%d"
                        " got %.9g/%.9g"
                        " want %.9g/%.9g\n",
                        v->name, i, g->f1r, g->xdtr,
                        w->f1r, w->xdtr);
                    fails++;
                }
                if (g->nhard != w->nhard ||
                    g->nbad != w->nbad ||
                    g->ipass != w->ipass ||
                    g->iap != w->iap ||
                    g->nsnr != w->nsnr) {
                    printf("FAIL candout-%s.%d"
                        " got %d/%d/%d/%d/%d"
                        " want %d/%d/%d/%d/%d\n", v->name,
                        i, g->nhard, g->nbad, g->ipass,
                        g->iap, g->nsnr, w->nhard, w->nbad,
                        w->ipass, w->iap, w->nsnr);
                    fails++;
                }
                if (!closetol(g->dmin, w->dmin, DMIN_ABS,
                    DMIN_REL)) {
                    printf("FAIL dmin-%s.%d got %.9g"
                        " want %.9g\n", v->name, i,
                        g->dmin, w->dmin);
                    fails++;
                }
                if (!closetol(g->xsnr, w->xsnr, XSNR_ABS,
                    XSNR_REL)) {
                    printf("FAIL xsnr-%s.%d got %.9g"
                        " want %.9g\n", v->name, i,
                        g->xsnr, w->xsnr);
                    fails++;
                }
                if (memcmp(g->msg, w->msg, 37) != 0) {
                    printf("FAIL candmsg-%s.%d got %.37s"
                        " want %.37s\n", v->name, i,
                        g->msg, w->msg);
                    fails++;
                }
                if ((w->bailed != 0) !=
                    (g->nbad == 1 && g->ipass == -99)) {
                    printf("FAIL bailed-%s.%d got %d/%d"
                        " want %d\n", v->name, i, g->nbad,
                        g->ipass, w->bailed);
                    fails++;
                }
            }
        }
    }

    free(raw);
    wsjtx_js8slot_free(slot);
    if (fails == 0)
        printf("js8slot: all ok\n");
    return fails != 0;
}
