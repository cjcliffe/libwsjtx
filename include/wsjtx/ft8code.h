/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#ifndef WSJTX_FT8CODE_H
#define WSJTX_FT8CODE_H

/** FT8 channel coding: CRC14, LDPC(174,91) encode, and tone
 *  assembly for packed 77-bit messages. */

typedef struct wsjtx_ft8code wsjtx_ft8code_t;

wsjtx_ft8code_t *wsjtx_ft8code_alloc(void);
void wsjtx_ft8code_free(wsjtx_ft8code_t *f);

/** Encode 77 packed bits into 79 channel tones (0-7, with the
 *  Costas sync in positions 1-7, 37-43, and 73-79). codeword
 *  receives the 174 LDPC bits (77 message, 14 CRC, 83 parity)
 *  and may be NULL. Input bits other than '1' read as zero. */
void wsjtx_ft8code_encode(wsjtx_ft8code_t *f, const char c77[77],
    int tones[79], int codeword[174]);

/** Encode 91 message bits into 174 LDPC bits without the
 *  CRC step; the caller supplies all 91 bits. Input bits
 *  other than 1 read as zero. */
void wsjtx_ft8code_encode_nocrc(wsjtx_ft8code_t *f,
    const int message91[91], int codeword[174]);

/** 14-bit CRC of 77 packed bits. Input bits other than '1'
 *  read as zero. */
int wsjtx_ft8code_crc14(wsjtx_ft8code_t *f, const char c77[77]);

/** Check a 91-bit message plus CRC14; returns nonzero when the
 *  CRC is consistent. */
int wsjtx_ft8code_check(wsjtx_ft8code_t *f,
    const int message91[91]);

#endif
