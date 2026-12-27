/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_MSK144LPD_H
#define WSJTX_MSK144LPD_H

#include <wsjtx/complex.h>
#include <wsjtx/jt77code.h>

/** MSK144 long-ping decoder (the upstream short-ping
 *  decoder): squared-spectrum tone detector,
 *  candidate picker, long sync search, and frame
 *  decode. */

/** Long frame length and message length. */
#define WSJTX_MSK144LPD_NSPM 864
#define WSJTX_MSK144LPD_MSG_LEN 37

/** Long-ping workspace. Holds the detector buffers
 *  and the owned sync and demodulator workspaces. */
typedef struct wsjtx_msk144lpd wsjtx_msk144lpd_t;

/** Allocate a workspace. Returns NULL on failure. */
wsjtx_msk144lpd_t *wsjtx_msk144lpd_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_msk144lpd_free(wsjtx_msk144lpd_t *l);

/** Long-ping decode over n analytic samples: detect
 *  candidates, sync, demodulate, and decode each one.
 *  msgreceived takes 38 bytes (37 plus NUL, blanks on
 *  failure); softbits takes 144 soft symbols, zeros on
 *  failure; nsuccess takes 1 on decode. fret, tret,
 *  and navg take the frequency, time, and average
 *  count on success, zeros else. */
void wsjtx_msk144lpd_decode(wsjtx_msk144lpd_t *l,
    wsjtx_jt77code_t *code, const wsjtx_complex_f *cbig,
    int n, int ntol, int *nsuccess, char *msgreceived,
    float fc, float *fret, float *tret, int *navg,
    wsjtx_complex_f *ct, float *softbits);

#endif
