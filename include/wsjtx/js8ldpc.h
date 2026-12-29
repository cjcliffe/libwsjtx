/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JS8LDPC_H
#define WSJTX_JS8LDPC_H

/** JS8 LDPC(174,87) decoders: log-domain belief
 *  propagation with an ordered-statistics fallback.
 *  Mirrors bpdecode174 and osd174. */

#define WSJTX_JS8LDPC_N 174
#define WSJTX_JS8LDPC_K 87

/** Run belief propagation over at most maxiter
 *  iterations (negative runs none and fails).
 *  Positive LLRs favor bit 1. Sets decoded to the
 *  87 message bits and cw to the 174-bit codeword
 *  in received order on success; nhard counts hard
 *  errors against the input. Returns iterations
 *  used, with nhard -1 on failure. */
int wsjtx_js8ldpc_bp(const float llr[174], int maxiter,
    int decoded[87], int cw[174], int *nhard);

/** Run ordered-statistics decoding at depth ndeep
 *  (clamped to 0-5). Sets decoded and cw as above
 *  with dmin the winning distance. Returns the
 *  hard error count, or -1 on allocation
 *  failure. */
int wsjtx_js8ldpc_osd(const float llr[174], int ndeep,
    int decoded[87], int cw[174], float *dmin);

#endif
