/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#ifndef WSJTX_Q65AP_H
#define WSJTX_Q65AP_H

/** Q65 a-priori tables: AP mask/symbol generation for the
 *  QSO-progress passes, and the list-decode codewords. Mirrors
 *  q65_ap with the contest selection pinned off, and
 *  q65_set_list over the pack and encode stages. */

#include <wsjtx/jt77code.h>
#include <wsjtx/q65code.h>

/** Callsign symbol count, 78-bit field width, and packed
 *  6-bit group count. */
#define WSJTX_Q65AP_NAPSYM 58
#define WSJTX_Q65AP_NAP 78
#define WSJTX_Q65AP_NPACK 13

/** Codeword list length and codeword symbol count. */
#define WSJTX_Q65AP_MAXCW 206
#define WSJTX_Q65AP_CWLEN 63

/** AP masks for one decode pass. progress takes 0-5 for the
 *  QSO state, ipass 1-4 for the pass; nonzero lapcqonly
 *  forces the CQ type. apsym0 takes the callsign symbols
 *  with values above 1 marking nonstandard calls. apmask
 *  and apsymbols take the packed groups, MSB first. Returns
 *  the AP type, 0-6. Out-of-range inputs and AP bailouts
 *  zero both arrays; upstream leaves the mask stale on a
 *  bailout. */
int wsjtx_q65ap_masks(int progress, int ipass, int lapcqonly,
    const int apsym0[WSJTX_Q65AP_NAPSYM],
    int apmask[WSJTX_Q65AP_NPACK],
    int apsymbols[WSJTX_Q65AP_NPACK]);

/** List-decode codewords for the call pair. Calls are
 *  NUL-terminated, read to 12 characters; the grid reads to
 *  6. codewords takes MAXCW by CWLEN data symbols, 0-63.
 *  Returns the list length, 206, or 0 for a blank hiscall.
 *  Calls trimming under 2 characters count as nonstandard;
 *  upstream leaves its scan index undefined there. The '@'
 *  frequency shorthand stays out; such input packs as a
 *  literal message. */
int wsjtx_q65ap_set_list(wsjtx_jt77code_t *c, wsjtx_q65code_t *q,
    const char *mycall, const char *hiscall, const char *hisgrid,
    int codewords[WSJTX_Q65AP_MAXCW][WSJTX_Q65AP_CWLEN]);

#endif
