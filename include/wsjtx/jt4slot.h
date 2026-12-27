/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JT4SLOT_H
#define WSJTX_JT4SLOT_H

#include <stdint.h>

/** JT4 slot decode: the resampling front end, the sync
 *  gate, the time-jitter retry loop, message averaging
 *  with its save slots and average reports, the SNR
 *  estimator, and the decode callback. Single-shot disk
 *  path; one candidate per pass. Timer calls, file
 *  output, and the candidate callsign file stay out.
 *  The EME delay, DT tolerance, list UTCs, and second-
 *  pass flag only guard upstream and stay out with
 *  them. */

/** Input bounds in 12 kHz samples: a full frame plus
 *  margin at the bottom, the resampler cap at the top.
 *  Longer input decodes its first MAXPTS samples. */
#define WSJTX_JT4SLOT_MINPTS 600000
#define WSJTX_JT4SLOT_MAXPTS 720000

/** Message-averaging save slots. */
#define WSJTX_JT4SLOT_MAXAVE 64

/** Decode callback. Mirrors the upstream slot
 *  callback: snr the integer SNR, dt and freq the
 *  estimates, have_sync nonzero past the sync gate,
 *  sync '*' or '#' by sync polarity, is_deep nonzero
 *  for a deep-search decode, decoded 22 message chars
 *  plus a null, qual the deep margin or 99.0 on a Fano
 *  decode, ich the one-based winning width, is_average
 *  nonzero for an averaged decode, ave the averaged
 *  periods. Past a failed gate the message is blank,
 *  sync a blank, and ich zero. */
typedef void (*wsjtx_jt4slot_cb)(void *ctx, int snr, float dt,
    int freq, int have_sync, char sync, int is_deep,
    const char decoded[23], float qual, int ich,
    int is_average, int ave);

/** Average-slot report callback. used is nonzero for
 *  slots folded into the average; utc, sync, dt, freq,
 *  and flip echo the save slot. */
typedef void (*wsjtx_jt4slot_avgcb)(void *ctx, int used, int utc,
    float sync, float dt, int freq, int flip);

/** Slot decode options. nfqso/ntol bound the sync
 *  search; minsync adds to the sync gate; minw 0-6
 *  takes the lowest width; ndepth bit 16 enables
 *  averaging and bit 32 the deep fallback, with low
 *  bits 2 and up lowering the deep gate; nsubmode
 *  0-6 selects A-G. nutc tags the period; nonzero
 *  clearave wipes the save slots first. mycall,
 *  hiscall, and hisgrid feed the deep search, NULL
 *  for blank. call3 takes ncall3 CALL3-format lines;
 *  NULL with zero lines decodes without file
 *  candidates. */
typedef struct {
    int nfqso;
    int ntol;
    int minsync;
    int minw;
    int ndepth;
    int nsubmode;
    int nutc;
    int clearave;
    const char *mycall;
    const char *hiscall;
    const char *hisgrid;
    const char *const *call3;
    int ncall3;
} wsjtx_jt4slot_opts_t;

/** Slot workspace. Holds the stage workspaces, the
 *  front-end buffers, and the averaging slots. */
typedef struct wsjtx_jt4slot wsjtx_jt4slot_t;

/** Allocate a workspace. Returns NULL on failure. */
wsjtx_jt4slot_t *wsjtx_jt4slot_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_jt4slot_free(wsjtx_jt4slot_t *s);

/** Run one slot decode over npts 12 kHz samples.
 *  Fires the decode callback per report and the
 *  average callback per save slot when averaging
 *  runs; either callback may be NULL to skip it.
 *  Returns 0 on success, -1 on bad options, short
 *  input, or a submode outside the audio range. */
int wsjtx_jt4slot_decode(wsjtx_jt4slot_t *s, const int16_t *id2,
    int npts, const wsjtx_jt4slot_opts_t *opts,
    wsjtx_jt4slot_cb cb, void *ctx,
    wsjtx_jt4slot_avgcb avgcb, void *avgctx);

#endif
