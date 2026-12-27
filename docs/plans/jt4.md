# JT4 Port Plan

Port WSJT-X JT4 to C as `jt4code`/`jt4sync`/`jt4demod`/
`jt4decode`/`jt4slot`, unit by unit against the upstream
decoder. The path is all Fortran: the `jt4_decode` driver
module plus about fifteen small routines. The message
layer rides the shared `packjt` code already ported as
`jt65code`; the sequential decoder rides the `fano232`
core already ported in `jt9decode` with a JT4 metric-
table entry point; the transforms ride the library FFT.
The small statistics helpers port per mode as statics,
following precedent. The oracle side needs no message
driver: the `jt4code` program prints channel symbols for
any message. The simulator renders WAV fixtures, and a
spike driver over the sync and decode routines gives
slot truth, since the production driver is GUI-bound.

The decode frame is single-shot and single-signal: one
candidate in the tolerance range per pass. Input runs at
11025 Hz after an FFT resample from the 12 kHz capture
rate; a lowpass then decimates to half rate before sync.
The sync search correlates half-symbol spectra against
the sync vector, the demodulator mixes coherently per
width, and the decoder tries Fano first with a deep
correlative fallback, then message averaging across
passes. The deep fallback reads a candidate file
upstream; the port takes caller-provided rows. Several
fallback variables read stale or uninitialized state
upstream when no candidate qualifies; the port
initializes them from the sync result. Module side
effects between the width loop and the averager become
explicit workspace state.

## Units

0. Oracle and synth. Done. The upstream encoder,
   simulator, and a spike driver over the sync,
   demodulation, and decode routines build outside
   the product build for truth; the simulator FFT
   calls run through a kiss-backed shim. The C test
   synth renders the 4-FSK modulator procedurally
   from channel symbols at the decode rate;
   verification compares the render against
   simulator output and round-trips a synth file
   through the oracle decode.

1. Message layer. Done in `jt4code`. The sync-vector
   assembly with the inverted-sync variant, the
   shorthand branch, the convolutional encode with
   interleaving, and the metric table port by hand
   over the reused pack, unpack, format, and check
   routines. Verification pins sent messages, types,
   and channel symbols against the encoder program
   over the shared test-message battery with
   structured, compound, and free-text cases.

2. Sync search. Done in `jt4sync`, with a real-
   inverse entry point added to the shared FFT. The
   12 kHz to
   11025 Hz resample, the decimating lowpass, the
   windowed spectra, the sync correlation, and the
   time, frequency, width, and SNR estimation port by
   hand; the transforms move to the library FFT.
   Verification compares spectra rows, correlation
   peaks, and estimates against oracle vectors over
   submodes, strong, weak, flipped, and noise-only
   inputs.

3. Demodulation. Done in `jt4demod` as a pure
   function. The coherent
   per-width mixing with chip splitting ports by hand
   in double precision. Verification compares soft-
   symbol rows against oracle vectors over widths,
   submodes, and flip polarities.

4. Decode. Done in `jt4decode`. The symbol
   normalization and quantization, deinterleaving,
   Fano decode with message unpack and the wrong-mode
   guard, the deep correlative search over caller-
   provided candidates, and the width orchestration
   port by hand; the Fano core is shared with the JT9
   decoder under the JT4 metric table. Verification
   decodes fixture symbol vectors across clean, weak,
   flipped, deep-only, and failure inputs.

5. Slot driver. Done in `jt4slot` with the `jt4decode`
   WAV tool. The decode wrapper, the time-jitter
   retry loop, message averaging with its save slots
   and average reports, the SNR estimator, and the
   decode callback port by hand. Verification replays
   single, weak, flipped, averaged, and noise-only
   inputs comparing callback rows and average
   reports, plus flag variants.

## Deferred

- Timer instrumentation, the average-message file,
  and the deep-search diagnostic unit stay out.
- The candidate callsign file stays out; the deep
  search resolves against a caller-provided list.
- The encoder, simulator, and demo programs stay
  out; they serve as oracle only.
- Live capture stays out; the slot covers the
  single-shot disk path.
- The EME delay and DT tolerance arguments stay
  out; the orchestrator only guards on them.
