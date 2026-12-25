/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#ifndef WSJTX_FT4DEMOD_H
#define WSJTX_FT4DEMOD_H

/** FT4 per-candidate demodulation and decode: downsample,
 *  sync search over DT segments, symbol LLRs, decode
 *  passes with a-priori support, and message validation.
 *  Mirrors the per-candidate flow of ft4_decode. */

#include <wsjtx/jt77code.h>

typedef struct wsjtx_ft4demod wsjtx_ft4demod_t;

/** One decode-pass record. Unreached passes never appear.
 *  Skipped passes carry the skip reason (1-3); executed
 *  passes carry the decode outcome and reject reason. */
typedef struct {
    int iseg;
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
} wsjtx_ft4demod_pass_t;

wsjtx_ft4demod_t *wsjtx_ft4demod_alloc(void);
void wsjtx_ft4demod_free(wsjtx_ft4demod_t *d);

/** Demodulate and decode one candidate. dd0 holds 72576
 *  float samples at 12000 Hz; newdat nonzero recomputes
 *  the cached spectrum, zero reuses it. snr carries the
 *  candidate peak metric; f1 carries the candidate DF
 *  in. apbits, apmy_ru, and aphis_fd carry the a-priori
 *  data. f1, xdt, and sync report the last segment that
 *  passed the sync gates, or their entry values when
 *  none did. On success (zero nbadcrc) nsnr, qual,
 *  msg37, and itone are set, and keep their entry
 *  values otherwise. nhard and dmin report the last
 *  pass; ipass and iaptype report the successful pass,
 *  npasses + 1 and the last pass type on exhaustion,
 *  or their entry values when sync bails before any
 *  pass. */
void wsjtx_ft4demod_decode(wsjtx_ft4demod_t *d,
    const float dd0[72576], int newdat,
    int nqsoprog, int nfqso, int ndepth,
    int lapcqonly, int ncontest,
    const char *mycall12, const char *hiscall12,
    const int apbits[174], const int apmy_ru[28],
    const int aphis_fd[28],
    float snr, float *f1, float *xdt,
    int *nhard, float *dmin, int *nbadcrc, int *ipass,
    int *iaptype, int *nsnr, float *sync, float *qual,
    char msg37[37], int itone[103]);

/** Hash identity context shared with the a-priori setup. */
wsjtx_jt77code_t *wsjtx_ft4demod_jc(wsjtx_ft4demod_t *d);

/** Sync quality counts and total. */
int wsjtx_ft4demod_is1(const wsjtx_ft4demod_t *d);
int wsjtx_ft4demod_is2(const wsjtx_ft4demod_t *d);
int wsjtx_ft4demod_is3(const wsjtx_ft4demod_t *d);
int wsjtx_ft4demod_is4(const wsjtx_ft4demod_t *d);
int wsjtx_ft4demod_nsync(const wsjtx_ft4demod_t *d);

/** Hard-bit sync quality total. */
int wsjtx_ft4demod_nsync_qual(const wsjtx_ft4demod_t *d);

/** Refined time-sync sample and frequency tweak. */
int wsjtx_ft4demod_ibest(const wsjtx_ft4demod_t *d);
int wsjtx_ft4demod_idfbest(const wsjtx_ft4demod_t *d);

/** Decode pass count per segment. */
int wsjtx_ft4demod_npasses(const wsjtx_ft4demod_t *d);

/** Normalized symbol LLR sets. */
const float *wsjtx_ft4demod_llra(const wsjtx_ft4demod_t *d);
const float *wsjtx_ft4demod_llrb(const wsjtx_ft4demod_t *d);
const float *wsjtx_ft4demod_llrc(const wsjtx_ft4demod_t *d);

/** Pass history length and entries. */
int wsjtx_ft4demod_nhist(const wsjtx_ft4demod_t *d);
const wsjtx_ft4demod_pass_t *wsjtx_ft4demod_hist(
    const wsjtx_ft4demod_t *d, int i);

#endif
