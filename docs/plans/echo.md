# Echo Port Plan

Port WSJT-X Echo to C as `echocode`/`echodecode`/
`echoslot`, unit by unit against a gfortran oracle.
The mode measures EME echoes and recovers EchoCall
callsigns from six tones; the whole decoder is a few
hundred lines. Small shared helpers (smooth,
percentile, mean with peak skip, tone mixer) follow
the per-mode static-copy pattern from the FT8 port.

## Units

0. Oracle and synth. Done in `tests/synth.c`. The
   upstream Echo sources build with gfortran outside
   the product build for truth. The C test synth
   renders the EchoCall modulator procedurally from
   channel tones with LCG noise and the parameter
   block; the simulator's fading models stay out.
   Verification compares the render against the
   simulator output and round-trips a synth file
   through the oracle decode.

1. Message layer. Done in `echocode`. The callsign to
   tone mapping and the parameter save/restore pair
   are ported. Verification pins tones over
   callsigns with digits, letters, blanks, and
   lowercase, and the parameter round trip
   including the out-of-range tone reset.

2. EchoCall decode. Done in `echodecode`. The
   analytic front end, the per-character spectra
   with accumulation, the callsign recovery, and
   the tone shift to the base frequency are ported;
   the mixer rides a static copy. Verification
   compares recovered calls, shifted samples, and
   accumulation across searched and averaged
   inputs against oracle vectors over strong,
   weak, and noise-only frames.

3. Slot driver. Done in `echoslot` with the
   `echodecode` WAV tool. The averaging buffers
   with depth changes, the SNR estimate with error
   bars and peak pick, the quality score, and the
   plot scaling with smoothing and baseline trim
   are ported; the sleep call stays out.
   Verification replays clean, weak, deep-average,
   noise-only, and parameter-corner inputs
   comparing scores, spectra, and recovered calls.

## Deferred

- The Lorentzian spread model stays out of the
  synth; the procedural render covers testing.
- The millisecond sleep stays out; pacing belongs
  to the caller.
- Live capture stays out; the slot covers the
  single-shot disk path.
