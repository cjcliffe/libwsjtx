# API conventions

- Language: C99 with extensions off. No platform headers in `src/` or
  `include/`; platform code stays in tests and examples.
- Naming: everything public starts with `wsjtx_`. One public header per
  module at `include/wsjtx/<module>.h` with guard `WSJTX_<MODULE>_H`.
- Memory: the caller provides buffers. Decode entry points take output
  buffers and lengths; the library performs no allocation in the
  signal path.
- Allocation: init/alloc entry points may allocate and report failure
  with NULL; the signal path itself performs no allocation.
- State: no global mutable state. Decoders that need state take a
  context struct the caller allocates, usually with a
  `wsjtx_<module>_init` function.
- Errors: functions return 0 on success and a negative value on error.
  Each module header documents the codes it can return.
- Tests: every module ships a `tests/test_<module>.c` verified against
  reference vectors in `vectors/<module>/`.
- License: new files carry an SPDX GPL-3.0-or-later header. Ported
  files additionally credit the upstream WSJT-X authors and name the
  upstream source file and release they were ported from.
