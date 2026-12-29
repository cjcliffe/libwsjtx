/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JS8SLOT_H
#define WSJTX_JS8SLOT_H

/** JS8 full-slot decode: multi-pass sync and candidate
 *  loop with subtraction, acceptance gates, and dupe
 *  suppression. Mirrors the js8X_decode drivers. Covers
 *  the single-shot disk path. */

#include <stdint.h>

/** Slot workspace. */
typedef struct wsjtx_js8slot wsjtx_js8slot_t;

/** Slot options. */
typedef struct {
    int nsubmode, nfqso, ndepth, nfa, nfb, nagain, napwid;
} wsjtx_js8slot_opts_t;

/** Accepted-decode callback. msg holds 37 characters plus
 *  a terminator. */
typedef void (*wsjtx_js8slot_cb)(void *ctx, int nsnr,
    float xdt, float f1, const char msg[38], int nap,
    float qual);

/** Per-candidate attempt report. */
typedef struct {
    int pass, icand;
    float sync, f1g, xdtg, f1r, xdtr;
    int nhard, nbad, ipass, iap, nsnr;
    float dmin, xsnr;
    char msg[38];
} wsjtx_js8slot_cand_t;

/** Per-candidate callback. NULL for none. */
typedef void (*wsjtx_js8slot_cand_cb)(void *ctx,
    const wsjtx_js8slot_cand_t *c);

/** Allocate a workspace. NULL on failure. */
wsjtx_js8slot_t *wsjtx_js8slot_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_js8slot_free(wsjtx_js8slot_t *s);

/** Size the workspace for submode 0, 1, 2, 4, or 8;
 *  returns nonzero on success. */
int wsjtx_js8slot_setup(wsjtx_js8slot_t *s, int nsubmode);

/** Sample count decode expects at 12000 Hz. */
int wsjtx_js8slot_nmax(const wsjtx_js8slot_t *s);

/** Decode one slot from nmax int16 samples. The
 *  submode must match setup. Returns 0 on success,
 *  -1 on bad options. */
int wsjtx_js8slot_decode(wsjtx_js8slot_t *s,
    const int16_t *iwave, const wsjtx_js8slot_opts_t *opts,
    wsjtx_js8slot_cb cb, wsjtx_js8slot_cand_cb cand_cb,
    void *ctx);

#endif
