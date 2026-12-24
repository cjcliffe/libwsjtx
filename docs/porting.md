# Porting a mode

Each WSJT-X mode becomes one module. The port keeps behavior true to
the upstream release; where float precision or structure forces a
difference, the test vectors pin the accepted behavior.

## Checklist

- `include/wsjtx/<mode>.h` — public API following `conventions.md`
- `src/<mode>.c` — implementation; no platform headers
- `tests/test_<mode>.c` — registered with CTest, following
  `tests/README.md`
- `vectors/<mode>/` — reference audio plus expected transcripts
- Upstream credit in every ported file: the WSJT-X authors, the source
  file, and the release it was ported from
- A bullet in this guide's mode list naming the upstream source

## Reference vectors

One subdirectory per mode under `vectors/`. Each case is a pair:

- `<name>.wav` — 16-bit PCM mono at the mode's canonical sample rate
- `<name>.txt` — the exact expected decoder output, produced by the
  upstream WSJT-X release

The shared test helper (`tests/wav.c`) reads reference audio, and
`tools/wavinfo` inspects a vector from the command line.

## Test bar

Decoder tests feed the reference audio through the public API and
compare against the transcript exactly. When float precision makes
bit-identical output impossible, the vectors still pin the accepted
output: update a transcript only from upstream behavior, never to
match the port.

## Modes

No modes ported yet.
