// Copyright (c) Charles J. Cliffe
// SPDX-License-Identifier: GPL-2.0+
#ifndef WSJTX_JS8WHITE_H
#define WSJTX_JS8WHITE_H

/* JS8 whitened LLRs ported from the JS8Call-improved
 * WhiteningProcessor. Per-tone and per-symbol noise
 * medians scale Gaussian tone scores into bit LLRs
 * through log-sum-exp differences; an optional
 * coherent blend mixes in pilot-derived numerators.
 * Inputs are the 58 data-symbol magnitudes with
 * Costas blocks removed and their winners. */

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WSJTX_JS8WHITE_NR 8
#define WSJTX_JS8WHITE_ND 58
#define WSJTX_JS8WHITE_N 174

/* Optional coherent blend input. Numerators carry
 * (A*projection - 0.5*A*A) per tone and symbol. */
typedef struct {
    float numerators[WSJTX_JS8WHITE_NR][WSJTX_JS8WHITE_ND];
    double amplitude;
    float alpha;
} wsjtx_js8white_blend_t;

/* Whiten one frame. llr0 carries the blended LLRs and
 * llr1 the noncoherent fallback; without a usable
 * blend both hold the same values. A NULL blend
 * disables blending. Nonpositive or non-finite
 * llr_scale falls back to 1. The JS8_DISABLE_WHITENING
 * environment variable forces unit variance. Reports
 * nonzero applied flags and the erasure count. */
void wsjtx_js8white_process(
    const float s1[WSJTX_JS8WHITE_NR][WSJTX_JS8WHITE_ND],
    const int winners[WSJTX_JS8WHITE_ND],
    float erasure_threshold,
    const wsjtx_js8white_blend_t *blend, float llr_scale,
    float llr0[WSJTX_JS8WHITE_N], float llr1[WSJTX_JS8WHITE_N],
    int *whitening_applied, int *erasure_applied,
    size_t *nerasures);

#ifdef __cplusplus
}
#endif
#endif
