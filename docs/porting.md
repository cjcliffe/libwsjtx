# Porting a mode

Each WSJT-X mode becomes one module. The port keeps behavior true to
the upstream release; where float precision or structure forces a
difference, the test vectors pin the accepted behavior.

## Checklist

- `include/wsjtx/<mode>.h` — public API following `conventions.md`
- `src/<mode>.c` — implementation; no platform headers
- `tests/test_<mode>.c` — registered with CTest, following
  `tests/README.md`
- `tests/<mode>_vectors.inc` — trimmed reference vectors committed
  beside the test; the full batteries regenerate them in
  temporary directories
- Upstream credit in every ported file: the WSJT-X authors, the source
  file, and the release it was ported from
- A section in the README status naming the modules and what
  stays out

## Reference vectors

Each case renders procedurally: the shared test synth in
`tests/synth.c` implements the modulator, and both the
oracle-side generator and the suite render from it so both
sides see identical samples. Trimmed vectors ship as
committed `.inc` files beside the tests; the oracle itself
never enters the repository. The shared test helper
(`tests/wav.c`) reads reference audio, and `tools/wavinfo`
inspects a vector from the command line.

## Test bar

Decoder tests feed the reference audio through the public API and
compare against the transcript exactly. When float precision makes
bit-identical output impossible, the vectors still pin the accepted
output: update a transcript only from upstream behavior, never to
match the port.

## Modes

All planned modes are ported; the README status names each
module set. `sync.md` records the deliberate deviations a
re-diff against upstream would flag.
