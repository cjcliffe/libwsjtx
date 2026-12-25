/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#ifndef WSJTX_Q65SYNC_H
#define WSJTX_Q65SYNC_H

#include <stdint.h>

/** Q65 sync search: symbol spectra, sync-tone correlation,
 *  and candidate picking. Mirrors q65_symspec and q65_ccf_22
 *  plus the q65_dec0 parameter, averaging, curve, and width
 *  computations. AP list decoding stays in the decode stage. */

/** Time bins per symbol, symbols per transmission, sync
 *  positions, and candidate cap. */
#define WSJTX_Q65SYNC_NSTEP 8
#define WSJTX_Q65SYNC_NSYM 85
#define WSJTX_Q65SYNC_NSYNC 22
#define WSJTX_Q65SYNC_MAXCAND 20

/** Sync candidate: relative SNR, time offset in seconds, and
 *  sync-tone frequency in Hz. NaN SNR marks the all-silent
 *  input, matching upstream. */
typedef struct {
    float snr;
    float xdt;
    float freq;
} wsjtx_q65sync_cand_t;

/** Sync workspace. Holds geometry, symbol spectra with their
 *  running averages, sync curves, and candidates. */
typedef struct wsjtx_q65sync wsjtx_q65sync_t;

/** Allocate a workspace. Returns NULL on failure. */
wsjtx_q65sync_t *wsjtx_q65sync_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_q65sync_free(wsjtx_q65sync_t *s);

/** Set geometry from the T/R period in seconds, the tone
 *  spacing 1/2/4/8/16, and the EME delay flag: any positive
 *  emedelay extends the lag range, matching upstream. Sizes
 *  and zeroes the spectra, curves, and averages. Returns 0
 *  on success, -1 on allocation failure. */
int wsjtx_q65sync_setup(wsjtx_q65sync_t *s, int ntrperiod,
    int mode_q65, float emedelay);

/** Symbol spectra with NSTEP time bins per symbol. iwave
 *  holds at least ntrperiod * 12000 samples. iseq selects
 *  the averaging plane; lnewdat folds the spectra into it.
 *  Needs setup. */
void wsjtx_q65sync_symspec(wsjtx_q65sync_t *s, const int16_t *iwave,
    int iseq, int lnewdat);

/** Clear one averaging plane and its count. */
void wsjtx_q65sync_clravg(wsjtx_q65sync_t *s, int iseq);

/** Recompute the lag range for a new EME delay flag
 *  without touching spectra, curves, or averages. */
void wsjtx_q65sync_set_emedelay(wsjtx_q65sync_t *s,
    float emedelay);

/** Correlate the 22 sync symbols over frequency, lag, and
 *  drift. iavg 0 searches the live spectra into the single
 *  curve, otherwise the iseq average into the average curve.
 *  Needs spectra from symspec. */
void wsjtx_q65sync_search(wsjtx_q65sync_t *s, int nfqso, int ntol,
    int nfa, int nfb, int max_drift, int iavg, int iseq);

/** Condition a sync curve in place over bins ia through ib
 *  inclusive, 0-based: subtract the end mean, normalize by
 *  the end rms. Reports the rms. */
void wsjtx_q65sync_curve(float *ccf, int ia, int ib, float *rms);

/** Condition the single-period curve in place and return
 *  its peak over rms, or 0 with a silent rms. */
float wsjtx_q65sync_snr1(wsjtx_q65sync_t *s);

/** Half-maximum width of a sync curve: ccf1 holds 2 * ia + 1
 *  bins with offset i at ccf1[i + ia]. */
float wsjtx_q65sync_width(const float *ccf1, int ia, float df);

/** Rank order of n floats ascending into indx, 0-based.
 *  Empty input returns at once. */
void wsjtx_q65sync_indexx(const float *arr, int n, int *indx);

/** Geometry from setup. */
int wsjtx_q65sync_iz(const wsjtx_q65sync_t *s);
int wsjtx_q65sync_jz(const wsjtx_q65sync_t *s);
int wsjtx_q65sync_nsps(const wsjtx_q65sync_t *s);
int wsjtx_q65sync_mode(const wsjtx_q65sync_t *s);
int wsjtx_q65sync_istep(const wsjtx_q65sync_t *s);
int wsjtx_q65sync_j0(const wsjtx_q65sync_t *s);
int wsjtx_q65sync_lag1(const wsjtx_q65sync_t *s);
int wsjtx_q65sync_lag2(const wsjtx_q65sync_t *s);

/** Smoothing count from setup; symspec folds values under 2
 *  to zero, matching upstream. */
int wsjtx_q65sync_nsmo(const wsjtx_q65sync_t *s);
float wsjtx_q65sync_df(const wsjtx_q65sync_t *s);
float wsjtx_q65sync_dtstep(const wsjtx_q65sync_t *s);

/** Target QSO bin from the last search. */
int wsjtx_q65sync_i0(const wsjtx_q65sync_t *s);

/** Averaging count for one plane. */
int wsjtx_q65sync_navg(const wsjtx_q65sync_t *s, int iseq);

/** Symbol energy at time row j and bin i, 0-based. */
float wsjtx_q65sync_s1(const wsjtx_q65sync_t *s, int j, int i);

/** Averaged symbol energy for one plane, 0-based. */
float wsjtx_q65sync_s1a(const wsjtx_q65sync_t *s, int iseq, int j,
    int i);

/** Fill the drift-compensated plane from the iavg spectra
 *  (live for 0, the iseq average otherwise), shifting each
 *  time row by the drift ramp. Out-of-range rows keep their
 *  source values. Needs spectra from symspec. */
void wsjtx_q65sync_drift_comp(wsjtx_q65sync_t *s, int iavg,
    int iseq, float drift);

/** Compensated symbol energy at time row j and bin i,
 *  0-based, from the last drift_comp call. */
float wsjtx_q65sync_s1w(const wsjtx_q65sync_t *s, int j, int i);

/** Single-period sync curve, iz bins, from the last
 *  iavg 0 search. */
const float *wsjtx_q65sync_ccf2(const wsjtx_q65sync_t *s);

/** Average sync curve, iz bins, from the last iavg 1
 *  search. */
const float *wsjtx_q65sync_ccf2_avg(const wsjtx_q65sync_t *s);

/** Top candidate peak offsets from the last search. */
int wsjtx_q65sync_ipk(const wsjtx_q65sync_t *s);
int wsjtx_q65sync_jpk(const wsjtx_q65sync_t *s);

/** Top candidate frequency, time offset, and drift from
 *  the last search. */
float wsjtx_q65sync_f0(const wsjtx_q65sync_t *s);
float wsjtx_q65sync_xdt(const wsjtx_q65sync_t *s);
float wsjtx_q65sync_drift(const wsjtx_q65sync_t *s);

/** Candidate count and entries from the last search. */
int wsjtx_q65sync_ncand(const wsjtx_q65sync_t *s);
const wsjtx_q65sync_cand_t *wsjtx_q65sync_cands(
    const wsjtx_q65sync_t *s);

#endif
