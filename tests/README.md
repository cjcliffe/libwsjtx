# Tests

Each `test_<name>.c` builds a program that returns 0 on success and nonzero
on failure, registered with CTest in `CMakeLists.txt`. Run them with:

    ctest --test-dir build --output-on-failure

Decoder tests consume reference vectors from `vectors/` and compare
decoder output against the expected transcripts stored alongside them.

Shared test support lives alongside the tests (`wav.c`, built as the
`wavutil` library).
