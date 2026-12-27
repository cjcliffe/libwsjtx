/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_MSK144CODE_H
#define WSJTX_MSK144CODE_H

#include <wsjtx/jt77code.h>

/** MSK144 message encode: 77-bit pack, CRC13, (128,90)
 *  LDPC encode, sync interleave, tone map, and the
 *  short-message branch. Message packing rides on
 *  jt77code. */

/** MSK144 message, tone, codeword, and short counts. */
#define WSJTX_MSK144_MSG_LEN 37
#define WSJTX_MSK144_NSYM 144
#define WSJTX_MSK144_NSHORT 40
#define WSJTX_MSK144_NLDPC 128
#define WSJTX_MSK144_KLDPC 90

/** Encode workspace. Holds the parsed LDPC generator
 *  matrices. */
typedef struct wsjtx_msk144code wsjtx_msk144code_t;

/** Allocate a workspace. Returns NULL on failure. */
wsjtx_msk144code_t *wsjtx_msk144code_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_msk144code_free(wsjtx_msk144code_t *f);

/** Encode msg0 into 144 channel tones. code packs and
 *  unpacks the message. msgsent takes 38 chars, itone
 *  144 tones. Short messages fill 40 tones with -40 in
 *  itone[40] marking them; itype takes 7 then, -1 for a
 *  rejected short, else 1. Nonzero ichk stops after
 *  unpacking, leaving itone untouched, except that an
 *  ichk at or above 10000 selects a short-message
 *  payload directly. A leading '@' with a following
 *  number writes that number to itone[0], defaulting to
 *  1000, and leaves the rest untouched. */
void wsjtx_msk144code_genmsk(wsjtx_msk144code_t *f,
    wsjtx_jt77code_t *code, const char *msg0, int ichk,
    char *msgsent, int *itone, int *itype);

#endif
