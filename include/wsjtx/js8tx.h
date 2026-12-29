// Copyright (c) Charles J. Cliffe
// SPDX-License-Identifier: GPL-2.0+
#ifndef WSJTX_JS8TX_H
#define WSJTX_JS8TX_H

/* JS8 transmit chain ported from the js8call v2.3.1 C++
 * Modulator and JS8::encode. Tones are in the live
 * on-air order. The modulator emits one fewer sample
 * than the oracle, which reads past its tone array for
 * a final garbage-toned sample. */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Encode 12 wire-alphabet characters plus the 3
 * frame-type bits into 79 channel tones for the
 * submode (0, 1, 2, 4, or 8). Returns 0 with the
 * tones, -1 on a bad character or submode. */
int wsjtx_js8tx_encode(const char frame[12], int i3,
    int submode, int tones[79]);

/* Modulated sample count at 48000 Hz, 0 on a bad
 * submode. */
int wsjtx_js8tx_nsamples(int submode);

/* Modulate tones at the audio frequency into int16
 * samples at 48000 Hz. Returns 0, -1 on a bad
 * submode or past cap. */
int wsjtx_js8tx_modulate(int submode, const int tones[79],
    double freq, int16_t *out, size_t cap);

#ifdef __cplusplus
}
#endif
#endif
