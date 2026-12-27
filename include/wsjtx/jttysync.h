/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JTTYSYNC_H
#define WSJTX_JTTYSYNC_H

#include <stdint.h>
#include <wsjtx/complex.h>

/** JTTY sync search: analytic front end, sync
 *  surface with chirp and full-FFT paths, channel
 *  and candidate search with peak refinement, and
 *  the sync-tone gate. */

/** Sync candidate row. pt, pa, and irxsync seed
 *  the frame decode: the sync-tone signal and
 *  total powers with the 13 hard sync
 *  decisions. */
typedef struct {
    int ichan;
    int ic;
    int nsync;
    float f1;
    float xdt;
    float snrdb;
    float pt;
    float pa;
    int irxsync[13];
} wsjtx_jttycand_t;

/** Opaque sync search holding the surface. */
typedef struct wsjtx_jttysync wsjtx_jttysync_t;

/** Allocate a search for nsps samples per symbol
 *  and nchunk input samples. Returns NULL on
 *  failure. */
wsjtx_jttysync_t *wsjtx_jttysync_alloc(int nsps, int nchunk);

/** Release a search. NULL-safe. */
void wsjtx_jttysync_free(wsjtx_jttysync_t *sync);

/** Load a chunk: analytic front end and sync
 *  surface over the channel span. */
void wsjtx_jttysync_load(wsjtx_jttysync_t *sync,
    const int16_t *iwave, int nfa, int nfb, float f0,
    float ftol);

/** Analytic buffer for subtraction, nchunk/2
 *  samples. */
wsjtx_complex_f *wsjtx_jttysync_base(wsjtx_jttysync_t *sync);

/** Rebuild the surface from the current analytic
 *  buffer after external subtraction. */
void wsjtx_jttysync_refresh(wsjtx_jttysync_t *sync);

/** Record a decoded channel-0 neighborhood for
 *  fixed-channel masking. */
void wsjtx_jttysync_record_ch0(wsjtx_jttysync_t *sync,
    float f1);

/** Search one channel for up to nc candidates,
 *  appending at cand. Returns the count added. */
int wsjtx_jttysync_channel(wsjtx_jttysync_t *sync, int ichan,
    int nc, float smin, wsjtx_jttycand_t *cand, int maxcand);

/** Per-pick callback, fired after each stored
 *  candidate so the caller can decode and
 *  subtract before the next pick gates. */
typedef void (*wsjtx_jttysync_pickcb)(void *ctx,
    const wsjtx_jttycand_t *cand);

/** Search one channel with a per-pick callback.
 *  cb may be NULL to skip it. */
int wsjtx_jttysync_channel_cb(wsjtx_jttysync_t *sync,
    int ichan, int nc, float smin,
    wsjtx_jttycand_t *cand, int maxcand,
    wsjtx_jttysync_pickcb cb, void *ctx);

/** Report a channel's center frequency and half
 *  width in Hz. */
void wsjtx_jttysync_window(const wsjtx_jttysync_t *sync,
    int ichan, float *fc, float *fwid);

/** Convenience sweep: load, channel 0, then the
 *  fixed channels. Returns the candidate count. */
int wsjtx_jttysync_sweep(wsjtx_jttysync_t *sync,
    const int16_t *iwave, int nfa, int nfb, float f0,
    float ftol, float smin, wsjtx_jttycand_t *cand,
    int maxcand);

#endif
