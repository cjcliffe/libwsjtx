# Using libwsjtx

C99 library for the WSJT-X weak-signal modes. Decoders take audio
and report messages; encoders take messages and render audio.

## Build and link

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

Link the `wsjtx` library with its include dir; the
vendored DSP objects fold into the archive. It builds
static by default; pass `-DBUILD_SHARED_LIBS=ON` for a
shared library. Pass `-DWSJTX_BUILD_TESTS=OFF` to skip
the tests and tools.

## Concepts

- Rate: everything runs at 12000 Hz. `resample` converts
  other rates; receivers take 16-bit PCM, except JT65
  which takes float and WSPR which conditions PCM to
  complex baseband first.
- Workspaces: stateful modules expose an opaque type with
  `alloc` and NULL-safe `free`. `alloc` returns NULL on
  failure; workspaces hold no globals and are not shared
  across threads.
- Buffers: the caller provides all buffers. Length
  constants live next to each entry point; the signal
  path performs no allocation.
- Reports: slot decoders fire a callback per accepted
  decode with a caller context pointer.
- Failures: fallible calls return NULL or a negative
  value; `void` calls cannot fail. Headers document the
  contract per call.

## Receive

The per-mode `slot` module is the whole receiver:
allocate it, fill its options struct, call decode over
one capture, read messages from the callback.

| Mode | Decode over | Input |
| ---- | ----------- | ----- |
| FT8 | `ft8slot_decode` | `FT8SLOT_NMAX` int16 |
| FT4 | `ft4slot_decode` | `FT4SLOT_NMAX` int16 |
| FST4 | `fst4slot_decode` | `fst4slot_nmax` int16 |
| JT65 | `jt65slot_decode` | float to `JT65SLOT_NMAX` |
| JT9 | `jt9slot_decode` | int16 past `JT9SLOT_NPTS8` |
| JT4 | `jt4slot_decode` | int16 `MINPTS` to `MAXPTS` |
| Q65 | `q65slot_decode` | `ntrperiod` seconds of int16 |
| MSK144 | `msk144slot_decode` | `MSK144SLOT_NZ` int16 blocks |
| WSPR | `wsprsync_condition` then `wsprslot_decode` | `WSPR_NFFT2` complex |
| JTTY | `jttyslot_decode` | int16 capture |
| JTTY streaming | `jttyrx_begin`/`process`/`take` | int16 feeds |
| Echo | `echodecode_run` | `ECHODECODE_N` int16 |

Notes:

- JT65 also offers `oneshot` for a single known
  frequency and time offset; `decode` runs the full
  search over a band.
- MSK144 decodes one block per call and writes a
  report line; call it per block down the capture.
- WSPR conditions a two-minute capture to 375 Hz
  complex samples before the slot decode; the slot
  mutates its input during subtraction.
- EchoCall rides a parameter block in the first
  samples; `echocode_save` writes it and the
  decoder reads it back.
- JTTY streaming keeps assemblies across feeds:
  `begin` a reception, `process` each retained
  buffer from `next_required`, `take` updates
  after each call, and `end` at the stream end.
  Sample numbers are absolute with the first
  stream sample at 1.
- The `tools/` decoders show the full flow per
  mode, including WAV input and resampling. The
  WAV reader itself ships with the tests, not the
  library.

Minimal FT8 decode:

    #include <wsjtx/ft8slot.h>

    static void on_decode(void *ctx, float sync, int nsnr,
        float xdt, float f1, const char msg[38], int nap,
        float qual)
    {
        (void)ctx; (void)sync; (void)nsnr;
        (void)xdt; (void)f1; (void)nap; (void)qual;
        printf("%.37s\n", msg);
    }

    wsjtx_ft8slot_t *slot = wsjtx_ft8slot_alloc();
    wsjtx_ft8slot_opts_t opts;
    int16_t iwave[WSJTX_FT8SLOT_NMAX];

    memset(&opts, 0, sizeof(opts));
    opts.nfqso = 1500;
    opts.nfa = 100;
    opts.nfb = 3000;
    opts.ndepth = 3;
    fill_capture(iwave);
    wsjtx_ft8slot_decode(slot, iwave, &opts, on_decode,
        NULL, NULL);
    wsjtx_ft8slot_free(slot);

## Transmit

Encoding runs messages to channel tones through the
mode's code module; `mod` paints tones to waveform.

| Mode | Tones from | Paint with |
| ---- | ---------- | ---------- |
| FT8 | `ft8code_encode` | `ft8wave` |
| FT4 | `ft4code_encode` | `ft4wave` |
| FST4 | `fst4code_encode` | `fst4wave` |
| JTTY | `jttycode` tones | `jttywave` |
| JT65 | `jt65code_gen` | `fsk_frac` |
| JT9 | `jt9code_gen9` | `fsk_tx` |
| JT4 | `jt4code_gen4` | `fsk_q` |
| Q65 | `q65code_encode` | `fsk_q` |
| MSK144 | `msk144code_genmsk` | `fsk_q` |
| WSPR | `wsprcode_channel_symbols` | `fsk_tx` |
| Echo | `echocode_gen` | `fsk_tx` |

Notes:

- The 77-bit modes pack text with `jt77code_pack77`
  before their code module; the JT65-family modes
  pack inside their `gen` calls.
- Paints take base frequency, tone spacing, and
  samples per symbol from the mode: JT65 spaces by
  its keying rate over a fractional symbol,
  WSPR centers tones at tone minus 1.5, MSK144
  paints two tones a kilohertz apart.
- `fsk_q` writes one sample short of nsym times
  nsps, matching the simulators; `fsk_frac`
  returns its written count.
- `jt65code_gen` handles the `@` tuning prefix and
  the RO/RRR/73 shorthand messages.
- Scale float paints to int16 for playback; the
  test synth shows the level conventions.

Minimal JT65 encode:

    #include <wsjtx/jt65code.h>
    #include <wsjtx/mod.h>

    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    static int itone[126];
    static wsjtx_complex_f wave[126 * 4460];
    char msgsent[23];
    double baud = 11025.0 / 4096.0;
    int itype, n, i;
    int16_t pcm[126 * 4460];

    wsjtx_jt65code_gen(code, "CQ K1ABC FN42", 0,
        msgsent, itone, &itype);
    n = wsjtx_mod_fsk_frac(itone, 126,
        12000.0 / baud, 12000.0, baud, 1500.0,
        wave);
    for (i = 0; i < n; i++)
        pcm[i] = (int16_t)(32767.0 * wave[i].im);
    play(pcm, n);
    wsjtx_jt65code_free(code);

## Foundation modules

- `fft`: real and complex transforms over kissfft.
- `resample`: rational sample-rate conversion.
- `window`: analysis window functions.
- `complex`: single-precision complex helpers.
- `jt77code`: 77-bit message packing shared by the
  modern modes.
- `version`: library version string.

## Stays out

Live capture, audio input and output, rig control,
transmit timing, file formats, and channel fading
belong to the application. Short-time Fourier
plumbing and plot scaling stay in the caller's
display code.
