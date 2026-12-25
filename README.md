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
orchestration, subtraction, search passes, and message
averaging (`jt65code`, `jt65sync`, `jt65demod`, `jt65decode`,
`jt65slot`, `jt65sub`). Hinted passes, single-decode
narrowing, and VHF shorthand stay out. Try
`tools/jt65decode <file.wav>` on a JT65 recording.

### Q65

Submodes A-D decode end to end for 15-300 s periods:
message layer, sync search, demodulation, message decode,
a-priori passes, averaged decodes, and slot orchestration
(`jt77code`, `q65code`, `q65sync`, `q65decode`, `q65ap`,
`q65slot`). Contest handling, the drift retry stage,
single-decode mode, and submode E stay out. Try
`tools/q65decode <file.wav>` on a Q65 recording.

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

## Layout

- `include/wsjtx/` — public C headers, one per module
- `src/` — module implementations plus shared DSP helpers
- `external/` — pristine third-party sources with license and version pin
- `tests/` — test programs registered with CTest
- `tools/` — developer utilities built with the tests
- `vectors/` — reference audio and expected decoder output
- `docs/` — API conventions and porting notes

## Build

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release
    ctest --test-dir build -C Release --output-on-failure

Requires CMake 3.14 or newer and a C99 compiler. Set
`-DWSJTX_BUILD_TESTS=OFF` to skip the tests.

## License

GNU General Public License v3.0 or later; see `LICENSE`. This is a
derivative of WSJT-X and carries the same license.
