/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_MSK144SPD_H
#define WSJTX_MSK144SPD_H

#include <wsjtx/complex.h>
#include <wsjtx/jt77code.h>

/** MSK144 short-ping decoder: squared-spectrum tone
 *  detector, candidate picker, short sync search, and
 *  hash-matched short decode. */

/** Short frame length and message length. */
#define WSJTX_MSK144SPD_NSPM 240
#define WSJTX_MSK144SPD_MSG_LEN 37

/** Short-ping workspace. Holds the detector and sync
 *  buffers, the pulse shapes, the sync-word
 *  waveforms, the decoder messages, and the hashed
 *  calls cache. */
typedef struct wsjtx_msk144spd wsjtx_msk144spd_t;

/** Allocate a workspace. Returns NULL on failure. */
wsjtx_msk144spd_t *wsjtx_msk144spd_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_msk144spd_free(wsjtx_msk144spd_t *s);

/** Refresh the short-list hash array from the
 *  identity context's recent calls. nhasharray takes
 *  MAXRECENT by MAXRECENT ints. */
void wsjtx_msk144spd_update_hashes(wsjtx_msk144spd_t *s,
    wsjtx_jt77code_t *code,
    int nhasharray[WSJTX_JT77_MAXRECENT][WSJTX_JT77_MAXRECENT]);

/** Short-ping decode over n analytic samples: detect
 *  candidates, sync, demodulate, and hash-match each
 *  one. mycall and hiscall are NUL-terminated;
 *  nhasharray takes MAXRECENT by MAXRECENT ints;
 *  msgreceived takes 38 bytes (37 plus NUL, blanks on
 *  failure); nsuccess takes 1 for a calls match, 2
 *  for a short-list match, 3 for a hash print, else
 *  0. fret, tret, and navg take the frequency, time,
 *  and average count on success, zeros else. */
void wsjtx_msk144spd_decode(wsjtx_msk144spd_t *s,
    wsjtx_jt77code_t *code, const wsjtx_complex_f *cbig,
    int n, int ntol, const char *mycall, const char *hiscall,
    int bswl,
    const int nhasharray[WSJTX_JT77_MAXRECENT][WSJTX_JT77_MAXRECENT],
    int *nsuccess, char *msgreceived, float fc, float *fret,
    float *tret, int *navg);

#endif
