# JT9 Port Plan

Port WSJT-X JT9 to C as `jt9code`/`jt9sync`/`jt9demod`/
`jt9decode`/`jt9slot`, unit by unit against a gfortran
oracle. Submode JT9-1 first; the wideband submodes with
multiplied tone spacing ride the wideband path and
follow as a later unit. The packjt message packing is
already ported as `jt65code` and is reused, not forked.

## Units

0. Oracle and synth. Done in `tests/synth.c`. The upstream
   JT9 sources build with gfortran outside the product
   build for truth. The C test synth renders the JT9-1
   modulator procedurally from channel tones: honest
   signal-to-noise ratio, noise only. Verification
   compares the render sample-exactly against the
   simulator's noiseless output.
1. Message layer. Done in `jt9code`. entail, the K=32
   convolutional encoder, the bit interleaver, bit
   packing, and gen9 tone assembly with sync insertion
   are ported, including the '@' frequency form and the
   check-only short-circuit; packing and the Gray map
   ride on `jt65code`. Verification pins every stage of
   the chain over a message corpus, plus the at-form
   number parsing and the aliased unscramble the
   simulator's self-test performs.
2. Sync search. Done in `jt9sync`. The half-symbol
   spectra and the sync correlation with its dual-metric
   candidate peak are ported; display-only spectra
   outputs stay out. Verification compares row
   statistics, full metric slices, and peak bins against
   oracle vectors over strong, weak, noise-dominated,
   time-offset, and dual-signal inputs.
3. Demodulation. Done in `jt9demod`. The per-candidate
   front end is ported: downsample with cached input
   transform, time peak-up, AFC fit with the fchisq
   correction cache, frequency correction, symbol
   spectra, and soft-symbol extraction with
   de-interleaving. The interleaver covers 206 bits, so
   only 206 soft symbols are written; the upstream
   207th slot is never touched and stays out of the
   vectors. The upstream `stop` on an unknown symbol
   length returns an error instead. Verification
   compares scalars and soft symbols against oracle
   vectors over strong, weak, noise-dominated,
   time-offset, and dual-signal inputs, on and off the
   candidate frequency.
4. Fano decode. Done in `jt9decode`. The metric table,
   the Fano sequential decoder, and the message unpack
   path are ported; unpacking rides on `jt65code`.
   Out-of-range channel-bit counts zero the outputs and
   report an error. Verification decodes the
   demodulator's soft symbols at two limits and compares
   messages, cycle counts, and erasures against oracle
   vectors over strong, weak, noise-dominated,
   time-offset, and dual-signal inputs.
5. Slot driver. Done in `jt9slot` with the `jt9decode`
   WAV tool. The dual-queue candidate loop with
   acceptance gates and the decode callback is ported;
   the downsampled block length rides the fixed upstream
   value, and short input or a foreign mode returns an
   error. Verification runs single, weak, mixed,
   narrow, and time-offset inputs through a slot oracle
   comparing row counts and callback rows.
6. Wideband submodes. Done in `jt9slot`. The wideband
   decode path behind submodes 1-3 is ported: sync
   search with in-place smoothing, Lorentzian peak fit,
   per-symbol soft symbols, and the single-decode
   dispatch that reports even on erasure. The reported
   time offset stays zero, matching the upstream call
   that passes an expression for it. Verification replays
   wide-spacing synth through a slot oracle comparing
   row counts and callback rows over decodes and
   erasures at each submode.

## Deferred

The shared-memory live path and the file-driven wideband
test program stay out of the core port; the slot covers
the single-shot disk path.

## Oracle

The oracle is the upstream JT9 sources, built with
gfortran outside the product build on the same WSL host
as the JT65 and Q65 oracles. Trimmed vectors ship with
the suite; the oracle itself never enters the repository.
