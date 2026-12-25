/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JT65SYNC_H
#define WSJTX_JT65SYNC_H

/** JT65 sync search: pattern setup, symbol spectra, flattening,
 *  correlation, and candidate picking. */

/** Symbol count per transmission and data symbols per half. */
#define WSJTX_JT65_NSYM 126
#define WSJTX_JT65_NDATA 63

/** Sync pattern tables. Data and reference positions use the
 *  upstream one-based indexing. */
typedef struct {
    int mdat[WSJTX_JT65_NSYM];
    int mref[WSJTX_JT65_NSYM][2];
    int mdat2[WSJTX_JT65_NSYM];
    int mref2[WSJTX_JT65_NSYM][2];
    float pr[WSJTX_JT65_NSYM];
} wsjtx_jt65sync_pattern_t;

/** Fill pattern tables from the sync sequence. */
void wsjtx_jt65sync_setup(wsjtx_jt65sync_pattern_t *pat);

/** Copy n floats. */
void wsjtx_jt65sync_move(const float *x, float *y, int n);

/** Ten log-ten, floored at -99. */
float wsjtx_jt65sync_db(float x);

/** Parabola peak offset through three samples. */
void wsjtx_jt65sync_peakup(float ym, float y0, float yp, float *dx);

/** Remove best-fit line outside xpk +/- 4, normalize by rms. */
void wsjtx_jt65sync_slope(float *y, int npts, float xpk);

/** Shell sort n floats ascending. */
void wsjtx_jt65sync_shell(int n, float *a);

/** Percentile of n floats; 1.0 when out of range. */
float wsjtx_jt65sync_pctile(const float *x, int npts, int npct);

/** Symbol spectra dimensions. */
#define WSJTX_JT65SYNC_NFFT 8192
#define WSJTX_JT65SYNC_NSZ 3413
#define WSJTX_JT65SYNC_MAXQSYM 552

/** Symbol spectra workspace. Holds quarter-symbol spectra, the
 *  average spectrum, and the flattening reference. */
typedef struct wsjtx_jt65sync wsjtx_jt65sync_t;

/** Allocate a workspace. Returns NULL on failure. */
wsjtx_jt65sync_t *wsjtx_jt65sync_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_jt65sync_free(wsjtx_jt65sync_t *s);

/** Symbol spectra at quarter-symbol steps plus flattening.
 *  Needs npts > NFFT samples. Returns the row count. */
int wsjtx_jt65sync_symspec(wsjtx_jt65sync_t *s, const float *dd, int npts);

/** Row count from the last symspec call. */
int wsjtx_jt65sync_nqsym(const wsjtx_jt65sync_t *s);

/** Average spectrum, NSZ bins, from the last symspec call. */
const float *wsjtx_jt65sync_savg(const wsjtx_jt65sync_t *s);

/** Bin width in Hz from the last symspec call. */
float wsjtx_jt65sync_dfref(const wsjtx_jt65sync_t *s);

/** Flattening reference, NSZ bins, from the last symspec call. */
const float *wsjtx_jt65sync_ref(const wsjtx_jt65sync_t *s);


/** Flattened power at time row j and bin i. j ranges over
 *  0 to nqsym - 1, i over 0 to NSZ - 1. */
float wsjtx_jt65sync_ss(const wsjtx_jt65sync_t *s, int j, int i);

/** Correlator lag range and length. */
#define WSJTX_JT65SYNC_LAG1 -32
#define WSJTX_JT65SYNC_LAG2 82
#define WSJTX_JT65SYNC_NLAG 115

/** Hard scan cap, matching upstream. */
#define WSJTX_JT65SYNC_MAXCAND 300

/** Sync candidate: frequency, time offset, sync strength, flip. */
typedef struct {
    float freq;
    float dt;
    float sync;
    float flip;
} wsjtx_jt65sync_cand_t;

/** Correlate the sync pattern against bin ipk. ipk uses the
 *  upstream one-based bin. ccf takes NLAG values indexed by
 *  lag - LAG1. Returns the peak value, its lag, and the flip. */
void wsjtx_jt65sync_xcor(wsjtx_jt65sync_t *s,
    const wsjtx_jt65sync_pattern_t *pat, int ipk, float *ccf,
    float *ccf0, int *lagpk, float *flip, float fdot, int nrobust);

/** Search bins nfa to nfb Hz for sync candidates above thresh.
 *  Needs spectra from symspec. nrobust selects the
 *  median-clipped correlator. Nonzero bvhf skips slope
 *  removal and reports the single strongest peak in dB.
 *  Writes at most maxcand candidates and returns the count. */
int wsjtx_jt65sync_search(wsjtx_jt65sync_t *s,
    const wsjtx_jt65sync_pattern_t *pat, int nfa, int nfb,
    float thresh, int nrobust, int bvhf, wsjtx_jt65sync_cand_t *ca,
    int maxcand);

/** Fit baseline, amplitude, center, width, and chisqr of a
 *  Lorentzian line to npts spectrum samples. Pure. a takes
 *  five entries. */
void wsjtx_jt65sync_lorentzian(const float *y, int npts, float *a);

#endif
