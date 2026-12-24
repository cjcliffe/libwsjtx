/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#ifndef WSJTX_Q65CODE_H
#define WSJTX_Q65CODE_H

/** Q65 channel coding: CRC, QRA encode, and tone assembly for
 *  packed 77-bit messages. */

typedef struct wsjtx_q65code wsjtx_q65code_t;

wsjtx_q65code_t *wsjtx_q65code_alloc(void);
void wsjtx_q65code_free(wsjtx_q65code_t *q);

/** Encode 77 packed bits into 85 channel tones (0 marks the 22
 *  sync positions, 1-64 carry data plus one). message receives
 *  the 15 6-bit symbols including the CRC pair, and codeword
 *  the 65 unpunctured symbols; both may be NULL. Input bits
 *  other than '1' read as zero. */
void wsjtx_q65code_encode(wsjtx_q65code_t *q, const char c77[77],
    int tones[85], int message[15], int codeword[65]);

#endif
