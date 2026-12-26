/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JT9SYNC_H
#define WSJTX_JT9SYNC_H

#include <stdint.h>

/** JT9 sync search: half-symbol spectra and the dual-metric
 *  sync correlation with candidate peaks. */

/** FFT length, spectrum bins, half-symbol rows, JT9-1 row
 *  cap, and sync symbol count. */
#define WSJTX_JT9SYNC_NFFT 16384
#define WSJTX_JT9SYNC_NSMAX 6827
#define WSJTX_JT9SYNC_NHSYM 184
#define WSJTX_JT9SYNC_NHSYM1 181
#define WSJTX_JT9SYNC_NSYNC 16

/** Opaque sync context: FFT plan, window, work buffers. */
typedef struct wsjtx_jt9sync wsjtx_jt9sync_t;

/** Allocate a sync context. Returns NULL on failure. */
wsjtx_jt9sync_t *wsjtx_jt9sync_alloc(void);

/** Release a sync context. NULL-safe. */
void wsjtx_jt9sync_free(wsjtx_jt9sync_t *s);

/** Half-symbol spectra from 12 kHz int16 input. nsps is
 *  samples per symbol; nonzero lowside applies the Nuttal
 *  window. ss is caller-provided NHSYM by NSMAX
 *  row-major; only the returned rows are written. Returns
 *  the half-symbol count. */
int wsjtx_jt9sync_spectra(wsjtx_jt9sync_t *s, const int16_t *id2,
    int npts, int nsps, int lowside, float *ss);

/** Sync correlation over nzhsym spectra rows. ia and ib
 *  are one-based bin bounds; ccfred and red2 take NSMAX
 *  entries; ipkbest takes the one-based peak bin. ss is
 *  row-major with NSMAX columns. */
void wsjtx_jt9sync_search(const float *ss, int nzhsym,
    int lag1, int lag2, int ia, int ib, float *ccfred,
    float *red2, int *ipkbest);

#endif
