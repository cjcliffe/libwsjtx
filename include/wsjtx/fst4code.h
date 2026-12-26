/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_FST4CODE_H
#define WSJTX_FST4CODE_H

#include <stdint.h>

/** FST4 channel encoding: CRC, LDPC, Gray mapping, and
 *  the sync/data frame. Message packing rides on
 *  `jt77code`. */

/** Frame sizes: symbols, codeword bits, and message
 *  bits with CRC for each mode. */
#define WSJTX_FST4_NSYM 160
#define WSJTX_FST4_NCODE 240
#define WSJTX_FST4_NMSG101 101
#define WSJTX_FST4_NMSG74 74

/** Encode workspace. Holds the parsed LDPC generator
 *  matrices. */
typedef struct wsjtx_fst4code wsjtx_fst4code_t;

/** Allocate a workspace. Returns NULL on failure. */
wsjtx_fst4code_t *wsjtx_fst4code_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_fst4code_free(wsjtx_fst4code_t *f);

/** Encode packed message chars into channel tones. c77
 *  takes the 77 pack chars with the pack type in i3/n3;
 *  tones takes NSYM entries 0-3, codeword the NCODE
 *  coded bits, and msgbits the CRC-covered bits (101
 *  message entries or 74 weak-signal entries).
 *  iwspr reports the weak-signal path. Pure apart from
 *  the workspace matrices. */
void wsjtx_fst4code_encode(wsjtx_fst4code_t *f, const char *c77,
    int i3, int n3, int *tones, int *codeword, int8_t *msgbits,
    int *iwspr);

/** Map decoded message bits back to channel tones.
 *  msgbits takes 101 entries, or 74 with iwspr set;
 *  tones takes NSYM entries. Pure apart from the
 *  workspace matrices. */
void wsjtx_fst4code_tones(wsjtx_fst4code_t *f,
    const int8_t *msgbits, int iwspr, int *tones);

/** CRC24 residual over len message bits. Zero means the
 *  check passes. Pure. */
int wsjtx_fst4code_crc24(const int8_t *msgbits, int len);

/** Raw LDPC encode: msgbits (101 entries, or 74 with
 *  iwspr set) into the 240-bit codeword. Pure apart
 *  from the workspace matrices. */
void wsjtx_fst4code_encode_bits(wsjtx_fst4code_t *f,
    const int8_t *msgbits, int iwspr, int *codeword);

/** Unwhiten decoded message bits into 77 pack chars, no
 *  terminator. Pure. */
void wsjtx_fst4code_unwhiten(const int *message101,
    char c77[77]);

/** Whiten len 0/1 bits against the rvec window at off
 *  into +/-1 symbols. off+len must not exceed 77. Pure. */
void wsjtx_fst4code_whiten(const int *bits, int off, int len,
    int *pm);

#endif
