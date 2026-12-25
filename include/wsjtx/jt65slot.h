/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JT65SLOT_H
#define WSJTX_JT65SLOT_H

/** JT65 slot decode: single-signal decode of one candidate plus
 *  the multi-pass candidate loop with averaging, subtraction,
 *  and acceptance gates. Covers a-priori passes, hinted
 *  fallback, single-decode narrowing, and the VHF shorthand
 *  path. */

#include <wsjtx/jt65code.h>
#include <wsjtx/jt65decode.h>
#include <wsjtx/jt65demod.h>
#include <wsjtx/jt65sync.h>

/** Largest input span in samples, 60 s at 12 kHz. */
#define WSJTX_JT65SLOT_NMAX 720000

/** Slot workspace. Holds the stage workspaces and scratch. */
typedef struct wsjtx_jt65slot wsjtx_jt65slot_t;

/** Single-candidate decode result. */
typedef struct {
    float sync2;
    float a[5];
    float dt;
    int nspecial;
    int nsmo;
    wsjtx_jt65decode_result_t dec;
} wsjtx_jt65slot_one_t;

/** Accepted-decode callback. decoded points at 22 characters. */
typedef void (*wsjtx_jt65slot_cb)(void *ctx, float sync, int snr, float dt,
    int freq, int drift, int nflip, float width, const char *decoded,
    int ft, int qual, int nsmo, int nsum, int minsync);

/** Allocate a workspace. Returns NULL on failure. */
wsjtx_jt65slot_t *wsjtx_jt65slot_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_jt65slot_free(wsjtx_jt65slot_t *s);

/** Decode the candidate at freq Hz starting near dt. ref is
 *  the symbol-spectra reference from the same input. nflip
 *  selects the sync pattern; pass 0 to skip. mode65 (1, 2, 4)
 *  selects the submode. ntrials and naggressive tune the
 *  soft-decision search. width carries the VHF line width in
 *  Hz; nonzero bvhf tries shorthand first. ntol is the
 *  shorthand search half-width. hint enables the hinted
 *  fallback, NULL to skip. ap enables the a-priori passes,
 *  NULL to skip. Skipped fields keep the previous call's
 *  values. */
void wsjtx_jt65slot_oneshot(wsjtx_jt65slot_t *s, const float *dd, int npts,
    const float *ref, float freq, float dt, int nflip, int mode65,
    int ntrials, int naggressive, float width, int bvhf, int ntol,
    const wsjtx_jt65hint_opts_t *hint,
    const wsjtx_jt65ap_opts_t *ap, wsjtx_jt65slot_one_t *one);

/** Per-pass search report. ca holds ncand candidates. Shares
 *  the decode callback context. */
typedef void (*wsjtx_jt65slot_pass_cb)(void *ctx, int ipass, int ncand,
    const wsjtx_jt65sync_cand_t *ca);

/** Slot decode options. npts must not exceed the workspace
 *  span. npass runs 1 to 4 search passes, later passes
 *  re-searching past subtracted signals. pass_cb is optional
 *  progress reporting, NULL to skip. navg enables message
 *  averaging across decode calls sharing the workspace:
 *  nutc tags the period, ntol is the frequency window, and
 *  clearave wipes the saved spectra. single_decode narrows
 *  the search to nfqso +/- ntol and stops after the first
 *  display. bvhf enables the VHF path: line-width fit,
 *  single-peak search, and shorthand. hint enables the
 *  hinted fallback inside each decode. ap enables the
 *  a-priori passes inside each decode. */
typedef struct {
    int nf1;
    int nf2;
    int minsync;
    int mode65;
    int ntrials;
    int naggressive;
    int npass;
    wsjtx_jt65slot_pass_cb pass_cb;
    int navg;
    int nutc;
    int ntol;
    int clearave;
    int nfqso;
    int single_decode;
    int bvhf;
    wsjtx_jt65hint_opts_t hint;
    wsjtx_jt65ap_opts_t ap;
} wsjtx_jt65slot_opts_t;

/** Run the decode over nf1..nf2 Hz. Fires the callback per
 *  accepted decode. */
void wsjtx_jt65slot_decode(wsjtx_jt65slot_t *s, const float *dd, int npts,
    const wsjtx_jt65slot_opts_t *opts, wsjtx_jt65slot_cb cb,
    void *ctx);

#endif
