/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JT9CODE_H
#define WSJTX_JT9CODE_H

#include <stdint.h>
#include <wsjtx/jt65code.h>

/** JT9 message encode: 72-bit pack, tail extension, K=32
 *  convolutional encode, interleaving, bit packing, Gray
 *  map, and tone assembly. Message packing rides on
 *  jt65code. */

/** JT9 message, symbol, and bit counts. */
#define WSJTX_JT9_MSG_LEN 22
#define WSJTX_JT9_DAT_LEN 12
#define WSJTX_JT9_NSYM 85
#define WSJTX_JT9_NDATA 69
#define WSJTX_JT9_NBITS 206
#define WSJTX_JT9_NSOFT 207
#define WSJTX_JT9_NBYTES 13

/** Spread twelve packed words into thirteen bytes, zeroing
 *  the four tail bytes. dgen takes 12 words, data0 13
 *  bytes. */
void wsjtx_jt9code_entail(const int *dgen, int8_t *data0);

/** K=32 rate-1/2 convolutional encode. dat takes 13 bytes,
 *  symbol nsym bits as bytes. */
void wsjtx_jt9code_encode232(const int8_t *dat, int nsym,
    int8_t *symbol);

/** Bit-reversal interleave over 206 bits. ndir nonzero
 *  scrambles, zero unscrambles. ia and ib take 206 bytes
 *  each and must not overlap. */
void wsjtx_jt9code_interleave9(const int8_t *ia, int ndir,
    int8_t *ib);

/** Pack bits into words, m0 bits per word MSB first.
 *  dbits takes nsymd * m0 bytes, sym nsymd words. */
void wsjtx_jt9code_packbits(const int8_t *dbits, int nsymd,
    int m0, int *sym);

/** Unpack words into bits, m0 bits per word MSB first.
 *  sym takes nsymd words, dbits nsymd * m0 bytes. */
void wsjtx_jt9code_unpackbits(const int *sym, int nsymd,
    int m0, int8_t *dbits);

/** Encode msg0 into 85 channel tones. code packs and
 *  unpacks the message. msgsent takes 23 chars, itone 85
 *  tones. Nonzero ichk stops after unpacking, leaving
 *  itone untouched. A leading '@' with a following number
 *  writes that number to itone[0] and nothing else;
 *  anything else unparseable encodes as message text. */
void wsjtx_jt9code_gen9(wsjtx_jt65code_t *code, const char *msg0,
    int ichk, char *msgsent, int *itone, int *itype);

#endif
