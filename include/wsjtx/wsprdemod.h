/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_WSPRDEMOD_H
#define WSJTX_WSPRDEMOD_H

#ifdef __cplusplus
extern "C" {
#endif

/** WSPR demodulation: estimate refinement and
 *  noncoherent sequence detection. */

/** Refine frequency, shift, drift, and sync in place
 *  through coarse and fine lag and frequency passes.
 *  ipass below 2 also probes drift; outputs update
 *  only past the sync gate. */
void wsjtx_wsprdemod_refine(const float *id, const float *qd,
    long np, float *f, int *shift, float *drift,
    float *sync, int ipass);

/** Detect soft symbols at the given estimates.
 *  blocksize is 1, 2, or 3 with bitmetric 0, or 1
 *  with bitmetric 1. symbols takes 162 entries. */
void wsjtx_wsprdemod_detect(const float *id, const float *qd,
    long np, unsigned char *symbols, float f, int shift,
    float drift, int symfac, int blocksize, int bitmetric);

/** RMS of soft symbols about 128; plausible decodes
 *  clear the caller threshold. */
float wsjtx_wsprdemod_rms(const unsigned char *symbols);

#ifdef __cplusplus
}
#endif

#endif
