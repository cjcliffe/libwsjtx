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

0. Oracle and synth. Done in `tests/synth.c`. The
   upstream FST4 sources build with gfortran outside
   the product build for truth. The C test synth
   renders the FST4 GFSK modulator procedurally from
   channel tones with BT=2.0 shaping and
   period-dependent ramp placement; the simulator's
   fading models stay out. Verification compares the
   render against the simulator output and round-trips
   a synth file through the oracle decode.

1. Message layer. Done in `fst4code`. The whitening,
   CRC24, both LDPC encodes ((240,101) message and
   (240,74) weak-signal), Gray mapping, and the
   sync/data frame are ported; packing rides on
   `jt77code`. The generator matrices are embedded as
   hex and parsed at alloc. Verification pins pack
   types, whitened bits, CRC residuals with bit-flip
   checks, codewords, and tones against oracle vectors
   over standard, CQ, 73, and WSPR messages with and
   without the type hint.

2. Sync search. Done in `fst4sync`. The T/R parameter
   table, the noise blanker, the big FFT, the candidate
   finder with baseline fit and CLEAN, the spectral
   downsampler, the two-stage sync search, and candidate
   dedupe with near-receiver reorder are ported; the
   shared helpers ride per-mode static copies and the
   constant modulation index is folded in. The blanker
   leaves its input untouched, counting -32768 as 32767
   the way the in-place rewrite amounts to.
   Verification compares candidate counts and rows
   against oracle vectors over strong, weak, dual,
   noise-only, mid-period, and long-period inputs; two
   weak long-period sidelobe rows sit on adjacent
   coarse-grid ties that FFT-library rounding breaks
   oppositely, so their peaks check neighboring cells
   of comparable height. Probes at further periods
   check exact, and the full table is
   transcription-checked.

3. Demodulation. Done in `fst4demod`. The symbol
   correlations with tone powers, the two sync quality
   gates, the multi-block noncoherent bit LLRs with
   normalization, and the data-bit gather are ported.
   Verification compares tone powers, LLR blocks, and
   gate outcomes against oracle vectors over strong,
   weak, dual-signal, noise-only, mid-period, and
   long-period frames, including jittered framing
   offsets.

4. LDPC decode. Done in `fst4decode`. The hybrid
   belief-propagation and ordered-statistics decoder
   with CRC check, message unpack with unwhitening, and
   the SNR estimate are ported; the standalone BP
   routine is simulator-only and stays out, the shared
   index sort is reused, and the codec gains raw-encode
   and unwhiten entries for the OSD generator build and
   message recovery. Verification decodes chained
   fixture LLRs across blocksizes and synthetic LLRs
   with hard flips covering clean, BP, OSD-rescue,
   channel-OSD, and failure regimes, plus SNR
   vectors.

5. A-priori decode. Done in `fst4ap`. The whitened
   callsign AP vector from the packed mycall/hiscall
   RR73 exchange, the QSO-progress pass schedule with
   CQ-only forcing, and the six pin types with the
   mycall/hiscall guards are ported; the codec gains a
   whiten entry for the AP and fixed-hypothesis tables.
   Verification compares AP vectors over standard,
   short, and compound calls, the pass schedule, the
   fixed tables through pin application, direct
   synthetic-LLR rescue and guard-skip rows with exact
   codewords, and chained strong-signal rows where
   right priors converge by BP and wrong priors
   recover by OSD.

6. Slot driver. Done in `fst4slot` with the
   `fst4decode` WAV tool. The blanker schedule loop,
   the candidate loop with time jitter and block
   retries, the a-priori passes by QSO state,
   duplicate suppression, and the decode callback are
   ported, with the blanker-loop near gate riding a
   loop-search entry on `fst4sync`; weak-signal
   branches, the Doppler report, and file outputs stay
   out. The callback sync carries the finder rough
   SNR and w50 reads 0, where upstream passes
   uninitialized slots. Verification replays single,
   weak, mixed, duplicate, noise-only, long-period,
   and time-shifted inputs comparing callback rows
   and per-candidate reports, plus depth,
   blanker-loop, reorder, and QSO-progress variants.

7. FST4W mode. Done in `fst4wdecode` with the
   weak-signal branches on `fst4slot` and `-W`/`-S`/`-H`
   on the tool. The (240,74) hybrid decoder is ported
   beside the message codec: belief propagation with
   CRC check, two-basis ordered-statistics search with
   the stricter gate, the exact piecewise-linear atanh,
   and first-vector-wins ntype numbering. The slot
   gains the weak-signal search window, the full-length
   decode with hash print and seen-call learning, and
   the reduced-effective-length retry at full depth,
   accepted only against seen calls; the AP path, the
   near gate, and the candidate reorder stay off there
   while the callsign setup still runs for hash-table
   seeding. Each decode re-seeds the working set from
   the caller list and exposes the learned set; file
   persistence stays out. Verification pins synthetic
   clean, BP-win, OSD-win, failure, false-decode, and
   parameter-corner rows with exact codewords, chained
   fixture rows, and slot replays comparing callback
   rows, per-candidate reports, and learned sets over
   base, learning, retry-accept, retry-reject, deep-OSD,
   hash print on and off, duplicate, out-of-window,
   no-op flag, WSPR subtype, hash resolve and miss,
   blanker-loop, and full-set-shift inputs.

## Deferred

- The plotspec-gated Doppler spread report stays out.
- Decode statistics files and the seen-calls file stay
  out; the retry that depends on the seen-calls file
  resolves against a caller-provided list.
- The orphan second bitmetrics routine and the LDPC
  simulators stay out.
- Live early-decode stages stay out; the slot covers
  the single-shot disk path.
