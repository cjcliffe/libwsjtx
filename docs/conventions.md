# API conventions

- Language: C99 with extensions off. No platform headers in `src/` or
  `include/`; platform code stays in tests and examples.
- Naming: everything public starts with `wsjtx_`. One public header per
  module at `include/wsjtx/<module>.h` with guard `WSJTX_<MODULE>_H`.
- Memory: the caller provides buffers. Entry points take output buffers
  and lengths; the signal path performs no allocation.
- State: no global mutable state. Stateful modules expose an opaque
  context created and released by `alloc`/`free`; init-time allocation
  is allowed, and `alloc` reports failure with NULL.
- Errors: each module header documents its own failure reporting:
  NULL from `alloc`, negative returns from fallible calls, `void`
  where a call cannot fail.
- Comments: public headers carry one-line doc comments on every type
  and function. Implementation comments explain non-obvious reasoning,
  not what the code already says.
- Tests: every module ships a `tests/test_<module>.c`. Foundation
  modules verify against synthetic signals with known answers;
  decoder modules verify against reference vectors committed
  as `.inc` files beside the tests.
- License: new files carry an SPDX GPL-3.0-or-later header. Ported
  files additionally credit the upstream WSJT-X authors and name the
  upstream source file and release they were ported from.
