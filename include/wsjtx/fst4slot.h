/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_FST4SLOT_H
#define WSJTX_FST4SLOT_H

/** FST4 full-slot decode: the blanker schedule loop, the
 *  candidate loop with time jitter and block retries,
 *  a-priori passes by QSO state, duplicate suppression,
 *  and the decode callback. Covers the single-shot disk
 *  path in message and weak-signal modes; the plotspec
 *  Doppler report and the statistics file stay out.
 *  The seen-calls file stays out too: the caller seeds
 *  the working set through the options and reads the
 *  learned set back through the accessors. */

#include <stdint.h>

/** Duplicate-message list length. */
#define WSJTX_FST4SLOT_MAXDEC 100

/** Weak-signal seen-calls working set length. */
#define WSJTX_FST4SLOT_MAXWCALLS 100

/** Weak-signal seen-call entry length, terminator
 *  excluded. */
#define WSJTX_FST4SLOT_WCALLEN 20

/** Slot workspace. */
typedef struct wsjtx_fst4slot wsjtx_fst4slot_t;

/** Slot options. Calls are NUL-terminated, NULL for
 *  blank. iwspr selects the weak-signal mode, where
 *  nfa and nfb give way to an nfqso/ntol window and
 *  the lapcqonly and single-decode flags have no
 *  effect. lprinthash22 prints hash decodes numerically
 *  there. seen seeds the weak-signal seen-calls working
 *  set: leading blanks stripped, entries past 20
 *  characters truncated, the list cut at the first
 *  blank entry and capped at MAXWCALLS. NULL with
 *  nseen zero seeds nothing. */
typedef struct {
    int nutc, nqso, nfa, nfb, nfqso, ndepth, ntrperiod;
    int nexp, ntol, lapcqonly;
    float emedelay;
    const char *mycall, *hiscall;
    int iwspr, lprinthash22;
    const char *const *seen;
    int nseen;
} wsjtx_fst4slot_opts_t;

/** Accepted-decode callback. msg holds 37 characters
 *  plus a terminator. sync carries the finder rough
 *  SNR; upstream passes an uninitialized slot there.
 *  w50 is 0 without the Doppler report, which stays
 *  out; upstream leaves it uninitialized then. */
typedef void (*wsjtx_fst4slot_cb)(void *ctx, int nutc,
    float sync, int nsnr, float xdt, float freq,
    const char msg[38], int nap, float qual, int ntrperiod,
    float fmid, float w50);

/** Per-candidate report: blanker loop index, candidate
 *  number, and the winning try, or the last try reaching
 *  the gate with a blank message when nothing won.
 *  itry is 0 when no try reached the gate. msg holds 37
 *  characters plus a terminator. */
typedef struct {
    int inb, icand, ijitter, itry, iaptype, ntype, nhard;
    char msg[38];
} wsjtx_fst4slot_rep_t;

/** Per-candidate callback. NULL for none. */
typedef void (*wsjtx_fst4slot_rep_cb)(void *ctx,
    const wsjtx_fst4slot_rep_t *rep);

/** Allocate a workspace. NULL on failure. */
wsjtx_fst4slot_t *wsjtx_fst4slot_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_fst4slot_free(wsjtx_fst4slot_t *s);

/** Required input samples for a period, or -1 on a bad
 *  period. */
int wsjtx_fst4slot_nmax(int ntrperiod);

/** Decode one slot. iwave holds nmax(ntrperiod) int16
 *  samples. Past 100 accepted messages the duplicate
 *  list stops growing; upstream overruns it there.
 *  Each call re-seeds the seen-calls working set from
 *  the options; upstream accumulates its set across
 *  calls and spills it to its seen-calls file. New
 *  calls learned past a full set drop the oldest entry.
 *  Returns 0 on success, -1 on bad options or
 *  allocation failure. */
int wsjtx_fst4slot_decode(wsjtx_fst4slot_t *s,
    const int16_t *iwave, const wsjtx_fst4slot_opts_t *opts,
    wsjtx_fst4slot_cb cb, wsjtx_fst4slot_rep_cb rep_cb,
    void *ctx);

/** Seen-calls working set length after the last decode,
 *  or -1 on a NULL workspace. */
int wsjtx_fst4slot_nwcalls(const wsjtx_fst4slot_t *s);

/** NUL-terminated working set entry, or NULL when out
 *  of range. Entries stay valid until the next decode. */
const char *wsjtx_fst4slot_wcall(const wsjtx_fst4slot_t *s,
    int i);

#endif
