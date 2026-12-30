# libwsjtx

A cross-platform plain-C library port of the digital-mode modems from
[WSJT-X](https://wsjtx.github.io/wsjtx/index.html) (weak-signal communication by K1JT,
G4WJS, K9AN, and the WSJT development team). Unofficial port: the goal is to
keep behavior true to the original authors' intent while making the decoders
easy to embed in new radio projects, including resource-constrained and
non-desktop targets.

## Status

### DSP foundation

`complex`, `fft`, `window`, and `resample` are in place.

### JT65

Submodes A, B, and C decode end to end: message layer,
sync search, AFC and demodulation, message decode, slot
orchestration, subtraction, search passes, message
averaging, hinted passes, single-decode narrowing, VHF
shorthand, and a-priori passes (`jt65code`, `jt65sync`,
`jt65demod`, `jt65decode`, `jt65slot`, `jt65sub`). Try
`tools/jt65decode <file.wav>` on a JT65 recording.

### JT9

Full slots decode end to end, narrow and wideband
submodes: message layer, sync search, per-candidate
demodulation, Fano decode, and slot orchestration
(`jt65code`, `jt9code`, `jt9sync`, `jt9demod`,
`jt9decode`, `jt9slot`). The shared-memory live path
stays out. Try `tools/jt9decode <file.wav>` on a JT9
recording.

### Q65

Submodes A-E decode end to end for 15-300 s periods:
message layer, sync search, demodulation, message decode,
a-priori passes, averaged decodes, single-decode mode,
drift retry, contest handling, lagain decodes, and slot
orchestration (`jt77code`, `q65code`, `q65sync`,
`q65decode`, `q65ap`, `q65slot`). Try `tools/q65decode
<file.wav>` on a Q65 recording.

### FT8

Full slots decode end to end: message codec, sync search,
LDPC decode, per-candidate demodulation, a-priori setup,
subtraction, and slot orchestration (`ft8code`, `ft8sync`,
`ft8decode`, `ft8demod`, `ft8ap`, `ft8sub`, `ft8slot`).
Live early stages, the a7 hint table, and timestamp
bailouts stay out. Try `tools/ft8decode <file.wav>` on an
FT8 recording.

### FT4

Full slots decode end to end: message codec, sync search,
per-candidate demodulation through the shared LDPC core,
a-priori setup, subtraction, and slot orchestration
(`ft4code`, `ft4sync`, `ft4demod`, `ft4ap`, `ft4sub`,
`ft4slot`). Fox and hound operation stays out. Try
`tools/ft4decode <file.wav>` on an FT4 recording.

### FST4

Full slots decode end to end for 15-1800 s periods,
message and FST4W weak-signal modes: message layer,
sync search, demodulation, LDPC decode, a-priori
passes, and slot orchestration (`jt77code`, `fst4code`,
`fst4sync`, `fst4demod`, `fst4decode`, `fst4ap`,
`fst4slot`, `fst4wdecode`). The Doppler report and
file outputs stay out. Try `tools/fst4decode
<file.wav>` on an FST4 recording.

### WSPR

WSPR-2 and WSPR-15 decode end to end: message layer,
sync search, noncoherent demodulation, Fano and stack
sequential decode with the OSD retry, and slot
orchestration (`wsprcode`, `wsprsync`, `wsprdemod`,
`wsprdecode`, `wsprslot`). File outputs, the wisdom
file, and live capture stay out; the hash table
resolves against a caller-provided list. Try
`tools/wsprdecode <file.wav>` on a WSPR recording.

### JT4

Submodes A-G decode end to end: message layer, sync
search, coherent per-width demodulation, Fano decode
with the deep correlative fallback, message
averaging, and slot orchestration (`jt4code`,
`jt4sync`, `jt4demod`, `jt4decode`, `jt4slot`). Timer
output, the average-message file, and live capture
stay out; the deep search resolves against a
caller-provided list. Try `tools/jt4decode
<file.wav>` on a JT4 recording.

### MSK144

Long and short messages decode end to end: message
layer, analytic front end with sync search,
matched-filter demodulation with belief-propagation
decode, long- and short-ping decoders, and block
slot orchestration (`msk144code`, `msk144sync`,
`msk144demod`, `msk144lpd`, `msk144spd`,
`msk144slot`). Signal quality, training, timer and
file output, and live capture stay out; the short
list resolves against the identity context. Try
`tools/msk144decode <file.wav>` on an MSK144
recording.

### Echo

EME echo measurement decodes end to end: message
layer, EchoCall decode with the analytic front end
and tone shift, and slot orchestration with capture
averaging, the SNR estimate, and the quality score
(`echocode`, `echodecode`, `echoslot`). The sleep
call and live capture stay out. Try
`tools/echodecode <file.wav>` on an Echo recording.

### JTTY

Contest QSOs decode end to end: message layer with
exchange profiles, CRC and tail-biting error
control, sync search with peak refinement, payload
demodulation, frame decode with the re-encoded SNR,
and slot orchestration with subtraction, retro
re-sweeps, message assembly, and alias rejection
(`jttycode`, `jttyfec`, `jttysync`, `jttydemod`,
`jttydecode`, `jttyslot`). The streaming receive
context keeps assemblies across feed calls so
transmissions spanning feed boundaries decode
whole (`jttyrx`). Live capture and file output
stay out. Try `tools/jttydecode <file.wav>` on a
JTTY recording.

### JS8

Full slots decode end to end for submodes A, B, C,
E, and I: message layer, sync search, LDPC decode
with the ordered-statistics fallback, per-candidate
demodulation, subtraction, and slot orchestration
(`js8code`, `js8sync`, `js8ldpc`, `js8demod`,
`js8slot`). The Varicode text layer packs typed
text into frames: field codecs, directed and data
frame dispatch, huffman and word compression,
callsign matching, and transmit framing
(`js8frame`, `js8match`, `js8text`, `js8msg`,
`js8framer`). Transmit runs from text to waveform
through the tone encoder and 8-FSK modulator
(`js8tx`); a loopback test proves frames
round-trip through the slot decoder. The
shared-memory live path and the JS8Call
application layer (inbox, relaying, network API)
stay out.

### Transmit

Channel tones render to waveform: the Gaussian
pulse, the classic pulse-table GFSK renders for
FT8, FT4, and FST4, the kernel GFSK render for
JTTY, and the coherent FSK painters with the
integer and fractional symbol quirks of the
simulators (`mod`). JT65 message to tone assembly
with shorthand lives in `jt65code`; the other
modes reuse their committed tone encoders. Rig
control, TX timing, audio output, fading, and
simulator drift terms stay out.

## Layout

- `include/wsjtx/` — public C headers, one per module
- `src/` — module implementations plus shared DSP helpers
- `external/` — pristine third-party sources with license and version pin
- `tests/` — test programs registered with CTest
- `tools/` — developer utilities built with the tests
- `docs/` — usage guide, API conventions, per-mode guide,
  and porting and upstream-sync notes

## Build

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release
    ctest --test-dir build -C Release --output-on-failure

Requires CMake 3.14 or newer and a C99 compiler. Set
`-DWSJTX_BUILD_TESTS=OFF` to skip the tests.

## License

GNU General Public License v3.0 or later; see `LICENSE`. This is a
derivative of WSJT-X and carries the same license.
