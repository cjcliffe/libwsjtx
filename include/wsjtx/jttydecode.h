/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JTTYDECODE_H
#define WSJTX_JTTYDECODE_H

#include <wsjtx/complex.h>
#include <wsjtx/jttycode.h>
#include <wsjtx/jttyfec.h>

/** JTTY frame decode: the candidate decode tail
 *  from payload mixing through correlation,
 *  error control, unpack, and the re-encoded
 *  SNR. */

typedef struct wsjtx_jttydecode wsjtx_jttydecode_t;

/** Decoded frame. Tones and hard decisions
 *  cover the 46 info symbols; payload holds 34
 *  bits. All zero/blank when decode fails. */
typedef struct {
    char decoded[WSJTX_JTTY_MSG_LEN + 1];
    int trailing_sep;
    int is_last_frame;
    int tones[WSJTX_JTTY_INFO_BITS];
    int rx[WSJTX_JTTY_INFO_BITS];
    int payload[WSJTX_JTTY_PAYLOAD_BITS];
    int nsymerrs;
    float snrdb;
} wsjtx_jttyframe_t;

/** Allocate a decoder for nss samples per symbol
 *  and nchunk6 analytic samples. Returns NULL on
 *  failure. */
wsjtx_jttydecode_t *wsjtx_jttydecode_alloc(int nss,
    int nchunk6);

/** Release a decoder. NULL-safe. */
void wsjtx_jttydecode_free(wsjtx_jttydecode_t *d);

/** Decode one candidate from the analytic buffer.
 *  nsync, pt, pa, and gate_snrdb seed the gate
 *  results from the sync search. frame takes the
 *  decoded frame, zeroed on failure except snrdb,
 *  which keeps the gate value when the re-encoded
 *  estimate is undefined. A start before the
 *  buffer decodes nothing. Returns nonzero on
 *  success. */
int wsjtx_jttydecode_decode(wsjtx_jttydecode_t *d,
    wsjtx_jttycode_t *code, const wsjtx_complex_f *c0,
    float f1, float xdt, int nsync, float pt, float pa,
    float gate_snrdb, wsjtx_jttyframe_t *frame);

#endif
