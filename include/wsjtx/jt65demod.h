/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JT65DEMOD_H
#define WSJTX_JT65DEMOD_H

/** JT65 demodulator front end: filtering, decimation, AFC fit,
 *  frequency correction, and per-symbol spectra. */

#include <wsjtx/complex.h>

/** Big/small transform lengths and small-transform half length. */
#define WSJTX_JT65DEMOD_NFFT1 672000
#define WSJTX_JT65DEMOD_NFFT2 77175
#define WSJTX_JT65DEMOD_NH2 38587

/** Correlator lag range. */
#define WSJTX_JT65DEMOD_LAGMIN -112
#define WSJTX_JT65DEMOD_LAGMAX 258

/** Demodulator workspace. Holds filter state, transform plans,
 *  and scratch buffers. */
typedef struct wsjtx_jt65demod wsjtx_jt65demod_t;

/** Allocate a workspace. Returns NULL on failure. */
wsjtx_jt65demod_t *wsjtx_jt65demod_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_jt65demod_free(wsjtx_jt65demod_t *d);

/** Mix f0 to baseband, filter, and downsample to 1378.125 Hz.
 *  Needs npts samples and the flattening reference from the sync
 *  spectra. Nonzero newdat recomputes the input transform;
 *  repeat calls with new f0 reuse it. cx takes NFFT2 points.
 *  Returns the output count. */
int wsjtx_jt65demod_filbig(wsjtx_jt65demod_t *d, const float *dd,
    int npts, float f0, int newdat, const float *ref,
    wsjtx_complex_f *cx, float *sq0);

/** Low-pass filter and downsample by four. Pure. c2 takes
 *  n1/4 points. Returns the output count. */
int wsjtx_jt65demod_fil6521(const wsjtx_complex_f *c1, int n1,
    wsjtx_complex_f *c2);

/** Fit carrier offset, drift, and time offset. a takes five
 *  entries; mode65 selects the search span. */
void wsjtx_jt65demod_afc(wsjtx_jt65demod_t *d, const wsjtx_complex_f *cx,
    int npts, float fsample, int nflip, int mode65, float *a,
    float *ccfbest, float *dtbest);

/** Coherent-integration fit for one correction vector. Returns
 *  the negative peak correlation. Uses workspace scratch. */
float wsjtx_jt65demod_fchisq(wsjtx_jt65demod_t *d,
    const wsjtx_complex_f *cx, int npts, float fsample, int nflip,
    const float *a, float *ccfmax, float *dtmax);

/** Correlate symbol powers against the sync pattern. Pure. */
void wsjtx_jt65demod_ccf2(const float *ss, int nz, int nflip,
    float *ccfbest, float *xlagpk);

/** Apply AFC corrections in place. Pure. */
void wsjtx_jt65demod_twkfreq(wsjtx_complex_f *cx, int n5, const float *a);

/** Three-point 1-2-1 smooth in place. Pure. */
void wsjtx_jt65demod_smo121(float *x, int nz);

/** Per-symbol power spectra, 126 rows of 512 bins. Needs the
 *  corrected signal and the fitted time offset. */
void wsjtx_jt65demod_specgram(wsjtx_jt65demod_t *d,
    const wsjtx_complex_f *cx, int n5, float dtbest, float *s1);

/** Shorthand verdict from the baseband signal. cx needs 71424
 *  samples; mode65 (1, 2, 4) sets the tone spacing and ntol
 *  the search half-width in Hz. nspecial takes 2/3/4 for
 *  RO/RRR/73, else 0. xdf takes the lower tone offset.
 *  snrdb is left alone when xdf falls outside ntol. */
void wsjtx_jt65demod_sh65(wsjtx_jt65demod_t *d,
    const wsjtx_complex_f *cx, int n5, int mode65, int ntol,
    float *xdf, int *nspecial, float *snrdb);

#endif
