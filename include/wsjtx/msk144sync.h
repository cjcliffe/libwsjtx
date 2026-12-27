/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_MSK144SYNC_H
#define WSJTX_MSK144SYNC_H

#include <wsjtx/complex.h>

/** MSK144 sync: the analytic front end plus the
 *  frequency search, coherent average, sync
 *  correlation, peak pick, and acceptance gate. The
 *  equalizer stays out; the disk path runs it with
 *  zero coefficients, an exact identity. The frequency
 *  fan-out runs single-threaded in the same order. */

/** Analytic FFT length, input block length, and
 *  samples per frame. */
#define WSJTX_MSK144SYNC_NFFT 8192
#define WSJTX_MSK144SYNC_NBLOCK 7168
#define WSJTX_MSK144SYNC_NSPM 864

/** Sync workspace. Holds the FFT plan, the bandpass,
 *  and the search buffers. */
typedef struct wsjtx_msk144sync wsjtx_msk144sync_t;

/** Allocate a workspace. Returns NULL on failure. */
wsjtx_msk144sync_t *wsjtx_msk144sync_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_msk144sync_free(wsjtx_msk144sync_t *s);

/** Analytic signal of npts real samples (npts at most
 *  NFFT): scaled forward transform, raised-cosine
 *  bandpass around 1500 Hz, halved DC, negative
 *  frequencies zeroed, inverse transform. c takes
 *  NFFT complex samples. */
void wsjtx_msk144sync_analytic(wsjtx_msk144sync_t *s,
    const float *d, int npts, wsjtx_complex_f *c);

/** Sync search over nframes frames of complex data:
 *  per-frequency coherent average of the masked
 *  frames and sync correlation, stepping delf across
 *  fc plus or minus ntol. navmask takes nframes
 *  0/1 entries with at least one frame set. fest
 *  takes the best frequency; npklocs takes npeaks
 *  one-based peak sites; nsuccess takes 1 past the
 *  gate, else 0; xmax takes the best metric; c takes
 *  the 864 averaged complex samples at the best
 *  frequency, zeros when nothing qualifies. */
void wsjtx_msk144sync_search(wsjtx_msk144sync_t *s,
    const wsjtx_complex_f *cdat, int nframes, int ntol,
    float delf, const int *navmask, int npeaks, float fc,
    float *fest, int *npklocs, int *nsuccess, float *xmax,
    wsjtx_complex_f *c);

#endif
