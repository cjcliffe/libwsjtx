# FT4 Port Plan

Port WSJT-X FT4 to C as `ft4code`/`ft4sync`/`ft4demod`/
`ft4ap`/`ft4sub`/`ft4slot`, unit by unit against a gfortran
oracle. FT4 shares the 77-bit payloads, CRC14, scrambling
vector, and LDPC(174,91) code with FT8, so the message
codec internals, the LDPC decode core, and the hash
helpers carry over untouched; the frame map, symbol rate,
sync blocks, and slot driver are new.

## Units

0. Oracle and synth. Done: the upstream FT4 sources
   build with gfortran outside the product build for truth.
   The modulator is ported to the C test synth so vectors
   regenerate procedurally; noise only, no fading models.
   The pulse shape, full-symbol ramps, and sample placement
   differ from FT8 and carry their own vectors.
1. Message codec. Done in `ft4code`: the tone assembly
   with Gray-mapped data symbols interleaved with four
   Costas sync blocks plus ramp symbols, and the 77-bit
   entry used after a decode for subtraction. Verification
   compares tones against the oracle exactly over the
   standard message battery.
2. Sync search. Done in `ft4sync`: the symbol spectra,
   baseline, and candidate picker, then the downsampled
   Costas correlation with its two-stage time/frequency
   refinement. Verification compares spectra, baseline,
   candidates, and refinement peaks against oracle vectors,
   including silence and dual-signal cases.
3. Demodulation. Done in `ft4demod`: the per-candidate
   front end with downsample, sync quality gates, symbol
   spectra, coherent bit metrics at three depths, LLR
   assembly, decode passes with a-priori support through
   the shared (174,91) core, message validation, and SNR.
   Verification compares LLRs, pass histories, messages,
   and SNR against oracle vectors.
4. Slot driver. Done in `ft4ap`, `ft4sub`, and `ft4slot`:
   the a-priori setup, subtraction, and the multi-pass
   disk slot loop with acceptance gates, plus the
   `ft4decode` WAV tool. Verification runs single, weak,
   mixed, dupe, AP, contest, CQ-only, and blank-call
   inputs through a slot
   oracle comparing per-candidate outputs and callback
   rows; weak ghosts failing on both sides past the first
   pass leave their noise refinement peaks unpinned.

## Shared Code

The LDPC core stays FT8-named; FT4 calls it directly
rather than forking a copy. Small numeric helpers
follow existing practice as file-static copies. A
shared-name cleanup of the (174,91) core is possible
later but out of scope for this port.

## Deferred

Fox and hound operation stays out; the oracle bails on
those contest modes before decoding. Fading models stay
out of the synth for round one.

## Oracle

The oracle is the upstream FT4 sources, built with
gfortran outside the product build on the same WSL host
as the earlier oracles. Trimmed vectors ship with the
suite; the oracle itself never enters the repository.
