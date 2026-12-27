/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_MOD_H
#define WSJTX_MOD_H

#include <wsjtx/complex.h>

/** TX modulators: channel tones to waveform. The
 *  classic pulse-table GFSK renders follow the
 *  generator routines; the FSK paints follow the
 *  coherent-phase painters. Tables rebuild per
 *  call; the cosine table is shared in the
 *  workspace. */

typedef struct wsjtx_mod wsjtx_mod_t;

/** Allocate a modulator workspace. Returns NULL on
 *  failure. */
wsjtx_mod_t *wsjtx_mod_alloc(void);

/** Release a modulator. NULL-safe. */
void wsjtx_mod_free(wsjtx_mod_t *m);

/** Gaussian frequency pulse at BT and t. */
float wsjtx_mod_gfsk_pulse(float bt, float t);

/** FT8 wave: BT 2.0, dummy edge symbols, eighth
 *  symbol ramps. Tones are nsym entries 0-3. Pass
 *  cwave for complex output or wave for real;
 *  exactly one must be non-NULL. nwave samples
 *  are written, at most nsym * nsps. */
void wsjtx_mod_ft8wave(wsjtx_mod_t *m, const int *itone,
    int nsym, int nsps, float fsample, float f0,
    wsjtx_complex_f *cwave, float *wave, int nwave);

/** FT4 wave: BT 1.0, zero-padded edges, full symbol
 *  ramps. Writes (nsym + 2) * nsps samples to the
 *  non-NULL output. */
void wsjtx_mod_ft4wave(wsjtx_mod_t *m, const int *itone,
    int nsym, int nsps, float fsample, float f0,
    wsjtx_complex_f *cwave, float *wave);

/** FST4 wave: BT 2.0, hmod index, quarter symbol
 *  ramps unless shape is 0. Writes nsym * nsps + 1
 *  samples to the non-NULL output; the trailing
 *  sample is always silent. */
void wsjtx_mod_fst4wave(wsjtx_mod_t *m, const int *itone,
    int nsym, int nsps, float fsample, int hmod,
    float f0, int shape, wsjtx_complex_f *cwave,
    float *wave);

/** FSK paint, emit-first order: coherent double
 *  precision phase with sin/cos emit. Tones are
 *  nsym entries; spacing and f0 are in Hz. Pass
 *  cwave for complex output or wave for real;
 *  exactly one must be non-NULL. Writes
 *  nsym * nsps samples. */
void wsjtx_mod_fsk(const int *itone, int nsym, int nsps,
    double fsample, double spacing, double f0,
    wsjtx_complex_f *cwave, float *wave);

/** FSK paint, increment-first order: the streaming
 *  paint loop used on air and in the simulators.
 *  Writes nsym * nsps complex samples. */
void wsjtx_mod_fsk_tx(const int *itone, int nsym,
    int nsps, double fsample, double spacing,
    double f0, wsjtx_complex_f *out);

/** FSK paint with the one-sample-short first symbol
 *  of the JT4, Q65, and MSK simulator loops.
 *  Writes nsym * nsps - 1 complex samples. */
void wsjtx_mod_fsk_q(const int *itone, int nsym,
    int nsps, double fsample, double spacing,
    double f0, wsjtx_complex_f *out);

/** FSK paint with fractional samples per symbol, as
 *  in the JT65 simulator. Returns the samples
 *  written; out must hold nsym * sps + 2. */
int wsjtx_mod_fsk_frac(const int *itone, int nsym,
    double sps, double fsample, double spacing,
    double f0, wsjtx_complex_f *out);

/** Kernel GFSK render, constant-pulse narrow path:
 *  tones are nsym entries; carrier is the angular
 *  step per sample; out takes nframe samples. */
void wsjtx_mod_kernel_render(wsjtx_mod_t *m,
    const int *tones, int nsym, int nss,
    double carrier, wsjtx_complex_f *out, int nframe);

/** Complex raised-cosine ramp over length samples
 *  from start. */
void wsjtx_mod_ramp_c(wsjtx_complex_f *w, int start,
    int length, float denom, float direction);

/** JTTY wave: kernel render with edge ramps. Tones
 *  are nsym entries 0-3; f1 is the audio frequency.
 *  Pass cwave for complex output or wave for real;
 *  exactly one must be non-NULL. Writes
 *  nsym * nss samples. */
void wsjtx_mod_jttywave(wsjtx_mod_t *m, const int *tones,
    int nsym, int nss, float f1,
    wsjtx_complex_f *cwave, float *wave);

#endif
