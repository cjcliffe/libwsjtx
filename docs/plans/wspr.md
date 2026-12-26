# WSPR Port Plan

Port WSJT-X WSPR to C as `wsprcode`/`wsprsync`/`wsprdemod`/
`wsprdecode`/`wsprslot`, unit by unit against the upstream
decoder. Unlike the earlier modes the decoder is already
C, so units absorb it nearly verbatim behind library
naming; verification diff-tests the absorbed code against
the originals and replays oracle vectors. The one Fortran
source in the decode path is ported by hand. The
convolutional encode and the message pack ride on the
absorbed files, not a fork. WSPR-2 first; WSPR-15 rides
the same downstream with its own conditioning and
scaling and follows as variants.

## Units

0. Oracle and synth. The upstream decoder and simulator
   build outside the product build for truth. The C
   test synth renders the 4-FSK modulator procedurally
   from channel symbols; verification compares the
   render against the simulator output and round-trips
   a synth file through the oracle decode.

1. Message layer. Done in `wsprcode`. The 50-bit pack
   and unpack over the three message types, the grid
   and power codecs, the callsign hash, the bit
   interleaver, the convolutional encode, the channel
   symbol assembly with sync vector, and the metric
   tables are absorbed; the packing tokenizer is
   reimplemented without static state. Verification
   pins packs, codewords, symbols, and unpacked
   messages against simulator output over standard,
   prefix, suffix, hash, and grid-only messages.

2. Sync search. Done in `wsprsync`. The input
   conditioning, the windowed spectra, the noise
   estimate with SNR scaling, the candidate finder,
   and the coarse shift, frequency, and drift search
   are absorbed; the transforms move to the library
   FFT and the working spectra to the workspace.
   Verification compares conditioning output,
   candidate rows, and coarse estimates against
   oracle vectors over strong, weak, drifting,
   dual-signal, and noise-only inputs.

3. Demodulation. Done in `wsprdemod`. The lag and
   frequency refinement passes and the multi-block
   noncoherent sequence detection with the RMS gate
   are absorbed. Verification compares refined
   estimates and soft symbols against oracle vectors
   over the sync fixtures with block and jitter
   variants.

4. Sequential decode. Done in `wsprdecode`. The metric
   setup, the Fano and stack decoders, and the message
   recovery with sanity checks and hash-table update
   are absorbed; the hash table seeds from a
   caller-provided list and reads back through an
   accessor. Verification decodes fixture symbol
   vectors across decoders and message types and
   diff-tests the absorbed decoders against the
   originals.

5. OSD retry. Done in `wsprdecode`. The ordered-
   statistics decoder over the convolutional code is
   ported from Fortran with the hash-gated accept.
   Verification pins codewords and accepts against
   oracle vectors over clean, rescue, and failure
   inputs.

6. Slot driver. Done in `wsprslot` with the `wsprdecode`
   WAV tool. The pass schedule, the candidate loop
   with shift jitter and block retries, duplicate
   suppression, subtraction, and the decode callback
   are absorbed, with WSPR-15 variants. Verification
   replays single, weak, mixed, duplicate, and
   noise-only inputs comparing callback rows and
   per-candidate reports, plus pass, subtraction, and
   flag variants.

## Deferred

- Decode output files, the timer file, the wisdom
  file, and the hash-table file stay out; the hash
  table resolves against a caller-provided list.
- The legacy Fortran codec, the demo programs, and
  the metric-table generator stay out.
- The uncalled subtraction routine and the uncalled
  demodulator mode stay out.
- Live capture stays out; the slot covers the
  single-shot disk path.
