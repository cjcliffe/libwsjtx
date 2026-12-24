/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_SYNTH_H
#define WSJTX_SYNTH_H

/** Procedural test signals, shared by the oracle wav generator and
 *  the test suite so both sides render identical samples. */

#include <stdint.h>
#include <wsjtx/jt65code.h>

/** Samples per generated wav, 52 s at 12 kHz. */
#define WSJTX_SYNTH_N 624000

/** Pure tone at f Hz, amplitude a. */
void wsjtx_synth_tone(float f, float a, int16_t *out);

/** LCG noise from seed. */
void wsjtx_synth_noise(uint32_t seed, int16_t *out);

/** Full JT65 transmission of msg at f0 Hz, honest snrdb, starting
 *  at xdt + 1.0 s with drift Hz/min and LCG noise from seed.
 *  mode65 (1, 2, 4) scales the tone spacing. */
void wsjtx_synth_jt65(wsjtx_jt65code_t *code, const char *msg, float f0,
    float snrdb, float xdt, float drift, uint32_t seed, int mode65,
    int16_t *out);

/** Unweighted average of two independent JT65 renders. Levels are
 *  uncalibrated; the mix exercises the multi-candidate path. */
void wsjtx_synth_jt65mix(wsjtx_jt65code_t *code, const char *msg1, float f1,
    float snr1, const char *msg2, float f2, float snr2, uint32_t seed,
    int16_t *out);

#endif
