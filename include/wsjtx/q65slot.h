/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#ifndef WSJTX_Q65SLOT_H
#define WSJTX_Q65SLOT_H

#include <stdint.h>
#include <wsjtx/complex.h>
#include <wsjtx/q65ap.h>
#include <wsjtx/q65decode.h>
#include <wsjtx/q65sync.h>

/** Q65 slot decode: sync and top decode with the full-AP
 *  list branch and the QSO-progress AP passes, the
 *  refinement fallback, the averaged decodes with the
 *  candidate re-run, the drift retry stage, the contest
 *  list with history, the manual second decode, and the
 *  candidate loop with the frequency and dupe gates.
 *  Single-decode mode stops after the top decode. File
 *  output stays out; history passes through the caller. */

/** Largest input span in samples, 300 s at 12 kHz. */
#define WSJTX_Q65SLOT_NMAX 3600000

/** Accepted-decode callback. Mirrors the upstream slot
 *  callback: nutc tags the period, snr1 carries the sync
 *  SNR, nsnr the reported integer SNR, dt and freq the
 *  estimates, snr2 the dB SNR report, decoded 37 message
 *  chars plus a null, idec the decode flag, nused the
 *  averaged periods. */
typedef void (*wsjtx_q65slot_cb)(void *ctx, int nutc, float snr1,
    int nsnr, float dt, float freq, float snr2,
    const char decoded[WSJTX_Q65DECODE_MSG + 1], int idec,
    int nused, int ntrperiod);

/** Per-candidate attempt report. f0, xdt, and snr1 echo the
 *  candidate; tried marks the gate pass. On a pass, jpk0,
 *  f1, xdt1, snr2, idec, ibw, irc, the best triple, and
 *  dat4 take the refinement outputs, with snr2 and dat4
 *  carried over from the running decode on failure. On a
 *  gate skip the outputs stay zero. */
typedef struct {
    int icand;
    float f0;
    float xdt;
    float snr1;
    int tried;
    int jpk0;
    float f1;
    float xdt1;
    float snr2;
    int idec;
    int ibw;
    int irc;
    int idfbest;
    int idtbest;
    int ndistbest;
    int dat4[WSJTX_Q65DECODE_DAT4];
} wsjtx_q65slot_cand_t;

/** Per-candidate report callback. Shares the decode
 *  callback context. NULL to skip. The top fallback
 *  refinement, when it runs, reports as candidate zero. */
typedef void (*wsjtx_q65slot_cand_cb)(void *ctx,
    const wsjtx_q65slot_cand_t *cand);

/** Slot decode options. ntrperiod takes 15, 30, 60, 120,
 *  or 300; nsubmode 0-4 for A-E; ndepth low bits 1-3 with
 *  bit 16 enabling averaged decodes and bit 128 the
 *  in-tolerance average clear; max_drift 0-50 with 50
 *  enabling the drift retry stage. mycall,
 *  hiscall, and hisgrid feed the AP list and masks, NULL
 *  for blank. qsoprogress takes 0-5 for the QSO state;
 *  nonzero lapcqonly forces the CQ type and a single AP
 *  pass. clearave wipes the running averages. nonzero
 *  single_decode skips the candidate loop. ncontest takes
 *  -1 through 7 for the contest selection with 1 running
 *  the contest list and history; callers with ncallers feed
 *  the contest history and hist_now stamps it as unix
 *  seconds with 0 keeping every entry. nonzero lagain runs
 *  the manual second decode. */
typedef struct {
    int ntrperiod;
    int nsubmode;
    int nfqso;
    int ntol;
    int ndepth;
    int nfa;
    int nfb;
    int nutc;
    int max_drift;
    int clearave;
    float emedelay;
    const char *mycall;
    const char *hiscall;
    const char *hisgrid;
    int qsoprogress;
    int lapcqonly;
    int single_decode;
    int ncontest;
    int lagain;
    const wsjtx_q65ap_caller_t *callers;
    int ncallers;
    long hist_now;
} wsjtx_q65slot_opts_t;

/** Slot workspace. Holds the stage workspaces, the
 *  analytic signal, and the running averages. */
typedef struct wsjtx_q65slot wsjtx_q65slot_t;

/** Allocate a workspace. Returns NULL on failure. */
wsjtx_q65slot_t *wsjtx_q65slot_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_q65slot_free(wsjtx_q65slot_t *s);

/** Analytic signal at half rate: forward transform of the
 *  scaled input, brick-wall to 3 kHz, inverse transform
 *  of the kept half. c00 takes npts / 2 samples. Returns
 *  0 on success, -1 on allocation failure. */
int wsjtx_q65slot_ana64(const int16_t *iwave, int npts,
    wsjtx_complex_f *c00);

/** Spread loop bounds and iteration cap for the tone
 *  spacing and depth. */
void wsjtx_q65slot_spread(int mode_q65, int ndepth, int *ibwa,
    int *ibwb, int *maxiters);

/** T/R sequence parity for the UTC tag and period. */
int wsjtx_q65slot_iseq(int nutc, int ntrperiod);

/** Run one slot decode over exactly ntrperiod * 12000
 *  input samples. Fires the callback per accepted decode
 *  and the report callback per candidate. Returns 0 on
 *  success, -1 on bad options or allocation failure. */
int wsjtx_q65slot_decode(wsjtx_q65slot_t *s, const int16_t *iwave,
    int npts, const wsjtx_q65slot_opts_t *opts,
    wsjtx_q65slot_cb cb, wsjtx_q65slot_cand_cb cand_cb,
    void *ctx);

/** Combined averaging counts from the last decode. */
int wsjtx_q65slot_navg0(const wsjtx_q65slot_t *s);

/** Sequence parity of the last decode. */
int wsjtx_q65slot_last_iseq(const wsjtx_q65slot_t *s);

/** Nonzero when the last decode computed the analytic
 *  signal. */
int wsjtx_q65slot_c00_ready(const wsjtx_q65slot_t *s);

/** Analytic signal from the last decode, or NULL when it
 *  was not computed. */
const wsjtx_complex_f *wsjtx_q65slot_c00(
    const wsjtx_q65slot_t *s);

/** Dupe-gated decodes from the last decode. */
int wsjtx_q65slot_ndupe(const wsjtx_q65slot_t *s);

/** Top sync decode flag, frequency, time offset, and SNR
 *  from the last decode. */
int wsjtx_q65slot_top_idec(const wsjtx_q65slot_t *s);
float wsjtx_q65slot_top_f0(const wsjtx_q65slot_t *s);
float wsjtx_q65slot_top_xdt(const wsjtx_q65slot_t *s);
float wsjtx_q65slot_top_snr1(const wsjtx_q65slot_t *s);

/** Candidate count and entries from the last decode. */
int wsjtx_q65slot_ncand(const wsjtx_q65slot_t *s);
const wsjtx_q65sync_cand_t *wsjtx_q65slot_cands(
    const wsjtx_q65slot_t *s);

/** Contest history count and entries after the last
 *  decode, empty unless it ran with ncontest 1. */
int wsjtx_q65slot_ncallers(const wsjtx_q65slot_t *s);
const wsjtx_q65ap_caller_t *wsjtx_q65slot_callers(
    const wsjtx_q65slot_t *s);

/** Contest sync-frequency count and list after the last
 *  decode. Only a non-lagain Q65-60A contest decode fills
 *  the list, with every candidate not already decoded at
 *  or near its frequency; other decodes report zero
 *  entries. The count ranges 0 to 20. */
int wsjtx_q65slot_nqf_n(const wsjtx_q65slot_t *s);
const int *wsjtx_q65slot_nqf(const wsjtx_q65slot_t *s);

/** Full-AP list codeword count built by the last decode. */
int wsjtx_q65slot_ncw(const wsjtx_q65slot_t *s);

#endif
