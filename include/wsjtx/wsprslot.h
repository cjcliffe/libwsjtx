/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_WSPRSLOT_H
#define WSJTX_WSPRSLOT_H

/** WSPR slot decode: single-candidate decode plus the
 *  multi-pass candidate loop with block and jitter
 *  retries, subtraction, duplicate suppression, and
 *  the decode report. */

#include <wsjtx/wsprcode.h>
#include <wsjtx/wsprdecode.h>
#include <wsjtx/wsprdemod.h>
#include <wsjtx/wsprsync.h>

/** Complex input samples per decode, largest candidate
 *  list, and largest report. */
#define WSJTX_WSPRSLOT_NMAX 46080
#define WSJTX_WSPRSLOT_MAXCAND 200
#define WSJTX_WSPRSLOT_MAXDEC 50

/** Slot workspace. Holds the sync workspace, the hash
 *  tables, and scratch. */
typedef struct wsjtx_wsprslot wsjtx_wsprslot_t;

/** Single-candidate decode result. symbols holds the
 *  last attempt for the recount. */
typedef struct {
    int decoded;
    int noprint;
    int osd;
    char message[23];
    char callsign[13];
    unsigned int metric, cycles;
    int nhardmin, jitter, blocksize, bitmetric;
    unsigned char symbols[162];
} wsjtx_wsprslot_one_t;

/** Accepted-decode callback. message points at the
 *  NUL-terminated report text. */
typedef void (*wsjtx_wsprslot_cb)(void *ctx, float sync,
    float snr, float dt, double freq, const char *message,
    float drift, int ipass, int blocksize, int jitter,
    int decodetype, int nhardmin, unsigned int cycles,
    unsigned int metric);

/** Per-pass search report. ca holds ncand merged
 *  rows; npk counts the pre-merge peaks. */
typedef void (*wsjtx_wsprslot_pass_cb)(void *ctx, int ipass,
    int npk, int ncand, const wsjtx_wsprsync_cand_t *ca);

/** Slot decode options. npasses runs 1 to 3 search
 *  passes, later passes re-searching past subtracted
 *  signals. pass_cb is optional progress reporting,
 *  NULL to skip. hash_calls and hash_grids seed the
 *  tables with hash_n entries; NULL and 0 run
 *  unseeded. */
typedef struct {
    float fmin;
    float fmax;
    double dialfreq;
    double dialerr;
    int npasses;
    int subtraction;
    int more;
    int stack;
    int ndepth;
    int quick;
    int verbose;
    int wspr15;
    unsigned int maxcycles;
    float bias;
    wsjtx_wsprslot_pass_cb pass_cb;
    const char **hash_calls;
    const char **hash_grids;
    int hash_n;
} wsjtx_wsprslot_opts_t;

/** Allocate a workspace. Returns NULL on failure. */
wsjtx_wsprslot_t *wsjtx_wsprslot_alloc(void);

/** Allocate a 15-minute workspace. Returns NULL on
 *  failure. */
wsjtx_wsprslot_t *wsjtx_wsprslot_alloc15(void);

/** Release a workspace. NULL-safe. */
void wsjtx_wsprslot_free(wsjtx_wsprslot_t *s);

/** Decode the candidate: block loop with shift jitter,
 *  sequential decode with OSD retry, and message
 *  recovery into the given tables. nblocksize runs 1
 *  to 4 retries, stack selects the Jelinek decoder,
 *  ndepth at 0 and up enables OSD, and quick stops
 *  after the first jitter. */
void wsjtx_wsprslot_oneshot(wsjtx_wsprslot_t *s,
    const float *idat, const float *qdat, int npoints,
    const wsjtx_wsprsync_cand_t *cand, char *hashtab,
    char *loctab, int nblocksize, int stack, int ndepth,
    int quick, unsigned int maxcycles, float bias,
    wsjtx_wsprslot_one_t *one);

/** Run the decode over fmin..fmax Hz. Fires the
 *  callback per accepted decode in frequency order.
 *  Subtraction mutates the input. */
void wsjtx_wsprslot_decode(wsjtx_wsprslot_t *s, float *idat,
    float *qdat, int npoints,
    const wsjtx_wsprslot_opts_t *opts, wsjtx_wsprslot_cb cb,
    void *ctx);

/** Subtract the channel symbols at the estimates from
 *  the input. chsym holds 162 tone values. */
void wsjtx_wsprslot_subtract(wsjtx_wsprslot_t *s, float *idat,
    float *qdat, int npoints, float f0, int shift0,
    float drift0, const unsigned char *chsym);

/** Clear the workspace hash tables. */
void wsjtx_wsprslot_clear_tables(wsjtx_wsprslot_t *s);

/** Seed one table entry. Calls past 12 chars and grids
 *  past 4 are ignored. */
void wsjtx_wsprslot_seed(wsjtx_wsprslot_t *s,
    const char *call, const char *grid);

/** Read back the workspace tables. */
void wsjtx_wsprslot_tables(wsjtx_wsprslot_t *s,
    char **hashtab, char **loctab);

#endif
