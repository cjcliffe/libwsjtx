/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_FST4DEMOD_H
#define WSJTX_FST4DEMOD_H

#include <wsjtx/complex.h>

/** FST4 per-candidate demodulation: symbol correlations,
 *  sync quality gates, multi-block noncoherent bit LLRs,
 *  and the data-bit gather. Mirrors
 *  get_fst4_bitmetrics plus the llrs assembly. */

#define WSJTX_FST4DEMOD_NSYM 160
#define WSJTX_FST4DEMOD_NBIT 320
#define WSJTX_FST4DEMOD_NLLR 240
#define WSJTX_FST4DEMOD_NCOL 4

typedef struct wsjtx_fst4demod wsjtx_fst4demod_t;

wsjtx_fst4demod_t *wsjtx_fst4demod_alloc(void);
void wsjtx_fst4demod_free(wsjtx_fst4demod_t *d);

/** Set the samples per symbol. Needs nss >= 1. Returns 0
 *  on success, -1 on a bad size. */
int wsjtx_fst4demod_setup(wsjtx_fst4demod_t *d, int nss);

/** Demodulate one frame of NSYM * nss baseband samples.
 *  bitmetrics takes NCOL * NBIT entries with column c at
 *  [c * NBIT + i]; s4 takes NSYM * 4 tone powers with
 *  symbol k tone t at [k * 4 + t]. nsync_qual counts hard
 *  sync-bit matches; badsync reports the quality gates.
 *  On a gate trip the outputs keep whatever the gates
 *  passed: s4 is always filled, bitmetrics stays zeroed
 *  past the first gate and unnormalized past the second,
 *  and nsync_qual is unset past the first. Needs
 *  setup. */
void wsjtx_fst4demod_demod(wsjtx_fst4demod_t *d,
    const wsjtx_complex_f *cframe, float *bitmetrics,
    float *s4, int *nsync_qual, int *badsync);

/** Gather the data-bit LLRs: NCOL * NLLR entries with
 *  column c at [c * NLLR + i]. Pure. */
void wsjtx_fst4demod_llrs(const float *bitmetrics, float *llrs);

#endif
