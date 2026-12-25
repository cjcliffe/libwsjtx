/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JT65DECODE_H
#define WSJTX_JT65DECODE_H

#include <stdint.h>

/** JT65 message decode: symbol likelihoods, soft-decision
 *  Reed-Solomon decode, and message unpacking. Covers the
 *  single-signal path with a-priori and hinted passes. */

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
 *  trial. With no candidates param reports 32768 distances,
 *  -1 soft count, and zero ratio and quality; upstream
 *  converts the 0/0 ratio to an integer instead. */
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

#define WSJTX_JT65HINT_MAXCALLS 10000
#define WSJTX_JT65HINT_MAXMSG 20065

/** One parsed CALL3 entry: callsign and grid. Longer input
 *  truncates to 6 and 4 characters; shorter input pads. */
typedef struct {
    char call[7];
    char grid[5];
} wsjtx_jt65hint_call_t;

/** Hinted-decode outcome. ipk/ipk2 are 1-based bank rows,
 *  ipk2 0 when no runner-up; decoded is blank-padded. */
typedef struct {
    int nused;
    int ipk, ipk2;
    float u1, u2, bias, qual;
    char decoded[23];
} wsjtx_jt65hint_result_t;

/** Hinted decode over a message bank built from calls plus
 *  mycall/hiscall/hisgrid: matched filters on s3 with the
 *  mrs/mrs2 symbol ranks. Ports hint65; the bank persists
 *  in d for the getters below. Out-of-range ncalls clamps. */
void wsjtx_jt65decode_hint65(wsjtx_jt65decode_t *d,
    wsjtx_jt65code_t *code, const float *s3, const int *mrs,
    const int *mrs2, int nadd, int nflip, const char *mycall,
    const char *hiscall, const char *hisgrid,
    const wsjtx_jt65hint_call_t *calls, int ncalls,
    wsjtx_jt65hint_result_t *res);

/** Bank messages and channel symbols from the last hint65
 *  call, nused rows of 22+NUL chars and 63 symbols. */
const char (*wsjtx_jt65decode_hint_msgs(
    const wsjtx_jt65decode_t *d))[23];
const int8_t (*wsjtx_jt65decode_hint_syms(
    const wsjtx_jt65decode_t *d))[63];

/** Hinted-fallback options for decode65b. The bank inputs
 *  match hint65; NULL disables the fallback. */
typedef struct {
    int nhint;
    const char *mycall;
    const char *hiscall;
    const char *hisgrid;
    const wsjtx_jt65hint_call_t *calls;
    int ncalls;
} wsjtx_jt65hint_opts_t;

/** Decode with hinted fallback after soft-decision failure.
 *  nadd counts the spectra summed into s2. nft 2 marks a
 *  hinted decode. */
void wsjtx_jt65decode_decode65b_hint(wsjtx_jt65decode_t *d,
    wsjtx_jt65code_t *code, const float *s2,
    const wsjtx_jt65sync_pattern_t *pat, int nflip, int nadd,
    int ntrials, int naggressive,
    const wsjtx_jt65hint_opts_t *hint,
    wsjtx_jt65decode_result_t *res);

/** A-priori bank shape: seven message types by twelve
 *  packed symbols. */
#define WSJTX_JT65AP_NTYPES 7
#define WSJTX_JT65AP_NSYM 12

/** A-priori decode options. enable switches the bank and the
 *  QSO-progress passes on; nqsoprogress takes 0-5 for the QSO
 *  state. mycall and hiscall read to 12 characters, hisgrid
 *  to 6; the bank truncates calls to 6 and the grid to 4. */
typedef struct {
    int enable;
    int nqsoprogress;
    const char *mycall;
    const char *hiscall;
    const char *hisgrid;
} wsjtx_jt65ap_opts_t;

/** Decode with a-priori passes before the hinted fallback.
 *  Either options pointer may be NULL to skip that stage.
 *  An a-priori win reports nft 1 plus four times the
 *  one-based winning type. */
void wsjtx_jt65decode_decode65b_ap(wsjtx_jt65decode_t *d,
    wsjtx_jt65code_t *code, const float *s2,
    const wsjtx_jt65sync_pattern_t *pat, int nflip, int nadd,
    int ntrials, int naggressive,
    const wsjtx_jt65hint_opts_t *hint,
    const wsjtx_jt65ap_opts_t *ap,
    wsjtx_jt65decode_result_t *res);

/** A-priori bank from the last decode65b_ap call: seven rows
 *  of twelve packed symbols, negative for unknown. The bank
 *  rebuilds on every enabled call and persists otherwise. */
const int (*wsjtx_jt65decode_ap_bank(
    const wsjtx_jt65decode_t *d))[WSJTX_JT65AP_NSYM];

#endif
