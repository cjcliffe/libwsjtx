/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_FST4AP_H
#define WSJTX_FST4AP_H

/** FST4 a-priori setup: builds the 77-bit whitened AP
 *  vector from the packed mycall/hiscall RR73 exchange,
 *  and applies the QSO-progress pin types to decode
 *  LLRs. Mirrors the fst4_decode first block and AP
 *  passes. */

#include <stdint.h>
#include <wsjtx/jt77code.h>

/** AP bit count. */
#define WSJTX_FST4AP_NAP 77

/** Fill apbits from the call pair. Calls are
 *  12-character space-padded fields, blanked from the
 *  first NUL. Outputs hold +1/-1 with 99 marking
 *  unknowns: index 0 when mycall is missing or
 *  nonstandard, index 29 when hiscall is. Sets the jc
 *  call context first, as the entry block does. */
void wsjtx_fst4ap_encode(wsjtx_jt77code_t *jc,
    const char mycall12[12], const char hiscall12[12],
    int apbits[WSJTX_FST4AP_NAP]);

/** AP pass count for a QSO progress state, 0-5.
 *  Out-of-range states yield 0. */
int wsjtx_fst4ap_npasses(int nqso);

/** AP type for pass ipass (1-based) of a QSO state;
 *  nonzero lapcqonly forces type 1. Out-of-range
 *  inputs yield 0. */
int wsjtx_fst4ap_iaptype(int nqso, int ipass,
    int lapcqonly);

/** Apply type iaptype pins at magnitude apmag to llr,
 *  setting apmask. Type 0 clears the mask and applies
 *  nothing. Returns 1 when pins were applied, 0 when a
 *  guard tripped (mycall marker for types 2+, hiscall
 *  marker for 3+) or the type is out of range; llr and
 *  apmask are untouched then. */
int wsjtx_fst4ap_apply(const int apbits[WSJTX_FST4AP_NAP],
    int iaptype, float apmag, float llr[240],
    int8_t apmask[240]);

#endif
