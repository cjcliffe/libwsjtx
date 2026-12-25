/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#ifndef WSJTX_FT8DEMOD_H
#define WSJTX_FT8DEMOD_H

/** FT8 per-candidate demodulation and decode: downsample,
 *  sync peak-up, symbol LLRs, decode passes with a-priori
 *  support, message validation, SNR, and subtraction.
 *  Mirrors ft8b. */

#include <wsjtx/jt77code.h>

typedef struct wsjtx_ft8demod wsjtx_ft8demod_t;

/** One decode-pass record. Unreached passes never appear.
 *  skipped passes carry the skip reason (1-7); executed
 *  passes carry the decode outcome and reject reason. */
typedef struct {
    int ipass;
    int executed;
    int iaptype;
    int maxosd;
    int ntype;
    int nhard;
    int rej;
    int skipreason;
    float dmin;
    int has_apm;
    signed char apmask[174];
    float llrz[174];
} wsjtx_ft8demod_pass_t;

wsjtx_ft8demod_t *wsjtx_ft8demod_alloc(void);
void wsjtx_ft8demod_free(wsjtx_ft8demod_t *d);

/** Demodulate and decode one candidate. dd0 holds 180000
 *  float samples at 12000 Hz; newdat nonzero recomputes
 *  the cached spectrum, zero reuses it. f1 and xdt carry
 *  the candidate DF and DT in and the refined values out.
 *  apsym and aph10 carry the a-priori symbols. mycall12
 *  and hiscall12 set the hash identity. When lsubtract is
 *  nonzero the decoded signal is removed from dd0 on
 *  success. On success (zero nbadcrc) msg37, xsnr, and
 *  itone are set; xsnr and itone keep their entry values
 *  otherwise. msg37 holds the last pass message, or its
 *  entry values when sync bails before any pass. nhard,
 *  dmin, ipass, and iaptype report the last pass; ipass
 *  and iaptype keep their entry values when sync bails
 *  before any pass. */
void wsjtx_ft8demod_decode(wsjtx_ft8demod_t *d,
    float dd0[180000], int newdat,
    int nqsoprog, int nfqso, int nftx, int ndepth, int nzhsym,
    int lapon, int lapcqonly, int napwid, int lsubtract,
    int nagain, int ncontest, const char *mycall12,
    const char *hiscall12,
    float *f1, float *xdt, float xbase,
    const int apsym[58], const int aph10[10],
    int *nhard, float *dmin, int *nbadcrc, int *ipass,
    int *iaptype, char msg37[37], float *xsnr, int itone[79]);

/** Hash identity context shared with the a-priori setup. */
wsjtx_jt77code_t *wsjtx_ft8demod_jc(wsjtx_ft8demod_t *d);

/** Sync quality counts and total. */
int wsjtx_ft8demod_is1(const wsjtx_ft8demod_t *d);
int wsjtx_ft8demod_is2(const wsjtx_ft8demod_t *d);
int wsjtx_ft8demod_is3(const wsjtx_ft8demod_t *d);
int wsjtx_ft8demod_nsync(const wsjtx_ft8demod_t *d);

/** Refined time-sync sample and frequency tweak. */
int wsjtx_ft8demod_ibest(const wsjtx_ft8demod_t *d);
float wsjtx_ft8demod_delfbest(const wsjtx_ft8demod_t *d);

/** Decode pass count. */
int wsjtx_ft8demod_npasses(const wsjtx_ft8demod_t *d);

/** Normalized symbol LLR sets. */
const float *wsjtx_ft8demod_llra(const wsjtx_ft8demod_t *d);
const float *wsjtx_ft8demod_llrb(const wsjtx_ft8demod_t *d);
const float *wsjtx_ft8demod_llrc(const wsjtx_ft8demod_t *d);
const float *wsjtx_ft8demod_llrd(const wsjtx_ft8demod_t *d);

/** Pass history length and entries. */
int wsjtx_ft8demod_nhist(const wsjtx_ft8demod_t *d);
const wsjtx_ft8demod_pass_t *wsjtx_ft8demod_hist(
    const wsjtx_ft8demod_t *d, int i);

/** SNR internals: signal and noise power plus the plain
 *  and nagain-selected values before clamping. */
void wsjtx_ft8demod_snr_detail(const wsjtx_ft8demod_t *d,
    float *xsig, float *xnoi, float *a, float *b);

#endif
