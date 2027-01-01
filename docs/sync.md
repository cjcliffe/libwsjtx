# Keeping in sync with upstream

How the port tracks WSJT-X, what deliberately
differs, and how to re-verify after an upstream
change.

## Source trees

The classic modes port from the older WSJT-X
tree. JTTY exists only on the beta line, so its
oracle builds from the newest beta tag in a
separate checkout while the older modes stay on
their original tree. JS8 ports from js8call
v2.3.1, the WSJT-X derivative that carries
the mode. Transmit renders verify per mode
against their own receive oracle.

Every ported file credits the upstream authors
and names the upstream source file and release
it was ported from; that header is the
authoritative file inventory.

## Oracle method

Upstream sources build with gfortran outside
the product build; the oracle never enters the
repository. The JT65 chain additionally needs a
float FFTW. The C test synth in `tests/synth.c`
renders each modulator procedurally and is
shared between the oracle-side generator and
the suite, so both sides render identical
samples.

The synth covers honest signal-to-noise ratio
with noise only; fading models stay out. Sims
run unseeded so every byte reproduces. Trimmed
vectors ship as committed `.inc` files beside
the tests; the full batteries regenerate them
in temporary directories.

Comparisons are bit-exact unless the test
names its tolerance:

- Spectral paths use measured tolerances
  where the port runs kissfft and the oracle
  runs FFTW.
- Rejected-noise competitions compare by
  outcome where libm floors differ across
  platforms.
- Weak long-period FST4 sidelobe rows check
  neighboring coarse-grid cells of comparable
  height where FFT-library rounding breaks
  ties oppositely.
- FT4 ghosts failing on both sides past the
  first pass leave their noise refinement
  peaks unpinned.
- WSPR transmit agrees to a quantizer step
  where the caller-side centering builds a
  different rounding tree than the synth.
- The Q65 contest battery fixes the oracle
  clock so history purges and stamps
  reproduce.
- JS8 sync pins candidates with measured
  tolerances where the Costas ratio amplifies
  rounding; narrow-band baseline fits check
  only stable cells where the fit goes
  ill-conditioned. The JS8 ordered-statistics
  distance carries a small tolerance over its
  reliability sum while bits stay exact. The
  JS8 demod pins discrete outcomes exactly
  with measured tolerances on distances, SNR,
  and post-subtraction samples across FFT
  implementations.

## Deterministic rules

Where upstream reads uninitialized or stale
state, the port takes a fixed rule pinned by
the suite:

- JT65 averaging reports the decode quality,
  the winning index, and zero where upstream
  leaves quality, smoothing index, and
  short-sum count unset, and skips cleared
  slots that upstream reads against garbage
  tags.
- The FST4 slot callback carries the finder
  rough SNR with w50 reading 0 where upstream
  passes uninitialized slots.
- JT4 deep-fallback variables initialize from
  the sync result where upstream reads stale
  state when no candidate qualifies.
- Q65 takes deterministic rules wherever
  upstream reads uninitialized state.
- The JT65 zero-candidate ratio reports zero
  where upstream converts 0/0 to an integer.

## Deliberate deviations

Value-transparent caches, knobs, and dead
arguments stay out: the coherent-sum cache in
the JT65 AFC fit, the JTTY memoization caches,
unused demodulation metrics, unreachable
checks, syndrome-caching knobs, the unused
averaging accumulation, dead tolerance
arguments, and routines nothing calls. Module
state becomes explicit arguments or workspace
state; the caller provides buffers and the
signal path performs no allocation.

The JTTY streaming context numbers messages
per workspace from 1; upstream numbers them
from a process-wide counter. The unused
upstream session id stays out, and take
renders the same display layout as the slot
callback text.

Behavior the port pins even where upstream is
quirky:

- JT65 grid math stays single precision and
  erasure positions run in wire order, as
  upstream.
- The JT65 sub-sample peak fit centers on the
  pass-one global peak, as upstream.
- The JT65 flip flag resets per candidate
  where the driver leaves it sticky; skipped
  candidates carry the previous outputs
  forward, as the driver does.
- The JT65 averaging bank rebuilds on every
  enabled call, as upstream, which never
  stores the grid it compares.
- JT9 writes only the soft symbols its
  interleaver covers; the untouched slot
  stays out of the vectors.
- The JT9 wideband path reports time offset
  zero, matching the upstream call.
- The FST4 blanker leaves its input
  untouched, counting -32768 as 32767 the way
  the in-place rewrite amounts to.
- The FST4 weak-signal retry accepts only
  against seen calls; the AP path, near gate,
  and candidate reorder stay off there.
- WSPR suffix unpacking narrows the add-on
  value through signed char, as upstream;
  out-of-range values wrap and the suite pins
  the wrapped result.
- Upstream stops on bad input return errors:
  unknown JT9 symbol length, out-of-range
  channel-bit counts, short input, and
  foreign modes.
- Characters outside the 64-character JS8
  wire alphabet read as '0' and i3bit keeps
  its low 3 bits; upstream formats these
  into unreadable fields.
- The JS8 sync max lowers to a left-fold
  cascade: NaN in the last arm poisons the
  cell, elsewhere it drops. The lag peak
  skips NaN and takes the first lag when
  all lags read NaN, as upstream maxloc.
- The shared index rank matches upstream
  NaN ordering in its insertion pass.
- The JS8 ordered-statistics depth clamps to
  order-0 below zero, where upstream leaves
  its control vars uninitialized.
- The JS8 frequency tweak tapers instead of
  rotating: upstream leaves its weights
  implicitly real, keeping only the cosine.
- The JS8 reference phase for the end Costas
  array advances from the beginning-array
  phase, as upstream.
- OpenMP fan-out runs single-threaded in the
  same order.
- Transforms move to the library FFT; the
  JT4 resample, lowpass, and spectra follow.

## Shared code

Message layers ride the shared codecs rather
than forking: JT9, JT4, and JT65 pack through
`jt65code`; Q65, FT4, FST4, MSK144, and JTTY
pack through `jt77code`, with the Fano core
shared between JT9 and JT4 and the (174,91)
LDPC core shared between FT8 and FT4 under its
FT8 name. The WSPR decoder, already C
upstream, is absorbed nearly verbatim behind
library naming; its packing tokenizer is
reimplemented without static state. Small
numeric helpers port per mode as file-static
copies.

## File-backed state

State upstream keeps in files resolves
against caller-provided lists with read-back
accessors: the Q65 contest and decode
history, the WSPR hash table, the FST4W seen
calls, and the JT4 deep-search candidates.
File persistence stays out.

## Transmit contracts

Message-to-tone coding reuses each mode's
committed tone encoder; JT65 assembly lives
in `jt65code_gen` with shorthand support.
Tones render through the shared painters:

- `fsk` mirrors `genwave`: emit-first,
  double precision trig narrowed to float.
- `fsk_tx` mirrors the streaming simulators
  and the real modulator: increment-first,
  double precision phase, single precision
  trig of the narrowed phase.
- `fsk_q` carries the one-sample-short first
  symbol of the JT4, Q65, and MSK simulator
  loops.
- `fsk_frac` carries the JT65 fractional
  symbol length with single precision sps
  and returns the written count.
- MSK follows the synth paint,
  increment-first sine with the short first
  symbol; the MSK simulator paints
  emit-first cosine instead.

## Staying out

Single-shot disk paths only, plus the JTTY
streaming receive context: live capture,
live early-decode stages, shared-memory and
single-decode search paths, GUIs, rig
control, CAT/PTT, TX timing, audio output,
timer instrumentation, and file outputs stay
out, as do simulator drift and Doppler terms,
fading models, the Echo millisecond sleep,
and the JTTY C++ transmit host with audio
capture and N1MM integration. Unported
receivers stay unported with their transmit
sides: SuperFox, Fox/hound operation, FT2,
MSK40 sync and decode, and the experimental
branches. The FST4 no-shaping escape stays a
parameter, not an environment lookup.

## Vendored third party

`external/` holds pristine third-party
sources with license and version pin. The
Karn Reed-Solomon files say only "GPL" with
no version, which the license terms allow
using under any published version, so
vendoring them under GPL-3.0-or-later
matches upstream.
