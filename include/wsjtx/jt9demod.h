/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JT9DEMOD_H
#define WSJTX_JT9DEMOD_H

/** JT9 demodulator front end: downsampling, time sync, AFC fit,
 *  frequency correction, and soft symbols. */

#include <stdint.h>

#include <wsjtx/complex.h>

/** Big/small transform lengths and downsampled block sizes. */
#define WSJTX_JT9DEMOD_NFFT1 653184
#define WSJTX_JT9DEMOD_NFFT2 1512
#define WSJTX_JT9DEMOD_NZ2 1512
#define WSJTX_JT9DEMOD_NZ3 1360

/** Soft symbols written per candidate. */
#define WSJTX_JT9DEMOD_NSOFT 206

/** Demodulator workspace. Holds transform plans, the cached
 *  input spectrum, and scratch buffers. */
typedef struct wsjtx_jt9demod wsjtx_jt9demod_t;

/** Allocate a workspace. Returns NULL on failure. */
wsjtx_jt9demod_t *wsjtx_jt9demod_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_jt9demod_free(wsjtx_jt9demod_t *d);

/** Mix fpk to baseband and downsample to nspsd samples per
 *  symbol. id2 takes 8*npts8 int16 samples; c2 takes NZ2
 *  points. Nonzero *newdat recomputes the input transform
 *  and clears it; repeat calls with new fpk reuse it. */
void wsjtx_jt9demod_downsam(wsjtx_jt9demod_t *d,
    const int16_t *id2, int npts8, int nsps8, int *newdat,
    int nspsd, float fpk, wsjtx_complex_f *c2);

/** Find the time offset and trim to NZ3 samples. c2 takes
 *  NZ2 points, c3 takes NZ3. Returns 0, or -1 for an
 *  unknown nsps8. */
int wsjtx_jt9demod_peakdt(const wsjtx_complex_f *c2, int nsps8,
    int nspsd, wsjtx_complex_f *c3, float *xdt);

/** Fit carrier offset, drift, and extra time shift. c3 is
 *  updated in place; a takes three entries. */
void wsjtx_jt9demod_afc(wsjtx_jt9demod_t *d, wsjtx_complex_f *c3,
    int npts, float fsample, float *a, float *syncpk);

/** Negative sync power for one correction vector. Pure
 *  apart from the workspace correction cache. */
float wsjtx_jt9demod_fchisq(wsjtx_jt9demod_t *d,
    const wsjtx_complex_f *c3, int npts, float fsample,
    const float *a);

/** Apply frequency corrections. c3 and c4 may alias. Pure. */
void wsjtx_jt9demod_twkfreq(const wsjtx_complex_f *c3,
    wsjtx_complex_f *c4, int npts, float fsample,
    const float *a);

/** Sync search lags for a downsampled symbol length.
 *  Returns 0, or -1 for an unknown nsps8. Pure. */
int wsjtx_jt9demod_getlags(int nsps8, int *lag0, int *lag1,
    int *lag2);

/** Soft symbols from the corrected signal. c5 is shifted in
 *  place across tones; scr takes 207 entries. */
void wsjtx_jt9demod_symspec(wsjtx_complex_f *c5, int nz3,
    int nsps8, int nspsd, float fsample, float freq,
    float drift, float *snrdb, float *schk, int8_t *scr);

/** Full front end for one candidate frequency. sym takes
 *  NSOFT entries. Returns 0, or -1 for an unknown nsps8. */
int wsjtx_jt9demod_softsym(wsjtx_jt9demod_t *d,
    const int16_t *id2, int npts8, int nsps8, int *newdat,
    float fpk, float *syncpk, float *snrdb, float *xdt,
    float *freq, float *drift, float *a3, float *schk,
    int8_t *sym);

#endif
