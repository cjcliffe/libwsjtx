/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JS8DEMOD_H
#define WSJTX_JS8DEMOD_H

/** JS8 per-candidate demodulation and decode: downsample,
 *  sync peak-up, symbol LLRs, decode passes, message
 *  validation, SNR, and subtraction. Mirrors js8dec with
 *  the js8_downsample, syncjs8d, subtractjs8, and
 *  genjs8refsig helpers. */

typedef struct wsjtx_js8demod wsjtx_js8demod_t;

wsjtx_js8demod_t *wsjtx_js8demod_alloc(void);
void wsjtx_js8demod_free(wsjtx_js8demod_t *d);

/** Size the workspace for submode 0, 1, 2, 4, or 8;
 *  returns nonzero on success. */
int wsjtx_js8demod_setup(wsjtx_js8demod_t *d, int nsubmode);

/** Sample count decode expects at 12000 Hz. */
int wsjtx_js8demod_nmax(const wsjtx_js8demod_t *d);

/** Demodulate and decode one candidate. dd0 holds nmax
 *  float samples at 12000 Hz; newdat nonzero recomputes
 *  the cached spectrum, zero reuses it. f1 and xdt carry
 *  the candidate DF and DT in and the refined values out.
 *  When lsubtract is nonzero the decoded signal is
 *  removed from dd0 on success. On success (zero
 *  nbadcrc) msg37, xsnr, and itone are set; xsnr and
 *  itone keep their entry values otherwise. msg37 holds
 *  the decoded message, or its entry values when sync
 *  bails before any pass or no pass validates. nhard,
 *  dmin, ipass, and iaptype report the last pass; ipass
 *  keeps its entry value when sync bails. */
void wsjtx_js8demod_decode(wsjtx_js8demod_t *d, float *dd0,
    int newdat, int nfqso, int ndepth, int napwid,
    int lsubtract, int nagain, int *iaptype, float *f1,
    float *xdt, float xbase, int *nhard, float *dmin,
    int *nbadcrc, int *ipass, char msg37[37], float *xsnr,
    int itone[79]);

#endif
