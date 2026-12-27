/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_WSPRSYNC_H
#define WSJTX_WSPRSYNC_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** WSPR sync search: input conditioning, windowed spectra,
 *  noise estimate, candidate picking, and coarse
 *  shift/frequency/drift search. WSPR-2 sizes. */

/** 12 kHz capture samples in, 375 Hz complex samples out,
 *  spectra rows, candidates, and smoothed bins. */
#define WSJTX_WSPR_WAVN 1368000
#define WSJTX_WSPR_WAVN15 10944000
#define WSJTX_WSPR_NFFT2 46080
#define WSJTX_WSPR_NFFTS 359
#define WSJTX_WSPR_NCAND 200
#define WSJTX_WSPR_SMSPEC 411

/** Sync candidate: frequency, SNR, shift, drift, sync. */
typedef struct {
    float freq;
    float snr;
    int shift;
    float drift;
    float sync;
} wsjtx_wsprsync_cand_t;

/** Candidate search options: frequency range, drift
 *  search half-width, nonzero more for the dense
 *  peak list, and nonzero wspr15 for the 15-minute
 *  SNR scaling. */
typedef struct {
    float fmin;
    float fmax;
    int maxdrift;
    int more;
    int wspr15;
} wsjtx_wsprsync_opts_t;

/** Opaque sync workspace. */
typedef struct wsjtx_wsprsync wsjtx_wsprsync_t;

/** Allocate a workspace. Returns NULL on failure. */
wsjtx_wsprsync_t *wsjtx_wsprsync_alloc(void);

/** Allocate a 15-minute workspace: conditioning spans
 *  WSJTX_WSPR_WAVN15 samples. Returns NULL on
 *  failure. */
wsjtx_wsprsync_t *wsjtx_wsprsync_alloc15(void);

/** Release a workspace. NULL-safe. */
void wsjtx_wsprsync_free(wsjtx_wsprsync_t *s);

/** Condition a 12 kHz capture into 375 Hz complex
 *  samples. pcm holds WSJTX_WSPR_WAVN samples; idat
 *  and qdat take WSJTX_WSPR_NFFT2 each. Returns the
 *  output count, 0 on a workspace mismatch. */
int wsjtx_wsprsync_condition(wsjtx_wsprsync_t *s,
    const int16_t *pcm, float *idat, float *qdat);

/** Condition a 12 kHz 15-minute capture. Needs a
 *  15-minute workspace; pcm holds WSJTX_WSPR_WAVN15
 *  samples. Returns the output count, 0 on a
 *  workspace mismatch. */
int wsjtx_wsprsync_condition15(wsjtx_wsprsync_t *s,
    const int16_t *pcm, float *idat, float *qdat);

/** Windowed spectra over complex input. Returns the
 *  row count. */
int wsjtx_wsprsync_spectra(wsjtx_wsprsync_t *s,
    const float *idat, const float *qdat, int npoints);

/** Row count from the last spectra call. */
int wsjtx_wsprsync_nffts(const wsjtx_wsprsync_t *s);

/** Average spectrum, 512 bins, from the last spectra
 *  call. */
const float *wsjtx_wsprsync_psavg(const wsjtx_wsprsync_t *s);

/** Pick and refine candidates. Needs spectra. Writes
 *  at most maxcand rows and returns the count. */
int wsjtx_wsprsync_candidates(wsjtx_wsprsync_t *s,
    const wsjtx_wsprsync_opts_t *opts,
    wsjtx_wsprsync_cand_t *cands, int maxcand);

/** Smoothed spectrum, 411 bins, from the last
 *  candidates call. */
const float *wsjtx_wsprsync_smspec(const wsjtx_wsprsync_t *s);

/** Noise level from the last candidates call. */
float wsjtx_wsprsync_noise(const wsjtx_wsprsync_t *s);

/** Pre-coarse peak count from the last candidates
 *  call. */
int wsjtx_wsprsync_npeak(const wsjtx_wsprsync_t *s);

/** Pre-coarse peak i: frequency and SNR. */
void wsjtx_wsprsync_peak(const wsjtx_wsprsync_t *s, int i,
    float *freq, float *snr);

#ifdef __cplusplus
}
#endif

#endif
