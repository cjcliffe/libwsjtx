/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JT4CODE_H
#define WSJTX_JT4CODE_H

#include <wsjtx/jt65code.h>

/** JT4 message encode: 72-bit pack, tail extension, K=32
 *  convolutional encode, interleaving, and tone assembly
 *  with the sync vector. Message packing rides on
 *  jt65code; the tail, convolutional encode, and
 *  interleave ride on jt9code. */

/** JT4 message, symbol, and bit counts. */
#define WSJTX_JT4_MSG_LEN 22
#define WSJTX_JT4_DAT_LEN 12
#define WSJTX_JT4_NSYM 206
#define WSJTX_JT4_NBITS 206
#define WSJTX_JT4_NBYTES 13

/** Sync vector for tone assembly, 207 entries. */
extern const int wsjtx_jt4code_npr[207];

/** Fano metric table from raw samples with the JT4 tail
 *  rule. mettab takes [256][2] indexed by sample + 128;
 *  ndelta takes the threshold step. */
void wsjtx_jt4code_getmet(int mettab[256][2], int *ndelta);

/** Encode a 22-char message image to 206 convolutional
 *  bits: check, pack, tail extension, convolutional
 *  encode, and interleave. code packs the message.
 *  ncode takes 206 bits as ints. */
void wsjtx_jt4code_encode4(wsjtx_jt65code_t *code,
    const char *message, int *ncode);

/** Encode msg0 into 206 channel tones. code packs and
 *  unpacks the message. msgsent takes 23 chars, itone
 *  206 tones. Nonzero ichk stops after unpacking,
 *  leaving itone untouched. A leading '@' with a
 *  following number writes that number to itone[0] and
 *  zeroes the type; anything else unparseable encodes
 *  as message text. */
void wsjtx_jt4code_gen4(wsjtx_jt65code_t *code, const char *msg0,
    int ichk, char *msgsent, int *itone, int *itype);

#endif
