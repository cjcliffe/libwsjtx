/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_FST4WDECODE_H
#define WSJTX_FST4WDECODE_H

/** FST4 weak-signal (240,74) hybrid BP/OSD decoder with
 *  the cascaded-CRC fast ordered-statistics search.
 *  Mirrors decode240_74 plus fastosd240_74. The OSD row
 *  temp takes N entries; upstream sizes it by an
 *  uninitialized variable. */

#include <wsjtx/fst4code.h>

#define WSJTX_FST4WDECODE_N 240
#define WSJTX_FST4WDECODE_K 74
#define WSJTX_FST4WDECODE_M 166

typedef struct wsjtx_fst4wdecode wsjtx_fst4wdecode_t;

/** Allocate a decoder borrowing the codec for generator
 *  builds. NULL code or allocation failure yields NULL. */
wsjtx_fst4wdecode_t *wsjtx_fst4wdecode_alloc(
    wsjtx_fst4code_t *code);

/** Release a decoder. NULL-safe. */
void wsjtx_fst4wdecode_free(wsjtx_fst4wdecode_t *d);

/** Decode 240 LLRs into 74 message bits plus the 240-bit
 *  codeword, reporting the winning pass, hard errors,
 *  and distance. keff selects the cascaded length in
 *  50-74; maxosd counts OSD calls on saved BP outputs
 *  (0 runs one on the channel LLRs, negative runs BP
 *  only); norder caps the search depth in 0-4. There
 *  is no mask argument: the fast search ignores the
 *  upstream one, and callers pass zeros. Returns the
 *  ntype pass (0 none) or -1 on bad keff/norder. */
int wsjtx_fst4wdecode_decode(wsjtx_fst4wdecode_t *d,
    const float llr[WSJTX_FST4WDECODE_N], int keff,
    int maxosd, int norder,
    int message74[WSJTX_FST4WDECODE_K],
    int cw[WSJTX_FST4WDECODE_N], int *nhard, float *dmin);

#endif
