/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JT9SLOT_H
#define WSJTX_JT9SLOT_H

#include <stdint.h>

/** JT9 slot decode: sync search with the dual-queue
 *  candidate loop, acceptance gates, and the decode
 *  callback. Single-shot disk path. File output stays
 *  out; the wideband submodes follow as a later unit. */

/** Downsampled block length behind the front end. */
#define WSJTX_JT9SLOT_NPTS8 74736

/** Accepted-decode callback. Mirrors the upstream slot
 *  callback: sync carries the sync quality, snr the
 *  integer SNR, dt and freq the estimates, drift the
 *  integer drift bins, decoded 22 message chars plus a
 *  null. */
typedef void (*wsjtx_jt9slot_cb)(void *ctx, float sync, int snr,
    float dt, float freq, int drift,
    const char decoded[23]);

/** Slot decode options. nfqso/ntol bound the first
 *  queue; nfa/nfb bound the second, with nfsplit as its
 *  lower edge in dual mode. ndepth low bits take 1-3.
 *  nmode takes 9, or 65+9 for dual mode. Nonzero
 *  nagain runs the second-pass limits and skips the
 *  second queue. nsubmode past zero with nmode 9 runs
 *  the wideband path with tone spacing times 2**nsubmode
 *  instead of the queue loop. */
typedef struct {
    int nfqso;
    int ntol;
    int nfa;
    int nfsplit;
    int nfb;
    int ndepth;
    int nmode;
    int nagain;
    int nsubmode;
} wsjtx_jt9slot_opts_t;

/** Slot workspace. Holds the stage workspaces, the
 *  spectra, and the sync metrics. */
typedef struct wsjtx_jt9slot wsjtx_jt9slot_t;

/** Allocate a workspace. Returns NULL on failure. */
wsjtx_jt9slot_t *wsjtx_jt9slot_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_jt9slot_free(wsjtx_jt9slot_t *s);

/** Run one slot decode over npts 12 kHz samples. Needs
 *  at least 8*NPTS8 samples. Fires the callback per
 *  accepted decode. Returns 0 on success, -1 on bad
 *  options or short input. */
int wsjtx_jt9slot_decode(wsjtx_jt9slot_t *s, const int16_t *id2,
    int npts, const wsjtx_jt9slot_opts_t *opts,
    wsjtx_jt9slot_cb cb, void *ctx);

#endif
