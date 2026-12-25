/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/ft8code.h>
#include <wsjtx/ft8slot.h>
#include <wsjtx/jt77code.h>
#include "synth.h"
#include "ft8slot_vectors.inc"

#define TOL_SYNC_ABS 3e-3f
#define TOL_SYNC_REL 3e-3f
#define TOL_XDT 1e-6f
#define TOL_F1R 1.0f
#define TOL_DMIN 1e-2f
#define TOL_XSNR 1e-3f
#define TOL_QUAL 1e-3f
#define SYNC_FLOOR 2.0f

static int fails = 0;
static float dev_sync = 0.0f;
static float dev_xdt = 0.0f;
static float dev_dmin = 0.0f;
static float dev_xsnr = 0.0f;
static float dev_qual = 0.0f;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

static float fdev(float got, float want)
{
    float d = fabsf(got - want);

    if (fabsf(want) > 1.0f)
        d /= fabsf(want);
    return d;
}

static void make_tones(wsjtx_jt77code_t *jc, wsjtx_ft8code_t *fc,
    const char *msg, int tones[79])
{
    char c77[77];
    int i3 = -1, n3 = -1;

    wsjtx_jt77code_pack77(jc, msg, &i3, &n3, c77);
    wsjtx_ft8code_encode(fc, c77, tones, NULL);
}

static void render_stim(wsjtx_jt77code_t *jc, wsjtx_ft8code_t *fc,
    const ft8slot_stim_t *s, int16_t *pcm)
{
    if (s->kind == 1) {
        wsjtx_synth_noisen(s->seed, pcm, 180000);
    } else if (s->kind == 3) {
        int t1[79], t2[79];

        make_tones(jc, fc, s->msg, t1);
        make_tones(jc, fc, s->msg2, t2);
        wsjtx_synth_ft8mix(t1, s->f0, s->snrdb, t2, s->f02,
            s->snr2, s->seed, pcm);
    } else {
        int tones[79];

        make_tones(jc, fc, s->msg, tones);
        wsjtx_synth_ft8(tones, s->f0, s->snrdb, s->xdt,
            s->seed, pcm);
    }
}

typedef struct {
    ft8slot_dec_t dec[200];
    int ndec;
    wsjtx_ft8slot_cand_t cand[2048];
    int ncand;
} capture_t;

static void dec_cb(void *ctx, float sync, int nsnr, float xdt,
    float f1, const char msg[38], int nap, float qual)
{
    capture_t *c = (capture_t *)ctx;

    if (c->ndec < 200) {
        c->dec[c->ndec].sync = sync;
        c->dec[c->ndec].nsnr = nsnr;
        c->dec[c->ndec].xdt = xdt;
        c->dec[c->ndec].f1 = f1;
        memcpy(c->dec[c->ndec].msg, msg, 38);
        c->dec[c->ndec].nap = nap;
        c->dec[c->ndec].qual = qual;
        c->ndec++;
    }
}

static void cand_cb(void *ctx, const wsjtx_ft8slot_cand_t *cand)
{
    capture_t *c = (capture_t *)ctx;

    if (c->ncand < 2048)
        c->cand[c->ncand++] = *cand;
}

static const char *call_or_null(const char *padded12)
{
    int i;

    for (i = 0; i < 12; i++) {
        if (padded12[i] != ' ')
            return padded12;
    }
    return NULL;
}

int main(void)
{
    wsjtx_jt77code_t *jc = wsjtx_jt77code_alloc();
    wsjtx_ft8code_t *fc = wsjtx_ft8code_alloc();
    wsjtx_ft8slot_t *slot = wsjtx_ft8slot_alloc();
    static int16_t pcm[180000];
    char tag[128];
    int k, i;

    check("alloc", jc != NULL && fc != NULL && slot != NULL);
    if (jc == NULL || fc == NULL || slot == NULL)
        return 1;
    for (k = 0; k < ft8slot_ncases; k++) {
        const ft8slot_case_t *w = ft8slot_cases[k];
        wsjtx_ft8slot_opts_t opts;
        capture_t cap;

        memset(&cap, 0, sizeof(cap));
        render_stim(jc, fc, &ft8slot_stim[w->stim], pcm);
        opts.nqso = w->nqso;
        opts.nfqso = w->nfqso;
        opts.nftx = w->nftx;
        opts.ndepth = w->ndepth;
        opts.nfa = 100;
        opts.nfb = 3000;
        opts.ncontest = w->ncontest;
        opts.nagain = w->nagain;
        opts.lft8ap = w->lapon;
        opts.lapcqonly = w->lapcq;
        opts.napwid = 20;
        opts.emedelay = w->eme;
        opts.mycall = call_or_null(w->my);
        opts.hiscall = call_or_null(w->hi);
        snprintf(tag, sizeof(tag), "slot[%d] rc", k);
        check(tag,
            wsjtx_ft8slot_decode(slot, pcm, &opts, dec_cb,
                cand_cb, &cap) == 0);
        snprintf(tag, sizeof(tag), "slot[%d] ndec %d want %d",
            k, cap.ndec, w->ndec);
        if (cap.ndec != w->ndec) {
            for (i = 0; i < cap.ndec; i++)
                printf("  got dec sync=%.5g nsnr=%d "
                    "xdt=%.5g f1=%.5g msg=%.20s nap=%d "
                    "qual=%.5g\n",
                    cap.dec[i].sync, cap.dec[i].nsnr,
                    cap.dec[i].xdt, cap.dec[i].f1,
                    cap.dec[i].msg, cap.dec[i].nap,
                    cap.dec[i].qual);
        }
        check(tag, cap.ndec == w->ndec);
        for (i = 0; i < cap.ndec && i < w->ndec; i++) {
            float d = fdev(cap.dec[i].sync, w->dec[i].sync);

            if (d > dev_sync)
                dev_sync = d;
            snprintf(tag, sizeof(tag), "slot[%d] dec[%d] sync",
                k, i);
            check(tag,
                fabsf(cap.dec[i].sync - w->dec[i].sync) <=
                TOL_SYNC_ABS +
                TOL_SYNC_REL * fabsf(w->dec[i].sync));
            snprintf(tag, sizeof(tag), "slot[%d] dec[%d] nsnr",
                k, i);
            check(tag, cap.dec[i].nsnr == w->dec[i].nsnr);
            d = fabsf(cap.dec[i].xdt - w->dec[i].xdt);
            if (d > dev_xdt)
                dev_xdt = d;
            snprintf(tag, sizeof(tag), "slot[%d] dec[%d] xdt",
                k, i);
            check(tag, d <= TOL_XDT);
            snprintf(tag, sizeof(tag), "slot[%d] dec[%d] f1",
                k, i);
            check(tag, cap.dec[i].f1 == w->dec[i].f1);
            snprintf(tag, sizeof(tag), "slot[%d] dec[%d] msg",
                k, i);
            check(tag,
                memcmp(cap.dec[i].msg, w->dec[i].msg, 37) ==
                0);
            snprintf(tag, sizeof(tag), "slot[%d] dec[%d] nap",
                k, i);
            check(tag, cap.dec[i].nap == w->dec[i].nap);
            d = fabsf(cap.dec[i].qual - w->dec[i].qual);
            if (d > dev_qual)
                dev_qual = d;
            snprintf(tag, sizeof(tag),
                "slot[%d] dec[%d] qual", k, i);
            check(tag, d <= TOL_QUAL);
        }
        {
            static int used[2048];
            int matched = 0;

            for (i = 0; i < cap.ncand; i++)
                used[i] = 0;
            for (i = 0; i < w->ncand; i++) {
                const ft8slot_cand_t *e = &w->cand[i];
                int j, hit = -1;

                for (j = 0; j < cap.ncand; j++) {
                    const wsjtx_ft8slot_cand_t *g =
                        &cap.cand[j];

                    if (!used[j] && g->pass == e->pass &&
                        fabsf(g->f1g - e->f1g) < 0.1f &&
                        fabsf(g->xdtg - e->xdtg) < 0.001f) {
                        hit = j;
                        break;
                    }
                }
                if (hit < 0) {
                    if (e->sync >= SYNC_FLOOR ||
                        e->nbad == 0) {
                        snprintf(tag, sizeof(tag),
                            "slot[%d] missing p%dc%d "
                            "sync=%.5g", k, e->pass,
                            e->icand, e->sync);
                        check(tag, 0);
                    }
                    continue;
                }
                used[hit] = 1;
                matched++;
                {
                    const wsjtx_ft8slot_cand_t *g =
                        &cap.cand[hit];
                    float d;
                    int ok = 1;

                    if (fabsf(g->sync - e->sync) >
                        TOL_SYNC_ABS +
                        TOL_SYNC_REL * fabsf(e->sync))
                        ok = 0;
                    d = fdev(g->sync, e->sync);
                    if (d > dev_sync)
                        dev_sync = d;
                    if (fabsf(g->f1r - e->f1r) > TOL_F1R)
                        ok = 0;
                    if (fabsf(g->xdtr - e->xdtr) > TOL_XDT)
                        ok = 0;
                    d = fabsf(g->xdtr - e->xdtr);
                    if (d > dev_xdt)
                        dev_xdt = d;
                    if (g->nhard != e->nhard ||
                        g->nbad != e->nbad ||
                        g->ipass != e->ipass ||
                        g->iap != e->iap || g->nsnr != e->nsnr)
                        ok = 0;
                    d = fdev(g->dmin, e->dmin);
                    if (d > dev_dmin)
                        dev_dmin = d;
                    if (d > TOL_DMIN)
                        ok = 0;
                    d = fdev(g->xsnr, e->xsnr);
                    if (d > dev_xsnr)
                        dev_xsnr = d;
                    if (g->nbad == 0 && d > TOL_XSNR)
                        ok = 0;
                    if (memcmp(g->msg, e->msg, 37) != 0)
                        ok = 0;
                    if (!ok) {
                        snprintf(tag, sizeof(tag),
                            "slot[%d] cand p%dc%d", k,
                            e->pass, e->icand);
                        printf("  got sync=%.5g f1r=%.5g "
                            "xdtr=%.5g nh=%d nb=%d ip=%d "
                            "ia=%d ns=%d dmin=%.5g "
                            "xsnr=%.5g msg=%.12s\n",
                            g->sync, g->f1r, g->xdtr,
                            g->nhard, g->nbad, g->ipass,
                            g->iap, g->nsnr, g->dmin,
                            g->xsnr, g->msg);
                        printf("  exp sync=%.5g f1r=%.5g "
                            "xdtr=%.5g nh=%d nb=%d ip=%d "
                            "ia=%d ns=%d dmin=%.5g "
                            "xsnr=%.5g msg=%.12s\n",
                            e->sync, e->f1r, e->xdtr,
                            e->nhard, e->nbad, e->ipass,
                            e->iap, e->nsnr, e->dmin,
                            e->xsnr, e->msg);
                        check(tag, 0);
                    }
                }
            }
            {
                int extra = 0;

                for (i = 0; i < cap.ncand; i++) {
                    if (used[i])
                        continue;
                    extra++;
                    if (cap.cand[i].sync >= SYNC_FLOOR ||
                        cap.cand[i].nbad == 0) {
                        snprintf(tag, sizeof(tag),
                            "slot[%d] extra p%dc%d "
                            "sync=%.5g", k, cap.cand[i].pass,
                            cap.cand[i].icand,
                            cap.cand[i].sync);
                        check(tag, 0);
                    }
                }
                if (extra > 0)
                    printf("  (slot[%d] %d extra weak "
                        "cands tolerated)\n", k, extra);
            }
            if (matched < w->ncand)
                printf("  (slot[%d] %d weak flank cands "
                    "tolerated)\n", k, w->ncand - matched);
        }
    }
    printf("worst sync=%.3g xdt=%.3g dmin=%.3g xsnr=%.3g "
        "qual=%.3g\n",
        dev_sync, dev_xdt, dev_dmin, dev_xsnr, dev_qual);
    if (fails == 0)
        printf("ft8slot: all ok\n");
    wsjtx_jt77code_free(jc);
    wsjtx_ft8code_free(fc);
    wsjtx_ft8slot_free(slot);
    return fails != 0;
}
