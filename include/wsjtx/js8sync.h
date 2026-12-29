/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JS8SYNC_H
#define WSJTX_JS8SYNC_H

#include <stdint.h>

/** JS8 sync search: symbol spectra, Costas energy-ratio
 *  correlation, and candidate picking for submodes A, B,
 *  C, E, and I. Mirrors syncjs8 plus the baselinejs8
 *  helper. */

#define WSJTX_JS8SYNC_MAXCAND 300

/** Sync candidate: frequency in Hz, time offset in seconds,
 *  and sync metric. */
typedef struct {
    float freq;
    float xdt;
    float sync;
} wsjtx_js8sync_cand_t;

typedef struct wsjtx_js8sync wsjtx_js8sync_t;

wsjtx_js8sync_t *wsjtx_js8sync_alloc(void);
void wsjtx_js8sync_free(wsjtx_js8sync_t *s);

/** Set the submode (0, 1, 2, 4, or 8), the search band in
 *  Hz, the sync threshold, and the QSO frequency. Sizes
 *  the spectra and sync surface. Needs nfa < nfb; bands
 *  past the sampled range search nothing. Returns 0 on
 *  success, -1 on a bad submode or band or on allocation
 *  failure. */
int wsjtx_js8sync_setup(wsjtx_js8sync_t *s, int nsubmode,
    int nfa, int nfb, float syncmin, int nfqso);

/** Symbol spectra over ntxdur seconds plus the noise
 *  baseline in dB. Needs setup. */
void wsjtx_js8sync_symspec(wsjtx_js8sync_t *s,
    const int16_t *iwave);

/** Float-input spectra for subtracted buffers. Needs
 *  setup. Matches symspec when dd holds whole samples. */
void wsjtx_js8sync_symspec_f(wsjtx_js8sync_t *s,
    const float *dd);

/** Correlate the Costas sync symbols and pick candidates.
 *  Needs spectra from symspec. Rescales the spectra by
 *  20 over their peak, as upstream. */
void wsjtx_js8sync_search(wsjtx_js8sync_t *s);

/** Geometry from setup. */
int wsjtx_js8sync_nmax(const wsjtx_js8sync_t *s);
int wsjtx_js8sync_nh1(const wsjtx_js8sync_t *s);
int wsjtx_js8sync_nhsym(const wsjtx_js8sync_t *s);
int wsjtx_js8sync_jz(const wsjtx_js8sync_t *s);

/** Candidate count and list. */
int wsjtx_js8sync_ncand(const wsjtx_js8sync_t *s);
const wsjtx_js8sync_cand_t *wsjtx_js8sync_cands(
    const wsjtx_js8sync_t *s);

/** Search bin range, 0-based inclusive. */
int wsjtx_js8sync_ia(const wsjtx_js8sync_t *s);
int wsjtx_js8sync_ib(const wsjtx_js8sync_t *s);

/** Symbol spectra, NHSYM columns of NH1 bins: element
 *  (i, j) at [j * NH1 + i]. */
const float *wsjtx_js8sync_spec(const wsjtx_js8sync_t *s);

/** Sync surface over lags -JZ..JZ and all NH1 bins:
 *  element (lag, i) at [(lag + JZ) * NH1 + i]. */
const float *wsjtx_js8sync_sync2d(const wsjtx_js8sync_t *s);

/** Noise baseline in dB, NH1 bins. */
const float *wsjtx_js8sync_sbase(const wsjtx_js8sync_t *s);

#endif
