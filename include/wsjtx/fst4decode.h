/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_FST4DECODE_H
#define WSJTX_FST4DECODE_H

#include <stdint.h>

/** FST4 hybrid BP/OSD decoder for the (240,101) LDPC
 *  code cascaded with CRC24, plus the SNR estimate.
 *  Mirrors decode240_101 plus osd240_101 and the SNR
 *  block. */

#define WSJTX_FST4DECODE_N 240
#define WSJTX_FST4DECODE_K 101
#define WSJTX_FST4DECODE_M 139

typedef struct wsjtx_fst4decode wsjtx_fst4decode_t;

struct wsjtx_fst4code;

/** Allocate a workspace. code borrows the channel codec
 *  for the OSD generator build and must outlive the
 *  workspace. Returns NULL on failure. */
wsjtx_fst4decode_t *wsjtx_fst4decode_alloc(
    struct wsjtx_fst4code *code);

/** Release a workspace. NULL-safe. */
void wsjtx_fst4decode_free(wsjtx_fst4decode_t *d);

/** Decode 240 LLRs (positive favors bit 1). keff selects
 *  the OSD generator rows (77 to 101); norder sets the
 *  OSD depth (0 to 6); other values return -1. maxosd
 *  below zero runs BP only, zero runs one OSD pass on
 *  the channel LLRs, and above zero runs up to three
 *  OSD passes on saved BP outputs. apmask marks pinned
 *  bits and may be NULL for none. On success message101
 *  holds the 101 message bits, cw the 240 codeword bits,
 *  nhard the hard error count, and dmin the flip
 *  distance. On failure cw holds the last candidate,
 *  nhard is -1, dmin keeps its entry value, and
 *  message101 holds the last OSD message (or its entry
 *  value when BP ran alone). Returns the decode type
 *  (0, 1, or more), or -1 on bad parameters. */
int wsjtx_fst4decode_decode(wsjtx_fst4decode_t *d,
    const float llr[240], int keff, int maxosd, int norder,
    const int8_t *apmask, int message101[101], int cw[240],
    int *nhard, float *dmin);

/** SNR estimate over NSYM tone powers with symbol k
 *  tone t at [k * 4 + t] and the decoded tones. base
 *  carries the finder noise baseline. Pure. */
void wsjtx_fst4decode_snr(int ntrperiod, int nsps,
    const float *s4, const int *itone, float base,
    float *xsnr, int *nsnr);

#endif
