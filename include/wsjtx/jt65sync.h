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

#endif
