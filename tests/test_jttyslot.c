/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/jttycode.h>
#include <wsjtx/jttyfec.h>
#include <wsjtx/jttyslot.h>
#include "jttyslot_vectors.inc"
#include "synth.h"

#define SLOT_MAXREC 64

/* Callback float tolerances. Both toolchains measure
 * bit-exact against the oracle; the slack is libm
 * headroom only. */
#define SLOT_F1_TOL 1e-3f
#define SLOT_START_TOL 1e-6

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

static int close_absf(float a, float b, float tol)
{
    float d = a - b;

    if (d < 0.0f)
        d = -d;
    return d <= tol;
}

struct slot_rec {
    int64_t id;
    float f1;
    float start;
    int snr;
    int complete;
    int terminal;
    char text[81];
};

struct slot_cap {
    struct slot_rec recs[SLOT_MAXREC];
    int n;
};

static void on_update(void *ctx, int64_t message_id, float f1,
    float start_tsync, int snr, int complete, int terminal,
    const char decoded[81])
{
    struct slot_cap *cap = ctx;

    if (cap->n >= SLOT_MAXREC)
        return;
    cap->recs[cap->n].id = message_id;
    cap->recs[cap->n].f1 = f1;
    cap->recs[cap->n].start = start_tsync;
    cap->recs[cap->n].snr = snr;
    cap->recs[cap->n].complete = complete;
    cap->recs[cap->n].terminal = terminal;
    snprintf(cap->recs[cap->n].text,
        sizeof(cap->recs[cap->n].text), "%s", decoded);
    cap->n++;
}

static int render_case(wsjtx_jttycode_t *code,
    const struct jttyslot_case *t, int16_t *pcm)
{
    static int tonebuf[2][3 * 59];
    const int *tps[2];
    int nsyms[2];
    float fsegs[2];
    float snrs[2];
    float xdts[2];
    int k;

    for (k = 0; k < t->nsegs; k++) {
        const struct jttyslot_seg *sg = &t->segs[k];
        char mbuf[82];
        char frames[16][35];
        int starts[16];
        int got;
        int f;

        memcpy(mbuf, sg->msg, strlen(sg->msg) + 1);
        got = wsjtx_jttycode_pack(code, mbuf, sg->profile,
            sg->final, frames, starts);
        if (got < sg->first + sg->nf)
            return -1;
        for (f = 0; f < sg->nf; f++) {
            int payload[34];
            int i;

            for (i = 0; i < 34; i++)
                payload[i] = frames[sg->first + f][i] - '0';
            wsjtx_jttyfec_frame(payload,
                tonebuf[k] + f * 59);
        }
        tps[k] = tonebuf[k];
        nsyms[k] = sg->nf * 59;
        fsegs[k] = sg->fseg;
        snrs[k] = sg->snrseg;
        xdts[k] = (float)sg->shift / 12000.0f;
    }
    wsjtx_synth_jttymix(t->nsegs > 0 ? tps : NULL,
        t->nsegs > 0 ? nsyms : NULL, t->nsegs, t->nsps,
        t->nsegs > 0 ? fsegs : NULL,
        t->nsegs > 0 ? snrs : NULL,
        t->nsegs > 0 ? xdts : NULL, t->seed, pcm,
        t->nout);
    return 0;
}

int main(void)
{
    wsjtx_jttycode_t *code;
    wsjtx_jttyslot_t *slot;
    int16_t *pcm;
    size_t v, n;
    char label[64];
    int maxout = 0;

    code = wsjtx_jttycode_alloc();
    slot = wsjtx_jttyslot_alloc();
    if (code == NULL || slot == NULL) {
        printf("FAIL alloc\n");
        return 1;
    }
    n = sizeof(jttyslot_cases) / sizeof(jttyslot_cases[0]);
    for (v = 0; v < n; v++) {
        if (jttyslot_cases[v].nout > maxout)
            maxout = jttyslot_cases[v].nout;
    }
    pcm = malloc((size_t)maxout * sizeof(int16_t));
    if (pcm == NULL) {
        printf("FAIL alloc\n");
        return 1;
    }
    for (v = 0; v < n; v++) {
        const struct jttyslot_case *t = &jttyslot_cases[v];
        wsjtx_jttyslot_opts_t opts;
        struct slot_cap cap;
        int i, ok;

        if (render_case(code, t, pcm) != 0) {
            snprintf(label, sizeof(label), "%s render",
                t->name);
            check(label, 0);
            continue;
        }
        memset(&opts, 0, sizeof(opts));
        opts.nsps = t->nsps;
        opts.nfa = t->nfa;
        opts.nfb = t->nfb;
        opts.f0 = t->f0;
        opts.ftol = t->ftol;
        opts.smin = t->smin;
        cap.n = 0;
        ok = wsjtx_jttyslot_decode(slot, pcm, t->nout,
            &opts, on_update, &cap);
        snprintf(label, sizeof(label), "%s rc", t->name);
        check(label, ok == 0);
        snprintf(label, sizeof(label), "%s count", t->name);
        if (cap.n != t->nupd) {
            printf("  %s: got %d want %d\n", t->name,
                cap.n, t->nupd);
            for (i = 0; i < cap.n; i++) {
                printf("  got %d: id=%d f1=%.5f start=%.7f "
                    "eom=%d snr=%d term=%d |%s|\n", i,
                    (int)cap.recs[i].id, cap.recs[i].f1,
                    cap.recs[i].start,
                    cap.recs[i].complete, cap.recs[i].snr,
                    cap.recs[i].terminal,
                    cap.recs[i].text);
            }
            check(label, 0);
            continue;
        }
        check(label, 1);
        for (i = 0; i < cap.n; i++) {
            const struct jttyslot_upd *u = &t->upd[i];
            const struct slot_rec *r = &cap.recs[i];

            snprintf(label, sizeof(label), "%s u%d id",
                t->name, i);
            check(label, r->id == u->id);
            snprintf(label, sizeof(label), "%s u%d f1",
                t->name, i);
            if (!close_absf(r->f1, u->f1, SLOT_F1_TOL)) {
                printf("  %s u%d: f1 got %.5f want %.5f\n",
                    t->name, i, r->f1, u->f1);
                check(label, 0);
            } else {
                check(label, 1);
            }
            snprintf(label, sizeof(label), "%s u%d start",
                t->name, i);
            if (!close_absf(r->start, (float)u->start,
                (float)SLOT_START_TOL)) {
                printf("  %s u%d: start got %.9g want %.9g\n",
                    t->name, i, r->start, u->start);
                check(label, 0);
            } else {
                check(label, 1);
            }
            snprintf(label, sizeof(label), "%s u%d flags",
                t->name, i);
            check(label, r->complete == u->eom &&
                r->snr == u->snr && r->terminal == u->term);
            snprintf(label, sizeof(label), "%s u%d text",
                t->name, i);
            if (strcmp(r->text, u->text) != 0) {
                printf("  %s u%d: got |%s| want |%s|\n",
                    t->name, i, r->text, u->text);
                check(label, 0);
            } else {
                check(label, 1);
            }
        }
    }
    free(pcm);
    wsjtx_jttyslot_free(slot);
    wsjtx_jttycode_free(code);
    if (fails != 0)
        return 1;
    printf("jttyslot: all ok\n");
    return 0;
}
