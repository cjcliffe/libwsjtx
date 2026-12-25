/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#ifndef WSJTX_FT4SLOT_H
#define WSJTX_FT4SLOT_H

/** FT4 slot decode: sync search, per-candidate demodulation,
 *  subtraction, and dupe suppression over the standard
 *  multi-pass loop. */

#include <stdint.h>

/** Slot sample count. */
#define WSJTX_FT4SLOT_NMAX 72576

/** Decode options. Calls are NUL-terminated or NULL. */
typedef struct {
    int nqso;
    int nfqso;
    int nfa;
    int nfb;
    int ndepth;
    int ncontest;
    int lapcqonly;
    const char *mycall;
    const char *hiscall;
} wsjtx_ft4slot_opts_t;

/** Fired for each accepted decode. msg37 carries 37 message
 *  bytes plus a NUL. nap is the a-priori type (0 for plain
 *  decodes). */
typedef void (*wsjtx_ft4slot_decode_cb)(void *ctx, float sync,
    int nsnr, float xdt, float f1, const char msg37[38],
    int nap, float qual);

/** One attempted candidate. f1/xdt report the last gated
 *  segment or their entry values; msg is blank-padded on
 *  failure. */
typedef struct {
    int pass;
    int icand;
    float sync;
    float f1g;
    float f1r;
    float xdtr;
    int nhard;
    int nbad;
    int ipass;
    int iap;
    int nsnr;
    float dmin;
    float qual;
    char msg[38];
} wsjtx_ft4slot_cand_t;

/** Fired for each attempted candidate, or NULL. */
typedef void (*wsjtx_ft4slot_cand_cb)(void *ctx,
    const wsjtx_ft4slot_cand_t *cand);

/** Slot decoder workspace. */
typedef struct wsjtx_ft4slot wsjtx_ft4slot_t;

/** Allocate a workspace. NULL on failure. */
wsjtx_ft4slot_t *wsjtx_ft4slot_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_ft4slot_free(wsjtx_ft4slot_t *s);

/** Decode one slot of 16-bit samples. Returns the decode
 *  count, or -1 on bad options. */
int wsjtx_ft4slot_decode(wsjtx_ft4slot_t *s,
    const int16_t iwave[WSJTX_FT4SLOT_NMAX],
    const wsjtx_ft4slot_opts_t *o,
    wsjtx_ft4slot_decode_cb cb, wsjtx_ft4slot_cand_cb cand_cb,
    void *ctx);

#endif
