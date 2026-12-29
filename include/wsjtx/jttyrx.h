/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JTTYRX_H
#define WSJTX_JTTYRX_H

#include <stdint.h>

/** Streaming JTTY reception: message assemblies
 *  persist across feed calls, so transmissions
 *  spanning feed boundaries decode whole. Ports
 *  lib/jtty/jtty_receive_context.f90 on the
 *  WSJT-X 3.3 beta line. Sample numbers are
 *  absolute 1-based positions in the caller
 *  stream; the first stream sample is 1.
 *
 *  The workspace is the slot decoder state;
 *  single-shot decode and streaming calls share
 *  it and must not interleave. Each workspace
 *  numbers its own messages from 1; upstream
 *  numbers them from a process-wide counter.
 *  The unused upstream session id stays out. */

/** Opaque workspace, shared with the slot API. */
typedef struct wsjtx_jttyslot wsjtx_jttyrx_t;

/** Allocate a workspace. Returns NULL on failure. */
wsjtx_jttyrx_t *wsjtx_jttyrx_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_jttyrx_free(wsjtx_jttyrx_t *r);

/** Begin a reception at nsps samples per symbol
 *  (240, 320, 384, or 480). Searches run on the
 *  grid grid_origin + k * step with step a
 *  quarter frame, starting at first_search
 *  rounded up to the grid. Flushes any running
 *  reception first. Bad nsps leaves the
 *  workspace stopped. */
void wsjtx_jttyrx_begin(wsjtx_jttyrx_t *r,
    int64_t grid_origin, int64_t first_search, int nsps);

/** Absolute sample of the next search window, or
 *  0 before the first begin. */
int64_t wsjtx_jttyrx_next_search(const wsjtx_jttyrx_t *r);

/** Oldest absolute sample the next process call
 *  must still cover for retro windows, or 0
 *  before the first begin. */
int64_t wsjtx_jttyrx_next_required(
    const wsjtx_jttyrx_t *r);

/** Run up to max_steps search windows over the
 *  retained audio pcm[count], whose first sample
 *  is absolute first_sample, searching no window
 *  past stop_sample. Each step runs one forward
 *  or retro candidate sweep. Returns steps
 *  performed, -1 when stopped or misused, or -2
 *  when first_sample already drops audio the
 *  search still needs. */
int wsjtx_jttyrx_process(wsjtx_jttyrx_t *r,
    const int16_t *pcm, int count, int64_t first_sample,
    int64_t stop_sample, int max_steps, int nfa, int nfb,
    float f0, float ftol);

/** End-of-stream process: searches the final
 *  window past stop_sample as if zeros followed,
 *  once however often called. Arguments mirror
 *  process. */
int wsjtx_jttyrx_process_final(wsjtx_jttyrx_t *r,
    const int16_t *pcm, int count, int64_t first_sample,
    int64_t stop_sample, int max_steps, int nfa, int nfb,
    float f0, float ftol);

/** End the reception, flushing open assemblies
 *  with WSJTX_JTTYSLOT_RECEPTION_ENDED, or
 *  WSJTX_JTTYSLOT_EXPIRED when reason is that. */
void wsjtx_jttyrx_end(wsjtx_jttyrx_t *r, int reason);

/** Drain up to capacity queued message updates in
 *  order. Each takes 80 space-padded display
 *  characters without a terminator; ids count
 *  from 1 per workspace; starts/latest are
 *  absolute seconds; terminals take the
 *  WSJTX_JTTYSLOT kinds. Returns updates taken. */
int wsjtx_jttyrx_take(wsjtx_jttyrx_t *r, int capacity,
    char *text, int64_t *ids, float *freqs,
    double *starts, double *latest, int *terminals,
    int *snrs);

#endif
