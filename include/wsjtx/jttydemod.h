/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JTTYDEMOD_H
#define WSJTX_JTTYDEMOD_H

#include <wsjtx/complex.h>

/** JTTY payload demodulator: tone correlations
 *  with half-symbol magnitudes. */
typedef struct wsjtx_jttydemod wsjtx_jttydemod_t;

/** Allocate a demodulator for nss samples per
 *  symbol. nss must be positive and even;
 *  returns NULL otherwise. */
wsjtx_jttydemod_t *wsjtx_jttydemod_alloc(int nss);

/** Release a demodulator. NULL-safe. */
void wsjtx_jttydemod_free(wsjtx_jttydemod_t *d);

/** Correlate up to nsym payload symbols from
 *  baseband samples starting at zero-based
 *  payload_start. zsym and zhalf take nsym
 *  groups of four tones, tone fastest. Both
 *  are zeroed first; symbols past the
 *  available count stay zero. A negative start
 *  or a start at or past nsamples zeroes the
 *  outputs. Returns the available count. */
int wsjtx_jttydemod_correlate(wsjtx_jttydemod_t *d,
    const wsjtx_complex_f *samples, int nsamples,
    int payload_start, wsjtx_complex_f *zsym,
    wsjtx_complex_f *zhalf, int nsym);

#endif
