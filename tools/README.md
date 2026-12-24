# Tools

Developer utilities, built with the tests:

- `wavinfo <file.wav>` — prints WAV format, level stats, and the
  strongest spectral peaks of the first second.
- `jt65decode <file.wav>` — decodes JT65A from a WAV file,
  resampling to 12 kHz as needed. Accepts `-f lo,hi` (search
  range), `-m minsync`, `-t ntrials`, and `-a naggressive`.
