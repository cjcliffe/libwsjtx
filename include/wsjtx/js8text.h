// Copyright (c) Charles J. Cliffe
// SPDX-License-Identifier: GPL-2.0+
#ifndef WSJTX_JS8TEXT_H
#define WSJTX_JS8TEXT_H

/* JS8 text codecs ported from the js8call v2.3.1 Varicode and
 * JSC layers: bit helpers, the default huffman table, and the
 * (s,c)-dense word codec. Bits are uint8_t 0/1 with nonzero
 * read as 1; functions returning int give a count or -1 when
 * a buffer is too small. */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Bit helpers. int_to_bits pads to expected bits without
 * truncating longer values. */
int wsjtx_js8t_int_to_bits(uint64_t v, int expected,
    uint8_t *out, size_t cap);
uint64_t wsjtx_js8t_bits_to_int(const uint8_t *bits,
    size_t n);
uint64_t wsjtx_js8t_bits_to_int_at(const uint8_t *bits,
    size_t n, size_t start, size_t len);
int wsjtx_js8t_str_to_bits(const char *s, uint8_t *out,
    size_t cap);
int wsjtx_js8t_bytes_to_bits(const uint8_t *in, size_t n,
    uint8_t *out, size_t cap);
int wsjtx_js8t_bits_to_str(const uint8_t *bits, size_t n,
    char *out, size_t cap);

/* Huffman codec over the baked default table. */
int wsjtx_js8t_is_huff_char(uint16_t u);
int wsjtx_js8t_is_huff_input(uint16_t u);
int wsjtx_js8t_huff_code(uint16_t u, uint8_t *out,
    size_t cap);

typedef struct {
    int chars;
    uint8_t bits[8];
    int nbits;
} wsjtx_js8t_huff_pair_t;

int wsjtx_js8t_huff_encode(const uint16_t *in, size_t n,
    wsjtx_js8t_huff_pair_t *out, int max_pairs);
int wsjtx_js8t_huff_decode(const uint8_t *bits, size_t n,
    uint16_t *out, size_t cap);

/* JSC word codec. Words are Latin-1 byte strings. */
int wsjtx_js8t_jsc_lookup(const char *word, uint32_t *index);
int wsjtx_js8t_jsc_exists(const char *word, uint32_t *index);
int wsjtx_js8t_jsc_codeword(uint32_t index, int separate,
    uint8_t *out, size_t cap);

typedef struct {
    uint8_t bits[32];
    int nbits;
    int chars;
} wsjtx_js8t_jsc_pair_t;

int wsjtx_js8t_jsc_compress(const uint16_t *in, size_t n,
    wsjtx_js8t_jsc_pair_t *out, int max_pairs);
int wsjtx_js8t_jsc_decompress(const uint8_t *bits, size_t n,
    uint16_t *out, size_t cap);
int wsjtx_js8t_extended_chars(uint16_t *out, size_t cap);
uint32_t wsjtx_js8t_jsc_table_hash(void);

#ifdef __cplusplus
}
#endif
#endif
