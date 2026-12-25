/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#ifndef WSJTX_FT4SYNC_H
#define WSJTX_FT4SYNC_H

#include <stdint.h>

/** FT4 sync search: symbol spectra, smoothed spectrum,
 *  and candidate picking. Mirrors getcandidates4 plus
 *  the ft4_baseline helper. */

#define WSJTX_FT4SYNC_NMAX 72576
#define WSJTX_FT4SYNC_NH1 1152
#define WSJTX_FT4SYNC_NHSYM 122
#define WSJTX_FT4SYNC_MAXCAND 200

/** Sync candidate: frequency in Hz and peak metric. */
typedef struct {
    float freq;
    float speak;
} wsjtx_ft4sync_cand_t;

typedef struct wsjtx_ft4sync wsjtx_ft4sync_t;

wsjtx_ft4sync_t *wsjtx_ft4sync_alloc(void);
void wsjtx_ft4sync_free(wsjtx_ft4sync_t *s);

/** Set the search band in Hz, the sync threshold, the QSO
 *  frequency, and the list cap. Needs fa < fb, a search
 *  width of at least ten bins, and 0 <= maxcand <= 200.
 *  Out-of-range band edges clamp like upstream. Returns 0
 *  on success, -1 on bad parameters. */
int wsjtx_ft4sync_setup(wsjtx_ft4sync_t *s, int fa, int fb,
    float syncmin, int nfqso, int maxcand);

/** Symbol spectra over 72576 samples plus the smoothed
 *  spectrum and noise baseline. Needs setup. */
void wsjtx_ft4sync_symspec(wsjtx_ft4sync_t *s,
    const int16_t *iwave);

/** Float-input spectra for subtracted buffers. Needs
 *  setup. Matches symspec when dd holds whole samples. */
void wsjtx_ft4sync_symspec_f(wsjtx_ft4sync_t *s,
    const float *dd);

/** Pick candidates from the normalized spectrum. Needs
 *  spectra from symspec. A degenerate baseline yields
 *  zero candidates. */
void wsjtx_ft4sync_search(wsjtx_ft4sync_t *s);

/** Candidate count and list. */
int wsjtx_ft4sync_ncand(const wsjtx_ft4sync_t *s);
const wsjtx_ft4sync_cand_t *wsjtx_ft4sync_cands(
    const wsjtx_ft4sync_t *s);

/** Search bin range, 0-based inclusive. */
int wsjtx_ft4sync_ia(const wsjtx_ft4sync_t *s);
int wsjtx_ft4sync_ib(const wsjtx_ft4sync_t *s);

/** Symbol spectra, NHSYM columns of NH1 bins: element
 *  (i, j) at [j * NH1 + i]. */
const float *wsjtx_ft4sync_spec(const wsjtx_ft4sync_t *s);

/** Baseline-normalized smoothed spectrum, NH1 bins. */
const float *wsjtx_ft4sync_savsm(const wsjtx_ft4sync_t *s);

/** Noise baseline, NH1 bins. */
const float *wsjtx_ft4sync_sbase(const wsjtx_ft4sync_t *s);

#endif
