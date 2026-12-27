/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_MSK144DEMOD_H
#define WSJTX_MSK144DEMOD_H

#include <wsjtx/complex.h>
#include <wsjtx/jt77code.h>

/** MSK144 frame demodulator: carrier phase estimate,
 *  rotation, matched filter, sync-word gate, LLR
 *  assembly, belief-propagation decode, and message
 *  unpack. */

/** Frame length, soft symbols, LLRs, and message
 *  length. */
#define WSJTX_MSK144DEMOD_NSPM 864
#define WSJTX_MSK144DEMOD_NBITS 144
#define WSJTX_MSK144DEMOD_NLLR 128
#define WSJTX_MSK144DEMOD_MSG_LEN 37

/** Demodulator workspace. Holds the pulse shape, the
 *  sync-word waveform, and the decoder messages. */
typedef struct wsjtx_msk144demod wsjtx_msk144demod_t;

/** Allocate a workspace. Returns NULL on failure. */
wsjtx_msk144demod_t *wsjtx_msk144demod_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_msk144demod_free(wsjtx_msk144demod_t *d);

/** Demodulate one rotated frame. c takes 864 complex
 *  samples and is rotated in place; softbits takes
 *  144 soft symbols, unnormalized past a gate failure;
 *  msgreceived takes 38 bytes (37 plus NUL, blanks on
 *  failure); nsuccess takes 1 on decode. */
void wsjtx_msk144demod_demod(wsjtx_msk144demod_t *d,
    wsjtx_jt77code_t *code, wsjtx_complex_f *c,
    float *softbits, char *msgreceived, int *nsuccess);

#endif
