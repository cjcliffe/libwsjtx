# DSP foundation

Shared math every decoder module builds on.

- `complex` — single-precision complex type with inline operators.
  Header-only. Exists because MSVC C mode provides no `<complex.h>`.
- `fft` — real-input forward FFT returning spectra or
  magnitude-squared bins. Wraps the vendored kissfft; plans carry
  their own scratch so transforms allocate nothing.
- `window` — Hann and Hamming windows plus in-place application.

## Third-party code

`external/` holds pristine third-party sources, each with its license
and a `VERSION` file pinning the upstream commit:

- kissfft (BSD-3-Clause) — real 1-D FFT subset. Arbitrary sizes,
  float precision, no platform code.
