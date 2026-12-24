/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JT65DECODE_H
#define WSJTX_JT65DECODE_H

/** JT65 message decode: symbol likelihoods, soft-decision
 *  Reed-Solomon decode, and message unpacking. First cut covers
 *  the unhinted single-signal path; a-priori and hinted passes
 *  stay out. */

#include <wsjtx/jt65code.h>
#include <wsjtx/jt65sync.h>

/** Symbol tones per data symbol and data symbols per frame. */
#define WSJTX_JT65DECODE_NTONES 64
#define WSJTX_JT65DECODE_NSYM 63

/** Decoder workspace. Holds the soft-decision RS codec. */
typedef struct wsjtx_jt65decode wsjtx_jt65decode_t;

/** Allocate a workspace. Returns NULL on failure. */
wsjtx_jt65decode_t *wsjtx_jt65decode_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_jt65decode_free(wsjtx_jt65decode_t *d);

/** Soft-demodulate 63 rows of 64 tone powers into most and
 *  second-most reliable symbols with scaled probabilities. Pure. */
void wsjtx_jt65decode_demod64a(const float *s3, int *mrsym, int *mrprob,
    int *mr2sym, int *mr2prob, int *ntest, int *nlow);

/** Histogram peak of 63 symbols. Sets the count and the
 *  one-based peak tone. Pure. */
void wsjtx_jt65decode_chkhist(const int *mrsym, int *nmax, int *ipk);

/** Soft-decision Reed-Solomon decode. s3a holds the normalized
 *  symbol spectra, 63 rows of 64, for candidate scoring. ap
 *  takes 12 mask symbols, negative for absent. correct takes 63
 *  codeword symbols, param nine diagnostics, ntry the winning
 *  trial. */
void wsjtx_jt65decode_ftrsd(wsjtx_jt65decode_t *d, const int *mrsym,
    const int *mrprob, const int *mr2sym, const int *mr2prob,
    const float *s3a, const int *ap, int ntrials, int *correct,
    int *param, int *ntry);

/** Full decode result: flag, quality, birdie count, RS
 *  diagnostics, channel symbols, normalized spectra, and the
 *  22-character message plus NUL. */
typedef struct {
    int nft;
    float qual;
    int nhist;
    int param[9];
    int chansym[63];
    float s3a[64 * 63];
    char decoded[23];
} wsjtx_jt65decode_result_t;

/** Decode 126 rows of 66 tone powers. */
void wsjtx_jt65decode_decode65b(wsjtx_jt65decode_t *d,
    wsjtx_jt65code_t *code, const float *s2,
    const wsjtx_jt65sync_pattern_t *pat, int nflip, int ntrials,
    int naggressive, wsjtx_jt65decode_result_t *res);

#endif
