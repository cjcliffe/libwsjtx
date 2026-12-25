/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#ifndef WSJTX_FT8SYNC_H
#define WSJTX_FT8SYNC_H

#include <stdint.h>

/** FT8 sync search: symbol spectra, Costas energy-ratio
 *  correlation, and candidate picking. Mirrors sync8 plus
 *  the get_spectrum_baseline helper. */

#define WSJTX_FT8SYNC_NMAX 180000
#define WSJTX_FT8SYNC_NH1 1920
#define WSJTX_FT8SYNC_NHSYM 372
#define WSJTX_FT8SYNC_JZ 62
#define WSJTX_FT8SYNC_MAXCAND 600
#define WSJTX_FT8SYNC_MAXPRECAND 1000

/** Sync candidate: frequency in Hz, time offset in seconds,
 *  and sync metric. */
typedef struct {
    float freq;
    float xdt;
    float sync;
} wsjtx_ft8sync_cand_t;

typedef struct wsjtx_ft8sync wsjtx_ft8sync_t;

wsjtx_ft8sync_t *wsjtx_ft8sync_alloc(void);
void wsjtx_ft8sync_free(wsjtx_ft8sync_t *s);

/** Set the search band in Hz, the sync threshold, the QSO
 *  frequency, and the sorted-list cap. Needs nfa < nfb, a
 *  search width of at least ten bins, and 0 <= maxcand <=
 *  600. Out-of-range band edges clamp like upstream. The
 *  near-nfqso priority pass can still exceed maxcand,
 *  matching upstream. Returns 0 on success, -1 on bad
 *  parameters. */
int wsjtx_ft8sync_setup(wsjtx_ft8sync_t *s, int nfa, int nfb,
    float syncmin, int nfqso, int maxcand);

/** Symbol spectra over 180000 samples plus the noise
 *  baseline. Needs setup. */
void wsjtx_ft8sync_symspec(wsjtx_ft8sync_t *s,
    const int16_t *iwave);

/** Float-input spectra for subtracted buffers. Needs
 *  setup. Matches symspec when dd holds whole samples. */
void wsjtx_ft8sync_symspec_f(wsjtx_ft8sync_t *s,
    const float *dd);

/** Correlate the Costas sync symbols and pick candidates.
 *  Needs spectra from symspec. */
void wsjtx_ft8sync_search(wsjtx_ft8sync_t *s);

/** Candidate count and list. */
int wsjtx_ft8sync_ncand(const wsjtx_ft8sync_t *s);
const wsjtx_ft8sync_cand_t *wsjtx_ft8sync_cands(
    const wsjtx_ft8sync_t *s);

/** Search bin range, 0-based inclusive. */
int wsjtx_ft8sync_ia(const wsjtx_ft8sync_t *s);
int wsjtx_ft8sync_ib(const wsjtx_ft8sync_t *s);

/** Symbol spectra, NHSYM columns of NH1 bins: element
 *  (i, j) at [j * NH1 + i]. */
const float *wsjtx_ft8sync_spec(const wsjtx_ft8sync_t *s);

/** Sync surface over bins ia..ib and lags -JZ..JZ:
 *  element (i, lag) at [(lag + JZ) * NH1 + i]. */
const float *wsjtx_ft8sync_sync2d(const wsjtx_ft8sync_t *s);

/** Noise baseline, NH1 bins. */
const float *wsjtx_ft8sync_sbase(const wsjtx_ft8sync_t *s);

#endif
