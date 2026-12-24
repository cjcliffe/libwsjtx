# Tools

Developer utilities, built with the tests:

- `wavinfo <file.wav>` — prints WAV format, level stats, and the
  strongest spectral peaks of the first second.
- `jt65decode <file.wav>` — decodes JT65 from a WAV file,
  resampling to 12 kHz as needed. Accepts `-f lo,hi` (search
  range), `-m minsync`, `-t ntrials`, `-a naggressive`,
  `-M mode` (1/A, 2/B, or 4/C), and `-p passes` (1-4).
