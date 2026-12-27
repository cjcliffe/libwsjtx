# JTTY Port Plan

Port WSJT-X JTTY to C as `jttycode`/`jttyfec`/
`jttysync`/`jttydemod`/`jttydecode`/`jttyslot`, unit
by unit against a gfortran oracle. JTTY is a
4-GFSK contest mode at 31.25 baud with 1.888-second
frames; each frame carries one source atom behind a
CRC and a tail-biting convolutional code. The mode
exists only on the beta line, so its oracle builds
from the newest beta tag in a separate checkout
while the older modes stay on their original tree.
The shared callsign grammar rides on `jt77code`.

## Units

0. Oracle and synth. Done in `tests/synth.c`. The
   upstream JTTY sources build with gfortran outside
   the product build for truth. The C test synth
   renders the 4-GFSK modulator procedurally from
   channel tones with LCG noise; the simulator's
   fading models stay out. Verification compares the
   render against the simulator output and round-trips
   a synth file through the oracle decode.

1. Message layer. Done in `jttycode`. The source
   atoms, the minimum-frame packing pass, the frame
   bit layout with the end-of-message and reserved
   bits, and the tone mapping are ported.
   Verification pins frames over calls, exchanges,
   control phrases, and free text with each
   exchange profile against oracle vectors.

2. Error control. Done in `jttyfec`. The CRC, the
   tail-biting encode, and the decode ladder with
   the list fallback are ported. Verification
   decodes chained fixture correlations and
   synthetic correlations covering clean, rescue,
   and failure regimes with exact payloads.

3. Sync search. Done in `jttysync`. The analytic
   front end, the sync surface with the chirp and
   full-FFT paths, the channel and candidate
   search with peak refinement, and the sync-tone
   gate with the SNR estimate are ported; the
   memoization caches stay out as pure
   recomputation. Verification compares pass-1
   candidate rows through the first in-pass decode
   against oracle debug rows over strong, weak,
   noisy, and offset inputs; later rows gate
   subtracted data and belong to the slot unit.

4. Demodulation. Done in `jttydemod`. The payload
   symbol correlators with half-symbol offsets are
   ported. Verification compares correlations
   against oracle vectors over framed inputs with
   timing offsets.

5. Frame decode. Done in `jttydecode`. The
   candidate decode tail from mixing through
   correlation, error control, unpack, and the
   re-encoded SNR is ported. Verification replays
   framed inputs comparing text, tones, and
   scores.

6. Slot driver. Done in `jttyslot` with the
   `jttydecode` WAV tool. The stepping loop, the
   candidate sweep with subtraction and retro
   passes, the message assembly with continuation
   and alias rejection, and the decode callback
   are ported. Verification replays single,
   multi-frame, and overlapping inputs comparing
   callback rows.

## Deferred

- The live single-decode search stays out with
  live capture; the disk path covers the decode
  tail.
- The C++ transmit host, audio capture, and N1MM
  integration stay out; the library covers
  receive and message packing.
- The simulator's fading models stay out of the
  synth; the procedural render covers testing.
- OpenMP stays out; the port is single-threaded.
- Live capture stays out; the slot covers the
  single-shot disk path.
