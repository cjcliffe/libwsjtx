# Tools

Developer utilities, built with the tests:

- `wavinfo <file.wav>` — prints WAV format, level stats, and the
  strongest spectral peaks of the first second.
- `jt65decode <file.wav>` — decodes JT65 from a WAV file,
  resampling to 12 kHz as needed. Accepts `-f lo,hi` (search
  range), `-m minsync`, `-t ntrials`, `-a naggressive`,
  `-M mode` (1/A, 2/B, or 4/C), and `-p passes` (1-4).
- `q65decode <file.wav>` — decodes one Q65 period from a WAV
  file, resampling to 12 kHz as needed; longer input
  decodes the first period. Accepts `-T period`
  (15/30/60/120/300), `-M submode` (A-D), `-f fqso`,
  `-t ntol`, `-r fa,fb`, `-d depth` (1-3), `-D maxdrift`
  (0-49), `-u nutc`, `-e emedelay`, `-c` (clear averages),
  `-m mycall`, and `-h hiscall`. Prints nutc, sync SNR,
  integer SNR, time offset, frequency, dB SNR, message,
  and decode flag per row.
- `ft8decode <file.wav>` — decodes one FT8 slot from a WAV
  file, resampling to 12 kHz as needed; longer input
  decodes the first 15 s. Accepts `-d depth` (1-3),
  `-f fqso`, `-x nftx`, `-r fa,fb`, `-e emedelay`,
  `-m mycall`, `-h hiscall`, `-C contest`, `-Q qso`,
  `-A` (a-priori), `-c` (AP CQ-only), `-w apwid`, and
  `-n` (narrow around fqso). Prints sync, integer SNR,
  time offset, frequency, message, AP type, and quality
  per row.
- `ft4decode <file.wav>` — decodes one FT4 slot from a WAV
  file, resampling to 12 kHz as needed; longer input
  decodes the first 6.0 s. Accepts `-d depth` (1-3),
  `-f fqso`, `-r fa,fb`, `-m mycall`, `-h hiscall`,
  `-C contest`, `-Q qso`, and `-c` (AP CQ-only). Prints
  sync, integer SNR, time offset, frequency, message,
  AP type, and quality per row.
- `fst4decode <file.wav>` — decodes one FST4 slot from a
  WAV file, resampling to 12 kHz as needed; longer
  input decodes the first period. Accepts `-T period`
  (15/30/60/120/300/900/1800), `-d depth` (1-3),
  `-f fqso`, `-r fa,fb`, `-e emedelay`, `-m mycall`,
  `-h hiscall`, `-Q qso`, `-c` (AP CQ-only), `-t ntol`,
  `-E nexp` (blanker schedule), `-W` (FST4W mode),
  `-S seenfile` (seen calls, one per line), and `-H`
  (numeric hash print). Prints sync, integer SNR,
  time offset, frequency, message, AP type, quality,
  and period per row.
- `wsprdecode <file.wav>` — decodes WSPR from a WAV
  file, resampling to 12 kHz as needed; longer input
  decodes the first two minutes. Accepts `-B` (two
  passes), `-C maxcycles`, `-d` (dense candidates),
  `-e dialerr`, `-f dialfreq`, `-J` (stack decode),
  `-m` (15-minute mode), `-o ndepth`, `-q` (quick),
  `-s` (single pass), `-v` (verbose), `-w` (wide),
  and `-z bias`. Prints time, SNR, time offset,
  frequency, drift, and message per row.
- `jt4decode <file.wav>` — decodes one JT4 frame from a
  WAV file, resampling to 12 kHz as needed; longer
  input decodes the first minute. Accepts `-q fqso`,
  `-t ntol`, `-d depth` (bits: 16 average, 32 deep),
  `-b submode` (0-6 for A-G), `-s minsync`, `-w minw`,
  `-u nutc`, `-c` (clear averages), `-m mycall`,
  `-h hiscall`, `-g hisgrid`, and `-C call3file`
  (deep-search candidates). Prints integer SNR, time
  offset, frequency, sync flags, message, quality,
  width, and average flags per row, plus the average
  slots when averaging runs.
