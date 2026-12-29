/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JTTYSLOT_H
#define WSJTX_JTTYSLOT_H

#include <stdint.h>

/** JTTY slot decode: the stepping loop, the
 *  candidate sweep with subtraction and retro
 *  passes, message assembly with continuation
 *  and alias rejection, and the decode callback.
 *  Single-shot disk path. Live capture, the
 *  receive context, and file output stay out. */

/** Message update kinds, growing through
 *  terminal. Reception-ended flushes open
 *  assemblies when the stream ends. */
#define WSJTX_JTTYSLOT_GROWING 0
#define WSJTX_JTTYSLOT_COMPLETE 1
#define WSJTX_JTTYSLOT_EXPIRED 2
#define WSJTX_JTTYSLOT_RECEPTION_ENDED 3

/** Decode callback. Mirrors the upstream update
 *  queue: message_id counts from 1 per decode
 *  call, f1 the latest frequency, start_tsync
 *  the message start in seconds, snr the first
 *  frame SNR, complete nonzero on the last
 *  frame, terminal the update kind, decoded the
 *  display text. */
typedef void (*wsjtx_jttyslot_cb)(void *ctx,
    int64_t message_id, float f1, float start_tsync,
    int snr, int complete, int terminal,
    const char decoded[81]);

/** Slot decode options. nsps is 240, 320, 384,
 *  or 480; nfa/nfb bound the search; f0/ftol
 *  center channel 0; smin gates it. */
typedef struct {
    int nsps;
    int nfa;
    int nfb;
    float f0;
    float ftol;
    float smin;
} wsjtx_jttyslot_opts_t;

/** Slot workspace. Holds the stage workspaces,
 *  the search state, and the assemblies. */
typedef struct wsjtx_jttyslot wsjtx_jttyslot_t;

/** Allocate a workspace. Returns NULL on failure. */
wsjtx_jttyslot_t *wsjtx_jttyslot_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_jttyslot_free(wsjtx_jttyslot_t *s);

/** Run one slot decode over npts 12 kHz samples.
 *  Fires the callback per queued message update;
 *  cb may be NULL to skip it. Returns 0 on
 *  success, -1 on bad options or short input. */
int wsjtx_jttyslot_decode(wsjtx_jttyslot_t *s,
    const int16_t *pcm, int npts,
    const wsjtx_jttyslot_opts_t *opts,
    wsjtx_jttyslot_cb cb, void *ctx);

#endif
