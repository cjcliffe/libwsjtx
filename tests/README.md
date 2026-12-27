# Tests

Each `test_<name>.c` builds a program that returns 0 on success and nonzero
on failure, registered with CTest in `CMakeLists.txt`. Run them with:

    ctest --test-dir build --output-on-failure

Decoder tests consume reference vectors committed as `.inc`
files beside the tests and compare decoder output against
the expected values stored in them. The shared synth
(`synth.c`) renders each mode's modulator procedurally so
vectors regenerate identically on both the oracle and
library sides.

Shared test support lives alongside the tests (`wav.c`, built as the
`wavutil` library).
