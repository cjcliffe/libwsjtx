/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_FT8AP_H
#define WSJTX_FT8AP_H

/** FT8 a-priori setup: builds the AP masks for the
 *  mycall/hiscall RRR exchange from the hashed hiscall
 *  and the packed dummy message. */

#include <wsjtx/jt77code.h>

/** Fill the 58 a-priori symbols and 10 hashed-call bits.
 *  Calls are 12-character space-padded fields. apsym and
 *  aph10 hold +1/-1 with 99 marking unknowns. */
void wsjtx_ft8ap_encode(wsjtx_jt77code_t *jc, const char mycall12[12],
    const char hiscall12[12], int ncontest, int apsym[58],
    int aph10[10]);

#endif
