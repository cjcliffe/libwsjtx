/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_SYNTH_H
#define WSJTX_SYNTH_H

/** Procedural test signals, shared by the oracle wav generator and
 *  the test suite so both sides render identical samples. */

#include <stdint.h>
#include <wsjtx/complex.h>
#include <wsjtx/jt65code.h>

/** Samples per generated wav, 52 s at 12 kHz. */
#define WSJTX_SYNTH_N 624000

/** Pure tone at f Hz, amplitude a. Writes WSJTX_SYNTH_N
 *  samples; out must hold them all. */
void wsjtx_synth_tone(float f, float a, int16_t *out);

/** LCG noise from seed. Writes WSJTX_SYNTH_N samples; out
 *  must hold them all. */
void wsjtx_synth_noise(uint32_t seed, int16_t *out);

/** LCG noise from seed, first n samples only. The prefix
 *  matches wsjtx_synth_noise sample for sample. */
void wsjtx_synth_noisen(uint32_t seed, int16_t *out, int n);

/** Full JT65 transmission of msg at f0 Hz, honest snrdb, starting
 *  at xdt + 1.0 s with drift Hz/min and LCG noise from seed.
 *  mode65 (1, 2, 4) scales the tone spacing. A two- or
 *  three-letter RO/RRR/73 message renders shorthand tones. */
void wsjtx_synth_jt65(wsjtx_jt65code_t *code, const char *msg, float f0,
    float snrdb, float xdt, float drift, uint32_t seed, int mode65,
    int16_t *out);

/** Unweighted average of two independent JT65 renders. Levels are
 *  uncalibrated; the mix exercises the multi-candidate path. */
void wsjtx_synth_jt65mix(wsjtx_jt65code_t *code, const char *msg1, float f1,
    float snr1, const char *msg2, float f2, float snr2, uint32_t seed,
    int16_t *out);

/** Full Q65 transmission from 85 channel tones at f0 Hz, honest
 *  snrdb, starting at xdt + 0.5 s (periods to 30 s) or xdt +
 *  1.0 s with drift f1 Hz/min and LCG noise from seed.
 *  ntrperiod is 15, 30, 60, 120, or 300; mode65 (1, 2, 4, 8,
 *  16) scales the tone spacing. out holds ntrperiod * 12000
 *  samples. snrdb at 90 or more renders signal only at full
 *  scale, matching the oracle simulator convention. */
void wsjtx_synth_q65(const int *itone, int ntrperiod, int mode65,
    float f0, float snrdb, float xdt, float f1, int nstp,
    uint32_t seed, int16_t *out);

/** Unweighted average of two independent Q65 renders from tone
 *  tables at f1/f2 Hz with honest snr1/snr2. xdt, drift, and
 *  nstp are zero; seeds are seed and seed ^ 0x9e3779b9. out
 *  holds ntrperiod * 12000 samples. */
void wsjtx_synth_q65mix(const int *itone1, float f1, float snr1,
    const int *itone2, float f2, float snr2, int ntrperiod, int mode65,
    uint32_t seed, int16_t *out);

/** Render one 15 s FT8 period (180000 samples) from 79 channel
 *  tones: GFSK pulse shaping with BT 2.0, table lookup,
 *  envelope ramps, placement at xdt past the half-second
 *  start, unit-variance noise, gain 100, or peak-normalized
 *  when snrdb exceeds 90. */
#define WSJTX_SYNTH_FT8N 180000
void wsjtx_synth_ft8(const int *itone, float f0, float snrdb,
    float xdt, uint32_t seed, int16_t *out);

/** Two-signal FT8 mix: render each pair at half scale and add.
 *  Each render gets its own noise realization. */
void wsjtx_synth_ft8mix(const int *itone1, float f1, float snr1,
    const int *itone2, float f2, float snr2, uint32_t seed,
    int16_t *out);

/** Render one FT4 period (72576 samples) from 103 channel
 *  tones: GFSK pulse shaping with BT 1.0, table lookup,
 *  full-symbol envelope ramps, placement at xdt past the
 *  half-second start, unit-variance noise, gain 100, or
 *  peak-normalized when snrdb exceeds 90. */
#define WSJTX_SYNTH_FT4N 72576
void wsjtx_synth_ft4(const int *itone, float f0, float snrdb,
    float xdt, uint32_t seed, int16_t *out);

/** Two-signal FT4 mix: render each pair at half scale and add.
 *  Each render gets its own noise realization. */
void wsjtx_synth_ft4mix(const int *itone1, float f1, float snr1,
    const int *itone2, float f2, float snr2, uint32_t seed,
    int16_t *out);

/** JT9-1 symbol count and samples per symbol at 12 kHz. */
#define WSJTX_SYNTH_JT9NSYM 85
#define WSJTX_SYNTH_JT9NSPS 6912

/** Render one JT9-1 period (WSJTX_SYNTH_N samples) from 85
 *  channel tones, values 0-8: phase-continuous 9-FSK at
 *  f0 Hz, honest snrdb, starting at xdt + 1.0 s with
 *  drift Hz/min and LCG noise from seed. snrdb at 90 or
 *  more renders signal only at full scale, matching the
 *  oracle simulator convention. */
void wsjtx_synth_jt9(const int *itone, float f0, float snrdb,
    float xdt, float drift, uint32_t seed, int16_t *out);

/** Two-signal JT9 mix: render each pair at half scale and
 *  add. Each render gets its own noise realization. */
void wsjtx_synth_jt9mix(const int *itone1, float f1, float snr1,
    const int *itone2, float f2, float snr2, uint32_t seed,
    int16_t *out);

/** Wideband JT9 render: same as wsjtx_synth_jt9 with the
 *  tone spacing multiplied by 2**nsub. */
void wsjtx_synth_jt9w(const int *itone, float f0, float snrdb,
    float xdt, float drift, int nsub, uint32_t seed,
    int16_t *out);

/** FST4 symbol count. Renders take nsec of 15, 30, 60,
 *  120, 300, 900, or 1800 with caller-provided output of
 *  nsec * 12000 samples. */
#define WSJTX_SYNTH_FST4NSYM 160

/** Render one FST4 period from 160 channel tones, values
 *  0-3: GFSK pulse shaping with BT 2.0, table lookup,
 *  quarter-symbol envelope ramps, placement at xdt past
 *  the one-second start (half-second for 15 s),
 *  unit-variance noise, gain 100, or peak-normalized
 *  when snrdb exceeds 90. */
void wsjtx_synth_fst4(const int *itone, int nsec, float f0,
    float snrdb, float xdt, uint32_t seed, int16_t *out);

/** Two-signal FST4 mix: render each pair at half scale and
 *  add. Each render gets its own noise realization. */
void wsjtx_synth_fst4mix(const int *itone1, int nsec, float f1,
    float snr1, const int *itone2, float f2, float snr2,
    uint32_t seed, int16_t *out);

/** WSPR symbol count, samples per symbol at 12 kHz, and
 *  capture length in samples. */
#define WSJTX_SYNTH_WSPRNSYM 162
#define WSJTX_SYNTH_WSPRNSPS 8192
#define WSJTX_SYNTH_WSPRN (114 * 12000)
#define WSJTX_SYNTH_WSPR15N (8 * 114 * 12000)

/** Render one WSPR capture (WSJTX_SYNTH_WSPRN samples)
 *  from 162 channel tones, values 0-3: phase-continuous
 *  4-FSK at f0 Hz, honest snrdb, starting at xdt + 2.0 s
 *  with drift Hz/min and LCG noise from seed. snrdb at
 *  90 or more renders
 *  signal only at full scale, matching the oracle
 *  simulator convention. */
void wsjtx_synth_wspr(const int *itone, float f0, float snrdb,
    float xdt, float drift, uint32_t seed, int16_t *out);

/** Two-signal WSPR mix: render each pair at half scale
 *  and add. Each render gets its own noise realization. */
void wsjtx_synth_wsprmix(const int *itone1, float f1, float snr1,
    const int *itone2, float f2, float snr2, uint32_t seed,
    int16_t *out);

/** Render one WSPR-15 capture (WSJTX_SYNTH_WSPR15N
 *  samples): the 4-FSK stretched eightfold about
 *  1612.5 Hz. f0 and drift carry effective units,
 *  matching the two-minute render; xdt stays in real
 *  seconds past the nominal start. */
void wsjtx_synth_wspr15(const int *itone, float f0, float snrdb,
    float xdt, float drift, uint32_t seed, int16_t *out);

/** JT4 symbol count and samples per symbol at 12 kHz. */
#define WSJTX_SYNTH_JT4NSYM 206
#define WSJTX_SYNTH_JT4NSPS 2742

/** Render one JT4 frame (WSJTX_SYNTH_N samples) from 206
 *  channel tones, values 0-3: phase-continuous 4-FSK at
 *  f0 Hz, honest snrdb, starting at xdt + 1.0 s with
 *  drift Hz/min and LCG noise from seed. nsubmode 0-6
 *  selects submodes A-G. snrdb at 90 or more renders
 *  signal only at full scale, matching the oracle
 *  simulator convention. */
void wsjtx_synth_jt4(const int *itone, int nsubmode, float f0,
    float snrdb, float xdt, float drift, uint32_t seed,
    int16_t *out);

/** MSK144 capture length, bits per frame, and samples
 *  per bit at 12 kHz. */
#define WSJTX_SYNTH_MSK144N (15 * 12000)
#define WSJTX_SYNTH_MSK144NSYM 144
#define WSJTX_SYNTH_MSK144NSPS 6

/** Render one MSK144 capture (WSJTX_SYNTH_MSK144N
 *  samples) with nframes back-to-back frames from 144
 *  channel bits, values 0-1: phase-continuous MSK at
 *  f0 Hz plus or minus 500 Hz, honest snrdb, starting
 *  at xdt + 1.0 s with LCG noise from seed. snrdb at
 *  90 or more renders signal only at full scale. */
void wsjtx_synth_msk144(const int *itone, int nframes,
    float f0, float snrdb, float xdt, uint32_t seed,
    int16_t *out);

#define WSJTX_SYNTH_ECHON (6 * 4096)
#define WSJTX_SYNTH_ECHONSPS 4096

/** Render one EchoCall capture (WSJTX_SYNTH_ECHON
 *  samples) with six tones from itone channel
 *  symbols, values 0-36, at f0 plus fdop Hz plus
 *  symbol times ndf, honest snrdb, with LCG noise
 *  from seed scaled to rms 100, and the parameter
 *  block up front. snrdb at 90 or more renders
 *  signal only at full scale. */
void wsjtx_synth_echo(const int *itone, float f0, float fdop,
    float snrdb, int ndf, float fspread, uint32_t seed,
    int16_t *out);

#define WSJTX_SYNTH_JTTYNSPS 384
#define WSJTX_SYNTH_JTTYFRAME 59

/** Render JTTY 4-GFSK with BT 2.0 from nsym channel
 *  tones, values 0-3, at nsps samples per symbol and
 *  f0 Hz with honest snrdb: cosine ramps over the
 *  first and last nsps/8 samples, the wave placed
 *  xdt seconds into nout samples of LCG noise from
 *  seed scaled to rms 100, or peak-normalized when
 *  snrdb reaches 90. */
void wsjtx_synth_jtty(const int *itone, int nsym, int nsps,
    float f0, float snrdb, float xdt, uint32_t seed,
    int16_t *out, int nout);
/** Render JTTY 4-GFSK with BT 2.0 as complex baseband
 *  at 6000 Sa/s from nsym tones, values 0-3, at nss
 *  samples per symbol with honest snrdb: cosine ramps
 *  over the first and last nss/8 samples, the wave
 *  placed xdt seconds in with fractional-sample pulse
 *  timing into nout samples of complex LCG noise from
 *  seed scaled to rms 100, or peak-normalized when
 *  snrdb reaches 90. */
void wsjtx_synth_jttybb(const int *itone, int nsym, int nss,
    float snrdb, float xdt, uint32_t seed,
    wsjtx_complex_f *out, int nout);

/** Sum of nsegs independent JTTY renders, each with its
 *  own tone table, length, frequency, honest snrdb,
 *  placement, and noise from seed stepped by segment.
 *  Clips to int16. Zero segments render pure noise. */
void wsjtx_synth_jttymix(const int **tones, const int *nsyms,
    int nsegs, int nsps, const float *f0, const float *snrdb,
    const float *xdt, uint32_t seed, int16_t *out, int nout);

#define WSJTX_SYNTH_MSK40NSYM 40

/** Render one MSK144 capture with nframes back-to-back
 *  40-bit short frames from 40 channel bits, values
 *  0-1, otherwise like the long frames. */
void wsjtx_synth_msk40(const int *itone, int nframes,
    float f0, float snrdb, float xdt, uint32_t seed,
    int16_t *out);

/** JS8 symbol count. Renders take nsubmode 0, 1, 2, 4, or
 *  8 with caller-provided output of ntxdur * 12000
 *  samples. */
#define WSJTX_SYNTH_JS8NSYM 79

/** Render one JS8 transmission from 79 channel tones,
 *  values 0-7: abrupt phase-continuous 8-FSK at f0 Hz,
 *  honest snrdb, starting at xdt past the submode start
 *  delay with LCG noise from seed. snrdb at 90 or more
 *  renders signal only at full scale, matching the
 *  oracle simulator convention. */
void wsjtx_synth_js8(const int *itone, int nsubmode, float f0,
    float snrdb, float xdt, uint32_t seed, int16_t *out,
    int nout);

/** Two-signal JS8 mix: render each pair at half scale and
 *  add. Each render gets its own noise realization. */
void wsjtx_synth_js8mix(const int *itone1, int nsubmode, float f1,
    float snr1, const int *itone2, float f2, float snr2,
    uint32_t seed, int16_t *out, int nout);

#endif
