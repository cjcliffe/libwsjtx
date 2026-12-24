# Vendored QRA codec

Encoding and decoding for the Q65 LDPC code, from the WSJT-X
`lib/qra/q65` sources (the qracodes project by Nico Palermo,
IV3NWV, GPL-3.0-or-later). Only the files needed to build the
codec are vendored; simulator helpers, Fortran shims, and test
mains are intentionally left out.

The C sources are kept byte-identical to upstream. Since they
export generic global symbols, `namespace.h` renames them into
the `wsjtx_` namespace: it is force-included when building this
directory and explicitly included by library sources that use
these headers.
