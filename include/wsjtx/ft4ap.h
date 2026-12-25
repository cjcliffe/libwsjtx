/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#ifndef WSJTX_FT4AP_H
#define WSJTX_FT4AP_H

/** FT4 a-priori setup: builds the 174-bit AP vector and the
 *  28-bit mycall/hiscall snippets from the packed
 *  mycall/hiscall RR73 exchange. */

#include <wsjtx/ft4code.h>
#include <wsjtx/jt77code.h>

/** Fill apbits, apmy_ru, and aphis_fd. Calls are
 *  12-character space-padded fields. Outputs hold +1/-1
 *  with 99 marking unknowns. */
void wsjtx_ft4ap_encode(wsjtx_jt77code_t *jc, wsjtx_ft4code_t *fc,
    const char mycall12[12], const char hiscall12[12],
    int apbits[174], int apmy_ru[28], int aphis_fd[28]);

#endif
