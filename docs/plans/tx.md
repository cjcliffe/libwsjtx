# TX Port Plan

Port WSJT-X transmit modulation to C as `wsjtx_mod`,
unit by unit against a gfortran oracle. Message to
tone coding already exists in each mode's code
module; this plan covers tones to waveform only.
Each mode verifies against its own receive oracle:
the older tree for the classic modes, the beta tree
for JTTY.

## Units

0. Core modulators. Done in `wsjtx_mod`. The Gaussian
   pulse, the classic pulse-table GFSK renderer with
   edge and ramp variants, the coherent FSK painter,
   and the raised-cosine ramp are ported.
   Verification diffs waveforms sample for sample
   against the oracle generators.

1. Kernel GFSK promotion. The narrow render already
   ported inside `jttyslot` moves to `wsjtx_mod`
   unchanged; the slot relinks to it. Verification
   reruns the slot battery bit-exact.

2. GFSK family waves. Done in `wsjtx_mod`. The FT8,
   FT4, FST4, and JTTY waveform entry points are
   ported as thin wrappers over the core renderers
   with each mode's edge, emit, centering, and ramp
   behavior. Verification diffs against the oracle
   generators and round-trips through the ported
   receivers to exact tones and text.

3. FSK family paint. Done in `wsjtx_mod`. The JT65,
   JT9, JT4, Q65, MSK144, WSPR, and Echo paint
   paths are ported over the shared painter with
   each mode's spacing, centering, and rate.
   Verification diffs against the oracle painters
   and simulators and round-trips through the
   ported receivers.

## Deferred

- Rig control, CAT/PTT, TX timing, and audio output
  stay out; they belong to the application.
- The FST4 no-shaping escape stays a parameter, not
  an environment lookup.
- SuperFox, Fox/hound, FT2, and the experimental
  branches stay out; their receivers are not
  ported either.
- Fading and channel simulation stay out of the
  library; the test synth covers noise placement.
