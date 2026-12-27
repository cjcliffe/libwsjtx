/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JT4DEMOD_H
#define WSJTX_JT4DEMOD_H

/** JT4 coherent demodulator: per-width mixing against the
 *  sync-weighted tone pairs into soft symbols. */

/** Soft symbols written per width. */
#define WSJTX_JT4DEMOD_NSYM 207

/** Demodulate one width. dat takes npts half-rate
 *  samples; dtx, nfqso, and flip come from sync; mode4
 *  is 1, 2, 4, 9, 18, 36, or 72; ich is one-based,
 *  1-7. sym takes NSYM entries. Pure. */
void wsjtx_jt4demod_demod(const float *dat, int npts,
    float dtx, int nfqso, float flip, int mode4, int ich,
    float *sym);

#endif
