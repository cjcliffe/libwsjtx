/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JT4DECODE_H
#define WSJTX_JT4DECODE_H

#include <stdint.h>
#include <wsjtx/jt65code.h>

/** JT4 decode: the Fano path over normalized soft
 *  symbols, the deep correlative search over
 *  caller-provided candidates, and the width
 *  orchestration. */

/** Soft symbols per width, Fano channel bits, and the
 *  candidate cap. */
#define WSJTX_JT4DECODE_NSYM 207
#define WSJTX_JT4DECODE_NBITS 103
#define WSJTX_JT4DECODE_MAXCALLS 7000

/** Decoder workspace: the Fano metric table and the
 *  deep-search candidate cache. */
typedef struct wsjtx_jt4decode wsjtx_jt4decode_t;

/** Allocate a workspace. Returns NULL on failure. */
wsjtx_jt4decode_t *wsjtx_jt4decode_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_jt4decode_free(wsjtx_jt4decode_t *d);

/** Extract diagnostics: quantized symbols, the
 *  deinterleaved Fano input, decoded bytes, and the
 *  Fano cycle and metric counts. */
typedef struct {
    int8_t symq[207];
    int8_t unscr[206];
    int8_t data1[13];
    int ncycles, metric;
} wsjtx_jt4decode_info_t;

/** Fano decode of one soft-symbol row. code unpacks the
 *  message. decoded takes 23 chars, blank on failure;
 *  ncount takes 0 on success, -1 on failure. info takes
 *  diagnostics and may be NULL. */
void wsjtx_jt4decode_extract(wsjtx_jt4decode_t *d,
    wsjtx_jt65code_t *code, const float *sym0, char *decoded,
    int *ncount, wsjtx_jt4decode_info_t *info);

/** Deep-search diagnostics: the winning and
 *  runner-up correlations, the candidate count, the
 *  winning one-based index, and the input RMS. */
typedef struct {
    float p1, p2, rms;
    int ntot, ip1;
} wsjtx_jt4decode_deepinfo_t;

/** Deep correlative search of 206 soft symbols against
 *  the candidate list. call3 takes ncall3 CALL3-format
 *  lines; the cache rebuilds when the callsigns or the
 *  lines change. decoded takes 23 chars, qual the
 *  acceptance margin, 0 on rejection. info takes
 *  diagnostics and may be NULL. */
void wsjtx_jt4decode_deep(wsjtx_jt4decode_t *d,
    wsjtx_jt65code_t *code, const float *sym0, int neme,
    float flip, const char *mycall, const char *hiscall,
    const char *hisgrid, const char *const *call3, int ncall3,
    char *decoded, float *qual,
    wsjtx_jt4decode_deepinfo_t *info);

/** Decode one frame across widths. ndepth bit 32 enables
 *  the deep fallback. decoded and deepbest take 23
 *  chars each; nfano takes 1 on a Fano decode; qual
 *  takes the best deep margin; ich takes the one-based
 *  winning width, -1 when nothing decodes. rsymbol
 *  takes NSYM by 7 symbol-major floats and is zeroed
 *  on entry. */
void wsjtx_jt4decode_decode(wsjtx_jt4decode_t *d,
    wsjtx_jt65code_t *code, const float *dat, int npts,
    float dtx, int nfqso, float flip, int mode4, int ndepth,
    int neme, int minw, const char *mycall,
    const char *hiscall, const char *hisgrid,
    const char *const *call3, int ncall3, char *decoded,
    int *nfano, char *deepbest, float *qual, int *ich,
    float *rsymbol);

#endif
