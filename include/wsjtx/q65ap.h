/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#ifndef WSJTX_Q65AP_H
#define WSJTX_Q65AP_H

/** Q65 a-priori tables: AP mask/symbol generation for the
 *  QSO-progress passes, and the list-decode codewords. Mirrors
 *  q65_ap across contest selections, and q65_set_list over
 *  the pack and encode stages. */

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

/** Contest history cap. */
#define WSJTX_Q65AP_MAXCALLERS 40

/** Contest history entry: NUL-terminated call and grid,
 *  decode time as unix seconds, and audio frequency. */
typedef struct {
    char call[7];
    char grid[5];
    long nsec;
    int nfreq;
} wsjtx_q65ap_caller_t;

/** AP masks for one decode pass. progress takes 0-5 for the
 *  QSO state, ipass 1-4 for the pass, ncontest the contest
 *  selection; nonzero lapcqonly forces the CQ type. apsym0
 *  takes the callsign symbols with values above 1 marking
 *  nonstandard calls, aph10 the hashed-call bits. apmask
 *  and apsymbols take the packed groups, MSB first. Returns
 *  the AP type, 0-6. Out-of-range inputs and AP bailouts
 *  zero both arrays; upstream leaves the mask stale on a
 *  bailout and reads an uninitialized hash on hound paths. */
int wsjtx_q65ap_masks(int progress, int ipass, int ncontest,
    int lapcqonly, const int apsym0[WSJTX_Q65AP_NAPSYM],
    const int aph10[10], int apmask[WSJTX_Q65AP_NPACK],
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

/** Contest list-decode codewords over the history entries.
 *  Mycall reads to 12 characters; hiscall and hisgrid join
 *  the list when the call is standard with a grid and not
 *  already listed. callers holds ncallers entries, clamped
 *  to MAXCALLERS; calls and grids read to 6 and 4
 *  characters. codewords takes MAXCW by CWLEN data symbols
 *  with column zero cleared. Returns 1 plus 5 per listed
 *  caller. The '@' frequency shorthand stays out; such
 *  input packs as a literal message. */
int wsjtx_q65ap_set_list2(wsjtx_jt77code_t *c, wsjtx_q65code_t *q,
    const char *mycall, const char *hiscall, const char *hisgrid,
    const wsjtx_q65ap_caller_t *callers, int ncallers,
    int codewords[WSJTX_Q65AP_MAXCW][WSJTX_Q65AP_CWLEN]);

#endif
