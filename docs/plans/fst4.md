# FST4 Port Plan

Port WSJT-X FST4 to C as `fst4code`/`fst4sync`/`fst4demod`/
`fst4decode`/`fst4ap`/`fst4slot`, unit by unit against a
gfortran oracle. Message mode first across all units; the
FST4W weak-signal mode follows as the last unit. The
packjt77 message packing is already ported as `jt77code`
and is reused, not forked. Small shared helpers
(normalize, atanh, polyfit, percentile) follow the
per-mode static-copy pattern from the FT8 port.

T/R periods run 15 to 1800 seconds behind one parameter
table; the algorithm is period-independent. Verification
commits vectors for short, mid, and long periods and
probe-checks the rest during development.

## Units

0. Oracle and synth. Build the upstream FST4 sources
   with gfortran outside the product and render GFSK
   fixtures procedurally in `tests/synth.c`. The
   simulator's fading models stay out; fixtures use
   flat fading with noise.

1. Message layer. Port channel encoding: pack, whiten,
   CRC24, the (240,101) LDPC encode, Gray mapping, and
   the sync/data frame. Verification compares tones,
   messages, and CRC behavior against oracle vectors.

2. Sync search. Port the pack-and-clamp input stage, the
   candidate finder with baseline fit and CLEAN, the
   spectral downsampler, the two-stage sync search, and
   candidate dedupe with near-receiver reorder.
   Verification compares candidates and sync peaks
   against oracle vectors.

3. Demodulation. Port the per-candidate bitmetrics with
   multi-block noncoherent combining, the symbol
   spectra, and the sync quality gates. Verification
   compares LLR blocks and gate outcomes against
   oracle vectors.

4. LDPC decode. Port the hybrid belief-propagation and
   ordered-statistics decoder with CRC check, message
   unpack with unwhitening, and the SNR estimate.
   Verification compares messages, hard-error counts,
   and SNR against oracle vectors.

5. A-priori decode. Port the callsign-derived bit priors
   and the masked extra passes by QSO state.
   Verification compares AP-assisted decodes against
   oracle vectors.

6. Slot driver. Port the blanker schedule loop, the
   candidate loop with time jitter and block retries,
   duplicate suppression, and the decode callback, then
   add the `fst4decode` WAV tool. Verification replays
   single, weak, and mixed inputs through a slot oracle
   comparing callback rows.

7. FST4W mode. Port the (240,74) codec and the weak-
   signal branches with the reduced-effective-length
   retry policy. Verification replays weak-signal synth
   through a slot oracle comparing callback rows.

## Deferred

- The plotspec-gated Doppler spread report stays out.
- Decode statistics files and the seen-calls file stay
  out; the retry that depends on the seen-calls file
  resolves against a caller-provided list.
- The orphan second bitmetrics routine and the LDPC
  simulators stay out.
- Live early-decode stages stay out; the slot covers
  the single-shot disk path.
