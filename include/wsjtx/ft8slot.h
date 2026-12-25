/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_FT8SLOT_H
#define WSJTX_FT8SLOT_H

/** FT8 full-slot decode: a-priori setup plus the multi-pass
 *  sync and candidate loop with acceptance gates. Covers
 *  the single-shot disk path; live early stages, the a7
 *  hint table, and timestamp bailouts stay out. */

#include <stdint.h>

/** Slot sample count: 15 s at 12 kHz. */
#define WSJTX_FT8SLOT_NMAX 180000

/** Slot workspace. */
typedef struct wsjtx_ft8slot wsjtx_ft8slot_t;

/** Slot options. Calls are NUL-terminated, NULL for blank. */
typedef struct {
    int nqso, nfqso, nftx, ndepth, nfa, nfb, ncontest;
    int nagain, lft8ap, lapcqonly, napwid;
    float emedelay;
    const char *mycall, *hiscall;
} wsjtx_ft8slot_opts_t;

/** Accepted-decode callback. msg holds 37 characters plus
 *  a terminator. */
typedef void (*wsjtx_ft8slot_cb)(void *ctx, float sync, int nsnr,
    float xdt, float f1, const char msg[38], int nap,
    float qual);

/** Per-candidate attempt report. */
typedef struct {
    int pass, icand;
    float sync, f1g, xdtg, f1r, xdtr;
    int nhard, nbad, ipass, iap, nsnr;
    float dmin, xsnr;
    char msg[38];
} wsjtx_ft8slot_cand_t;

/** Per-candidate callback. NULL for none. */
typedef void (*wsjtx_ft8slot_cand_cb)(void *ctx,
    const wsjtx_ft8slot_cand_t *c);

/** Allocate a workspace. NULL on failure. */
wsjtx_ft8slot_t *wsjtx_ft8slot_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_ft8slot_free(wsjtx_ft8slot_t *s);

/** Decode one slot from 180000 int16 samples. Returns 0 on
 *  success, -1 on bad options. */
int wsjtx_ft8slot_decode(wsjtx_ft8slot_t *s,
    const int16_t iwave[WSJTX_FT8SLOT_NMAX],
    const wsjtx_ft8slot_opts_t *opts, wsjtx_ft8slot_cb cb,
    wsjtx_ft8slot_cand_cb cand_cb, void *ctx);

#endif
