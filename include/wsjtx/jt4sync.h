/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JT4SYNC_H
#define WSJTX_JT4SYNC_H

#include <stdint.h>

/** JT4 sync search: 12 kHz to 11025 Hz resample, the
 *  decimating lowpass, half-symbol spectra, and the
 *  sync-vector correlation with time, frequency, width,
 *  and SNR estimates. */

/** Resample and lowpass lengths, spectrum bins, step
 *  cap, sync length, and correlation lag bounds. */
#define WSJTX_JT4SYNC_NFFT1 768000
#define WSJTX_JT4SYNC_NFFT2 705600
#define WSJTX_JT4SYNC_NFFT3 352800
#define WSJTX_JT4SYNC_NFFT 2520
#define WSJTX_JT4SYNC_NH 1260
#define WSJTX_JT4SYNC_NSMAX 525
#define WSJTX_JT4SYNC_NSYM 207
#define WSJTX_JT4SYNC_LAG1 -5
#define WSJTX_JT4SYNC_LAG2 59
#define WSJTX_JT4SYNC_NCCF 65

/** Opaque sync context: FFT plans and work buffers. */
typedef struct wsjtx_jt4sync wsjtx_jt4sync_t;

/** Allocate a sync context. Returns NULL on failure. */
wsjtx_jt4sync_t *wsjtx_jt4sync_alloc(void);

/** Release a sync context. NULL-safe. */
void wsjtx_jt4sync_free(wsjtx_jt4sync_t *s);

/** Resample npts int16 samples at 12 kHz to 11025 Hz.
 *  dd holds 661500 floats. Returns the output count. */
int wsjtx_jt4sync_resample(wsjtx_jt4sync_t *s, const int16_t *d2,
    int npts, float *dd);

/** Lowpass and decimate jz samples at 11025 Hz to half
 *  rate. dat holds (jz + 1) / 2 floats. Returns the
 *  output count. */
int wsjtx_jt4sync_lowpass(wsjtx_jt4sync_t *s, const float *dd,
    int jz, float *dat);

/** Half-symbol power spectra from jz half-rate samples.
 *  s2 holds NH by NSMAX bin-major floats; only the
 *  returned rows are written. Returns the step count. */
int wsjtx_jt4sync_spectra(wsjtx_jt4sync_t *s, const float *dat,
    int jz, float *s2);

/** Sync search over nsteps spectra rows. s2 holds NH by
 *  nsteps bin-major floats. mode4 is 1, 2, 4, 9, 18,
 *  36, or 72; minwidth is 1-7. ccfred takes NH bins and
 *  ccfblue the NCCF lags from LAG1; either may be NULL.
 *  snrx is NaN for mode4 1, matching upstream. */
void wsjtx_jt4sync_search(wsjtx_jt4sync_t *s, const float *s2,
    int nsteps, int ntol, int nfqso, int mode4, int minwidth,
    float *dtx, float *dfx, float *snrx, float *snrsync,
    float *flip, float *width, float *ccfred, float *ccfblue);

#endif
