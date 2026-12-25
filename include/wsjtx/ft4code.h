/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#ifndef WSJTX_FT4CODE_H
#define WSJTX_FT4CODE_H

/** FT4 channel coding: tone assembly for packed 77-bit
 *  messages over the shared LDPC(174,91) machinery. */

typedef struct wsjtx_ft4code wsjtx_ft4code_t;

wsjtx_ft4code_t *wsjtx_ft4code_alloc(void);
void wsjtx_ft4code_free(wsjtx_ft4code_t *f);

/** Encode 77 packed bits into 103 channel tones (0-3, with
 *  Costas sync in positions 1-4, 34-37, 67-70, and
 *  100-103). codeword receives the 174 LDPC bits (77
 *  message, 14 CRC, 83 parity) and may be NULL. Input
 *  bits other than '1' read as zero. */
void wsjtx_ft4code_encode(wsjtx_ft4code_t *f, const char c77[77],
    int tones[103], int codeword[174]);

/** Encode 77 unpacked, unscrambled message bits into 103
 *  channel tones. Input bits other than 1 read as zero. */
void wsjtx_ft4code_encode_bits(wsjtx_ft4code_t *f,
    const int message77[77], int tones[103]);

#endif
