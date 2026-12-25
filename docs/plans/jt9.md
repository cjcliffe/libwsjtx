# JT9 Port Plan

Port WSJT-X JT9 to C as `jt9code`/`jt9sync`/`jt9demod`/
`jt9decode`/`jt9slot`, unit by unit against a gfortran
oracle. Submode JT9-1 first; the slow submodes ride the
wideband path and follow as a later unit. The packjt
message packing is already ported as `jt65code` and is
reused, not forked.

## Units

0. Oracle and synth. Build the upstream JT9 sources with
   gfortran outside the product build for truth. Port the
   modulator to the C test synth so vectors regenerate
   procedurally; noise only, no fading models for round
   one.
1. Message layer. Port entail, the K=32 convolutional
   encoder, the bit interleaver, bit packing, Gray map,
   and gen9 tone assembly with sync insertion, including
   the '@' frequency form. Verification compares tones
   against the oracle exactly.
2. Sync search. Port the half-symbol spectra and the sync
   correlation with its dual-metric candidate list.
   Verification compares spectra, metrics, and candidates
   against oracle vectors, including silence and
   dual-signal cases.
3. Demodulation. Port the per-candidate front end:
   downsample, time peak-up, AFC fit, frequency
   correction, symbol spectra, and soft-symbol extraction
   with de-interleaving. Verification compares soft
   symbols against oracle vectors.
4. Fano decode. Port the metric table, the Fano sequential
   decoder, and the message unpack path. Verification
   compares messages, cycle counts, and erasures against
   oracle vectors.
5. Slot driver. Port the dual-queue candidate loop with
   acceptance gates and the decode callback, then add the
   `jt9decode` WAV tool. Verification runs single, weak,
   mixed, and narrow inputs through a slot oracle
   comparing per-candidate outputs and callback rows.
6. Slow submodes. Port the wideband decode path behind
   JT9-2, JT9-5, JT9-10, and JT9-30. Verification replays
   slow-period synth through a slot oracle comparing
   callback rows.

## Deferred

The shared-memory live path and the file-driven wideband
test program stay out of the core port; the slot covers
the single-shot disk path.

## Oracle

The oracle is the upstream JT9 sources, built with
gfortran outside the product build on the same WSL host
as the JT65 and Q65 oracles. Trimmed vectors ship with
the suite; the oracle itself never enters the repository.
