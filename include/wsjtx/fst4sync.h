/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_FST4SYNC_H
#define WSJTX_FST4SYNC_H

#include <stdint.h>
#include <wsjtx/complex.h>

/** FST4 sync search: noise blanking, the big FFT, the
 *  CLEAN candidate finder, spectral downsampling, the
 *  two-stage sync search, and candidate dedupe with
 *  near-receiver reorder. Mirrors the sync stages of
 *  fst4_decode plus blanker. */

#define WSJTX_FST4SYNC_MAXCAND 200

/** Sync candidate: finder frequency in Hz, rough SNR
 *  estimate, synced frequency, synced start sample,
 *  sync metric, and noise baseline at the finder
 *  frequency. */
typedef struct {
    float freq;
    float detmet;
    float fc_sync;
    int isbest;
    float sbest;
    float sbase;
} wsjtx_fst4sync_cand_t;

typedef struct wsjtx_fst4sync wsjtx_fst4sync_t;

wsjtx_fst4sync_t *wsjtx_fst4sync_alloc(void);
void wsjtx_fst4sync_free(wsjtx_fst4sync_t *s);

/** Set the T/R period, the noise-window edges and QSO
 *  frequency in Hz, single-decode mode, and the EME
 *  delay in seconds. Needs one of the seven upstream
 *  periods. Returns 0 on success, -1 on a bad period. */
int wsjtx_fst4sync_setup(wsjtx_fst4sync_t *s, int ntrperiod,
    int nfa, int nfb, int nfqso, int single_decode,
    float emedelay);

/** Full search over nfft1 input samples with the given
 *  blanker percentage. Needs setup. */
void wsjtx_fst4sync_search(wsjtx_fst4sync_t *s,
    const int16_t *iwave, int npct);

/** Full search with the blanker-loop near gate: with a
 *  nonzero blanker percentage, candidates farther than
 *  ntol Hz from nfqso skip syncing and drop out. Needs
 *  setup. Serves the looping slot schedule; fixed
 *  schedules use the plain search. */
void wsjtx_fst4sync_search_loop(wsjtx_fst4sync_t *s,
    const int16_t *iwave, int npct, int ntol);

/** Candidate count and list. */
int wsjtx_fst4sync_ncand(const wsjtx_fst4sync_t *s);
const wsjtx_fst4sync_cand_t *wsjtx_fst4sync_cands(
    const wsjtx_fst4sync_t *s);

/** Downconvert and downsample a slice of the big FFT
 *  centered on fc into nfft2 baseband samples. Needs a
 *  search. Serves the demodulator loop. */
void wsjtx_fst4sync_downsample(wsjtx_fst4sync_t *s, float fc,
    wsjtx_complex_f *c2);

/** Framing parameters for the slot loop. */
int wsjtx_fst4sync_nfft1(const wsjtx_fst4sync_t *s);
int wsjtx_fst4sync_nfft2(const wsjtx_fst4sync_t *s);
int wsjtx_fst4sync_nsps(const wsjtx_fst4sync_t *s);
int wsjtx_fst4sync_nss(const wsjtx_fst4sync_t *s);
int wsjtx_fst4sync_ndown(const wsjtx_fst4sync_t *s);
int wsjtx_fst4sync_nspsec(const wsjtx_fst4sync_t *s);
float wsjtx_fst4sync_baud(const wsjtx_fst4sync_t *s);
float wsjtx_fst4sync_fs2(const wsjtx_fst4sync_t *s);
float wsjtx_fst4sync_sigbw(const wsjtx_fst4sync_t *s);

#endif
