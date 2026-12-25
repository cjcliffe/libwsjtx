/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#ifndef WSJTX_Q65DECODE_H
#define WSJTX_Q65DECODE_H

#include <wsjtx/complex.h>
#include <wsjtx/jt77code.h>
#include <wsjtx/q65sync.h>

/** Q65 demodulation and decode: synchronized data-energy
 *  extraction, birdie zapping, fast-fading intrinsics, QRA
 *  decode over the Doppler-spread loop, the analytic-signal
 *  refinement loops, and the SNR report. Mirrors
 *  q65_s1_to_s3, q65_bzap, q65_dec2, the q65_dec_q012 single
 *  pass, q65_snr, twkfreq, spec64, and q65_loops. A-priori
 *  passes stay out; AP inputs exist for the depth units
 *  and are tested zeroed. */

/** Data symbols per frame, symbols per transmission,
 *  alphabet size, message integers, and message chars. */
#define WSJTX_Q65DECODE_NDATA 63
#define WSJTX_Q65DECODE_NSYM 85
#define WSJTX_Q65DECODE_NALPHA 64
#define WSJTX_Q65DECODE_DAT4 13
#define WSJTX_Q65DECODE_MSG 37

/** Decoder workspace. Holds the QRA codec, the sync
 *  vector, extracted energies, and intrinsics. */
typedef struct wsjtx_q65decode wsjtx_q65decode_t;

/** Allocate a workspace. Returns NULL on failure. */
wsjtx_q65decode_t *wsjtx_q65decode_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_q65decode_free(wsjtx_q65decode_t *d);

/** Set geometry from the submode index 0-4, the tone spacing
 *  1/2/4/8/16, samples per symbol, the spread loop bounds,
 *  and the belief-propagation cap. Sizes and zeroes the
 *  energy arrays. Returns 0 on success, -1 on failure. */
int wsjtx_q65decode_setup(wsjtx_q65decode_t *d, int nsubmode,
    int mode_q65, int nsps, int ibwa, int ibwb, int maxiters);

/** Copy synchronized data-symbol energies from the sync
 *  spectra at the peak offsets, then zap birdies. Data
 *  columns use 0-based j over NDATA symbols; upstream rows
 *  -64 through LL-65 map to k = i + 64. iavg 0 reads the
 *  live spectra, 3 the compensated plane, otherwise the
 *  iseq average. */
void wsjtx_q65decode_extract(wsjtx_q65decode_t *d,
    const wsjtx_q65sync_t *s, int ipk, int jpk, int iavg,
    int iseq);

/** Zap birdie rows of an LL by NDATA energy grid: rows
 *  holding over 15 column maxima become 1.0. Layout matches
 *  extract, j * LL + k. */
void wsjtx_q65decode_bzap(float *s3, int LL);

/** Normalized spread bandwidth for one loop index: 1.72 to
 *  the ibw over the baud, evaluated like upstream. */
float wsjtx_q65decode_b90ts(int ibw, int nsps);

/** Fast-fading symbol intrinsics for one spread value into
 *  the workspace grid. Call before decode. Returns 1 on
 *  success, negative on invalid input. */
int wsjtx_q65decode_intrinsics(wsjtx_q65decode_t *d, float b90ts);

/** Single-spread decode attempt. dat4 takes 13 six-bit
 *  message integers and decoded 37 message chars with no
 *  terminator; both stay as passed on failure except that
 *  decoded blanks. esnodb reports dB Es/No, 0 on failure.
 *  irc counts belief-propagation iterations, or -2 for a
 *  failed decode and -3 for a CRC mismatch. */
void wsjtx_q65decode_dec2(wsjtx_q65decode_t *d, wsjtx_jt77code_t *c,
    float b90ts, const int apmask[WSJTX_Q65DECODE_DAT4],
    const int apsymbols[WSJTX_Q65DECODE_DAT4],
    int dat4[WSJTX_Q65DECODE_DAT4],
    char decoded[WSJTX_Q65DECODE_MSG], float *esnodb, int *irc);

/** Decode over the spread loop. dat4 and decoded follow
 *  dec2 with dat4 zeroed on entry; snr2 estimates dB SNR
 *  and is left alone on failure. idec takes iaptype on
 *  success, -1 on failure; ibw_win takes the winning
 *  spread, or ibwb + 1 when nothing decoded. */
void wsjtx_q65decode_run(wsjtx_q65decode_t *d, wsjtx_jt77code_t *c,
    const int apmask[WSJTX_Q65DECODE_DAT4],
    const int apsymbols[WSJTX_Q65DECODE_DAT4], int iaptype,
    int dat4[WSJTX_Q65DECODE_DAT4],
    char decoded[WSJTX_Q65DECODE_MSG], float *snr2, int *idec,
    int *ibw_win);

/** List-sync geometry for the target and tolerance: the
 *  target bin, the search half-width, and the correlation
 *  half-width. Needs no workspace. */
void wsjtx_q65decode_ccf85_geom(float df, int mode_q65, int nfqso,
    int ntol, int *i0, int *ia, int *ia2);

/** List sync over all 85 symbols for the codeword list.
 *  codewords holds ncw entries of NDATA symbols row-major.
 *  ipk, jpk, f0, and xdt take the winning offset, frequency,
 *  and time; imsg_best the 1-based winning entry or -1;
 *  better the best-to-next ratio; ccf1 the 2 * ia2 + 1
 *  frequency slice at the winning lag, indexed + ia2. All
 *  outputs zero on no update; upstream leaves f0, xdt, and
 *  ccf1 untouched there. iavg 0 reads the live spectra,
 *  3 the compensated plane, otherwise the iseq average.
 *  Returns 0, or -1 with
 *  outputs zeroed on allocation failure. */
int wsjtx_q65decode_ccf85(const wsjtx_q65sync_t *s,
    const int *codewords, int ncw, int nfqso, int i0, int ia,
    int ia2, int iavg, int iseq, int *ipk, int *jpk, float *f0,
    float *xdt, int *imsg_best, float *better, float *ccf1);

/** Single-spread list decode attempt. dat4 takes 13 six-bit
 *  message integers and decoded 37 message chars with no
 *  terminator; dat4 stays as passed on failure except that
 *  decoded blanks. esnodb reports dB Es/No, 0 on failure.
 *  plog takes the winning log-likelihood. irc takes the
 *  winning list index, or -1 for a failed decode. */
void wsjtx_q65decode_dec1(wsjtx_q65decode_t *d, wsjtx_jt77code_t *c,
    const int *codewords, int ncw, float b90ts,
    int dat4[WSJTX_Q65DECODE_DAT4],
    char decoded[WSJTX_Q65DECODE_MSG], float *esnodb, int *irc,
    float *plog);

/** List decode over the spread loop. dat4 and decoded follow
 *  dec1 with dat4 zeroed on entry; snr2 estimates dB SNR
 *  and is left alone on failure. idec takes 3 on success,
 *  -1 on failure; ibw_win takes the winning spread, or
 *  ibwb + 1 when nothing decoded. */
void wsjtx_q65decode_run_q3(wsjtx_q65decode_t *d, wsjtx_jt77code_t *c,
    const int *codewords, int ncw,
    int dat4[WSJTX_Q65DECODE_DAT4],
    char decoded[WSJTX_Q65DECODE_MSG], float *snr2, int *idec,
    int *ibw_win);

/** SNR report for a decoded message: align all 85 symbol
 *  spectra by the codeword and measure dB SNR. iavg 0
 *  reads the live spectra, 3 the compensated plane,
 *  otherwise the iseq average. */
float wsjtx_q65decode_snr(wsjtx_q65decode_t *d,
    const wsjtx_q65sync_t *s, const int dat4[WSJTX_Q65DECODE_DAT4],
    float dtdec, float f0dec, int iavg, int iseq);

/** Message integers to 77 channel bits: twelve 6-bit
 *  values plus the top five bits of the last, no
 *  terminator. */
void wsjtx_q65decode_c77(const int dat4[WSJTX_Q65DECODE_DAT4],
    char c77[77]);

/** Mix the analytic signal by the frequency polynomial:
 *  a holds Hz, Hz drift, and Hz curvature. Needs no
 *  workspace. In and out may alias. */
void wsjtx_q65decode_twkfreq(const wsjtx_complex_f *in,
    wsjtx_complex_f *out, int npts, float fsample,
    const float a[3]);

/** Symbol spectra of one frame aligned at sample jpk of the
 *  analytic signal into the workspace grid, equalized by
 *  the smoothed passband shape. Layout matches extract. An
 *  empty alignment window reads defined zeros where
 *  upstream writes out of bounds. */
void wsjtx_q65decode_spec64(wsjtx_q65decode_t *d,
    const wsjtx_complex_f *c0, int npts, int jpk);

/** Refinement loops over frequency, time, and spread around
 *  the candidate: mix, align, decode, and keep the winning
 *  refinement. c00 holds the npts2 analytic samples; c0
 *  takes npts2 scratch. xdt1 and f1 take the refined
 *  estimates, preset to the inputs; snr2 takes the dB SNR
 *  and is left alone on failure. dat4 takes the message
 *  integers and stays as passed on failure. idec takes
 *  iaptype on success, -1 on failure. ibw_out takes the
 *  winning spread, or ibwb + 1 when nothing decoded.
 *  irc_out takes the last attempt code. The best triple
 *  takes the winning grid point, zeros on failure. */
void wsjtx_q65decode_loops(wsjtx_q65decode_t *d, wsjtx_jt77code_t *c,
    const wsjtx_complex_f *c00, wsjtx_complex_f *c0, int npts2,
    int ndepth, int jpk0, float xdt0, float f0, float drift,
    const int apmask[WSJTX_Q65DECODE_DAT4],
    const int apsymbols[WSJTX_Q65DECODE_DAT4], int iaptype,
    float *xdt1, float *f1, float *snr2,
    int dat4[WSJTX_Q65DECODE_DAT4], int *idec, int *ibw_out,
    int *irc_out, int *idfbest, int *idtbest, int *ndistbest);

/** Bins per data symbol from setup. */
int wsjtx_q65decode_LL(const wsjtx_q65decode_t *d);

/** Symbol energy at data column j and row k, 0-based. */
float wsjtx_q65decode_s3(const wsjtx_q65decode_t *d, int j, int k);

/** Intrinsic probability of value m at data symbol s,
 *  0-based. */
float wsjtx_q65decode_s3prob(const wsjtx_q65decode_t *d, int s,
    int m);

#endif
