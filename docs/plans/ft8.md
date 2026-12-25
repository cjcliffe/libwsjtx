# FT8 Port Plan

Port WSJT-X FT8 to C as `ft8code`/`ft8sync`/`ft8decode`/
`ft8demod`/`ft8ap`/`ft8sub`/`ft8slot` plus the shared 77-bit
message module, unit by unit against a gfortran oracle.

## Units

0. Oracle and synth. Build the upstream FT8 sources with
   gfortran outside the product build for truth. Port the
   modulator to the C test synth so vectors regenerate
   procedurally; noise only, no fading models for round
   one.
1. Message codec. Port the 77-bit payload codec: CRC,
   LDPC parity, interleave, Gray map, and tone assembly
   with Costas sync insertion. Verification compares
   tones against the oracle exactly.
2. Sync search. Port the symbol spectra, baseline, and
   sync correlation with the candidate list. Verification
   compares spectra, baseline, and candidates against
   oracle vectors, including silence and dual-signal
   cases.
3. Demodulation. Port the message decode core, then the
   per-candidate front end: downsample, sync peak-up,
   symbol LLRs, decode passes with a-priori support,
   message validation, and SNR. Verification compares
   pass histories, LLRs, messages, and SNR against
   oracle vectors.
4. Slot driver. Port the a-priori setup, subtraction, and
   the single-shot disk slot loop with acceptance gates,
   then add the `ft8decode` WAV tool. Verification runs
   single, weak, mixed, dupe, AP, contest, and narrow
   inputs through a slot oracle comparing per-candidate
   outputs and callback rows.

## Deferred

Live early stages, the a7 hint table, and timestamp
bailouts stay out of the core port; the slot covers the
single-shot disk path.

## Oracle

The oracle is the upstream FT8 sources, built with
gfortran outside the product build on the same WSL host
as the JT65 and Q65 oracles. Trimmed vectors ship with
the suite; the oracle itself never enters the repository.
