/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JT9DECODE_H
#define WSJTX_JT9DECODE_H

#include <stdint.h>

#include <wsjtx/jt65code.h>

/** JT9 Fano decode: metric table, the K=32 sequential
 *  decoder, and the message unpack path. */

/** Decoder limits: channel bits and decoded bytes. */
#define WSJTX_JT9DECODE_MAXBITS 103
#define WSJTX_JT9DECODE_MAXBYTES 13

/** Decoder workspace. Holds the metric table and the
 *  threshold step. */
typedef struct wsjtx_jt9decode wsjtx_jt9decode_t;

/** Allocate a workspace. Returns NULL on failure. */
wsjtx_jt9decode_t *wsjtx_jt9decode_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_jt9decode_free(wsjtx_jt9decode_t *d);

/** Fano sequential decode of 2*nbits soft symbols into at
 *  most MAXBYTES bytes. nbits takes 1-MAXBITS; anything
 *  else zeroes the outputs and reports ierr -1. ncycles
 *  counts search steps, metric the final path metric. */
void wsjtx_jt9decode_fano232(wsjtx_jt9decode_t *d,
    const int8_t *sym, int nbits, int maxcycles, int8_t *dat,
    int *ncycles, int *metric, int *ierr);

/** Fano sequential decode with a caller-provided metric
 *  table and threshold step, for modes whose tables
 *  differ from the workspace one. mettab takes [256][2]
 *  indexed by symbol + 128. Otherwise identical to the
 *  workspace entry point. */
void wsjtx_jt9decode_fano232_table(const int mettab[256][2],
    int ndelta, const int8_t *sym, int nbits, int maxcycles,
    int8_t *dat, int *ncycles, int *metric, int *ierr);

/** Decode 206 soft symbols at the given limit. msg takes
 *  23 chars: blank-padded message plus NUL, all blanks on
 *  erasure. nlim takes the cycle count per channel bit. */
void wsjtx_jt9decode_jt9fano(wsjtx_jt9decode_t *d,
    wsjtx_jt65code_t *code, const int8_t *sym, int limit,
    int *nlim, char *msg);

#endif
