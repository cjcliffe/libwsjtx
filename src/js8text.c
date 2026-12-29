// Copyright (c) Charles J. Cliffe
// SPDX-License-Identifier: GPL-2.0+
#include <string.h>
#include <wsjtx/js8text.h>
#include "js8jscdata.h"

int wsjtx_js8t_int_to_bits(uint64_t v, int expected,
    uint8_t *out, size_t cap)
{
    uint8_t tmp[64];
    int n = 0, i, o = 0;

    while (v != 0) {
        tmp[n++] = (uint8_t)(v & 1);
        v >>= 1;
    }
    while (o + n < expected) {
        if ((size_t)o >= cap)
            return -1;
        out[o++] = 0;
    }
    for (i = n - 1; i >= 0; i--) {
        if ((size_t)o >= cap)
            return -1;
        out[o++] = tmp[i];
    }
    return o;
}

uint64_t wsjtx_js8t_bits_to_int(const uint8_t *bits,
    size_t n)
{
    uint64_t v = 0;
    size_t i;

    for (i = 0; i < n; i++)
        v = (v << 1) + (bits[i] != 0 ? 1u : 0u);
    return v;
}

uint64_t wsjtx_js8t_bits_to_int_at(const uint8_t *bits,
    size_t n, size_t start, size_t len)
{
    uint64_t v = 0;
    size_t i;

    if (start > n)
        return 0;
    if (len > n - start)
        len = n - start;
    for (i = 0; i < len; i++) {
        v = (v << 1) +
            (bits[start + i] != 0 ? 1u : 0u);
    }
    return v;
}

int wsjtx_js8t_str_to_bits(const char *s, uint8_t *out,
    size_t cap)
{
    size_t o = 0, i;

    for (i = 0; s[i] != 0; i++) {
        if (o >= cap)
            return -1;
        out[o++] = s[i] == '1' ? 1u : 0u;
    }
    return (int)o;
}

int wsjtx_js8t_bytes_to_bits(const uint8_t *in, size_t n,
    uint8_t *out, size_t cap)
{
    size_t i;

    if (n > cap)
        return -1;
    for (i = 0; i < n; i++)
        out[i] = in[i] == 0x01 ? 1u : 0u;
    return (int)n;
}

int wsjtx_js8t_bits_to_str(const uint8_t *bits, size_t n,
    char *out, size_t cap)
{
    size_t i;

    if (n + 1 > cap)
        return -1;
    for (i = 0; i < n; i++)
        out[i] = bits[i] != 0 ? '1' : '0';
    out[n] = 0;
    return (int)n;
}

/* Default huffman table in map order. */
static const struct {
    uint16_t unit;
    const char *code;
} huff_table[] = {
    { 0x20, "01" }, { 0x21, "1011000" },
    { 0x22, "1010101" }, { 0x2B, "1100000" },
    { 0x2D, "1100001" }, { 0x2E, "1110100" },
    { 0x2F, "11101010" }, { 0x30, "0010101" },
    { 0x31, "0010001" }, { 0x32, "0001001" },
    { 0x33, "0000101" }, { 0x34, "11110101" },
    { 0x35, "0000100" }, { 0x36, "11110000" },
    { 0x37, "11101011" }, { 0x38, "11110001" },
    { 0x39, "11110100" }, { 0x3F, "1011001" },
    { 0x41, "0011" }, { 0x42, "1111001" },
    { 0x43, "110001" }, { 0x44, "111011" },
    { 0x45, "100" }, { 0x46, "001001" },
    { 0x47, "000101" }, { 0x48, "00011" },
    { 0x49, "11100" }, { 0x4A, "0010100" },
    { 0x4B, "1100100" }, { 0x4C, "110011" },
    { 0x4D, "101011" }, { 0x4E, "10111" },
    { 0x4F, "11111" }, { 0x50, "1111011" },
    { 0x51, "0010000" }, { 0x52, "00000" },
    { 0x53, "10100" }, { 0x54, "1101" },
    { 0x55, "101101" }, { 0x56, "1100101" },
    { 0x57, "001011" }, { 0x58, "1010100" },
    { 0x59, "000011" }, { 0x5A, "0001000" },
};
#define NHUFF (int)(sizeof(huff_table) / sizeof(huff_table[0]))

int wsjtx_js8t_is_huff_char(uint16_t u)
{
    int i;

    for (i = 0; i < NHUFF; i++) {
        if (huff_table[i].unit == u)
            return 1;
    }
    return 0;
}

int wsjtx_js8t_is_huff_input(uint16_t u)
{
    /* Uppercase-then-member check from the data packer.
     * Only ASCII lowers and two singles upper into keys. */
    if (wsjtx_js8t_is_huff_char(u))
        return 1;
    if (u >= 'a' && u <= 'z' &&
        wsjtx_js8t_is_huff_char((uint16_t)(u - 32)))
        return 1;
    return u == 0x017F || u == 0x0131;
}

int wsjtx_js8t_huff_code(uint16_t u, uint8_t *out,
    size_t cap)
{
    int i;

    for (i = 0; i < NHUFF; i++) {
        size_t k = 0;

        if (huff_table[i].unit != u)
            continue;
        while (huff_table[i].code[k] != 0) {
            if (k >= cap)
                return -1;
            out[k] = huff_table[i].code[k] == '1' ?
                1u : 0u;
            k++;
        }
        return (int)k;
    }
    return 0;
}

int wsjtx_js8t_huff_encode(const uint16_t *in, size_t n,
    wsjtx_js8t_huff_pair_t *out, int max_pairs)
{
    size_t i;
    int total = 0;

    for (i = 0; i < n; i++) {
        if (!wsjtx_js8t_is_huff_char(in[i]))
            continue;
        if (total < max_pairs) {
            out[total].chars = 1;
            out[total].nbits = wsjtx_js8t_huff_code(in[i],
                out[total].bits, 8);
        }
        total++;
    }
    return total;
}

int wsjtx_js8t_huff_decode(const uint8_t *bits, size_t n,
    uint16_t *out, size_t cap)
{
    size_t pos = 0, o = 0;

    /* The codes are prefix-free, so the single matching
     * code at each position is forced. */
    while (pos < n) {
        int i, hit = -1;

        for (i = 0; i < NHUFF; i++) {
            size_t k = 0;

            while (huff_table[i].code[k] != 0 &&
                pos + k < n &&
                (bits[pos + k] != 0) ==
                (huff_table[i].code[k] == '1'))
                k++;
            if (huff_table[i].code[k] == 0) {
                hit = i;
                break;
            }
        }
        if (hit < 0)
            break;
        if (o >= cap)
            return -1;
        out[o++] = huff_table[hit].unit;
        pos += strlen(huff_table[hit].code);
    }
    return (int)o;
}

static const char *lstr(const wsjtx_js8t_jsc_list_t *t)
{
    return wsjtx_js8t_jsc_map[t->ref].str;
}

int wsjtx_js8t_jsc_lookup(const char *word, uint32_t *index)
{
    uint32_t i, j;

    for (i = 0; i < 103; i++) {
        const wsjtx_js8t_jsc_list_t *p =
            &wsjtx_js8t_jsc_prefix[i];

        if (word[0] != lstr(p)[0])
            continue;
        if (p->size == 1) {
            if (index != 0)
                *index = (uint32_t)wsjtx_js8t_jsc_list[
                    p->index].index;
            return 1;
        }
        for (j = (uint32_t)p->index;
            j < (uint32_t)p->index + (uint32_t)p->size;
            j++) {
            const wsjtx_js8t_jsc_list_t *e =
                &wsjtx_js8t_jsc_list[j];

            if (strncmp(word, lstr(e), (size_t)e->size) ==
                0) {
                if (index != 0)
                    *index = (uint32_t)e->index;
                return 1;
            }
        }
        if (index != 0)
            *index = 0;
        return 0;
    }
    if (index != 0)
        *index = 0;
    return 0;
}

int wsjtx_js8t_jsc_exists(const char *word, uint32_t *index)
{
    uint32_t idx = 0;

    if (!wsjtx_js8t_jsc_lookup(word, &idx)) {
        if (index != 0)
            *index = 0;
        return 0;
    }
    if (index != 0)
        *index = idx;
    return wsjtx_js8t_jsc_map[idx].size ==
        (int)strlen(word);
}

int wsjtx_js8t_jsc_codeword(uint32_t index, int separate,
    uint8_t *out, size_t cap)
{
    uint32_t vals[16];
    int lens[16], m = 0, i, b, o = 0;
    uint32_t x = index / 7;

    vals[m] = ((index % 7) << 1) +
        (separate != 0 ? 1u : 0u);
    lens[m] = 5;
    m++;
    while (x > 0) {
        x -= 1;
        vals[m] = (x % 9) + 7;
        lens[m] = 4;
        m++;
        x /= 9;
    }
    for (i = m - 1; i >= 0; i--) {
        for (b = lens[i] - 1; b >= 0; b--) {
            if ((size_t)o >= cap)
                return -1;
            out[o++] = (uint8_t)((vals[i] >> b) & 1);
        }
    }
    return o;
}

static char latin1(uint16_t u)
{
    return u <= 0xFF ? (char)u : '?';
}

static int lookup_units(const uint16_t *w, size_t wn,
    uint32_t *index)
{
    uint32_t i, j;
    char first = latin1(w[0]);

    for (i = 0; i < 103; i++) {
        const wsjtx_js8t_jsc_list_t *p =
            &wsjtx_js8t_jsc_prefix[i];
        size_t k;

        if (first != lstr(p)[0])
            continue;
        if (p->size == 1) {
            *index = (uint32_t)wsjtx_js8t_jsc_list[
                p->index].index;
            return 1;
        }
        for (j = (uint32_t)p->index;
            j < (uint32_t)p->index + (uint32_t)p->size;
            j++) {
            const wsjtx_js8t_jsc_list_t *e =
                &wsjtx_js8t_jsc_list[j];
            const char *s = lstr(e);

            if ((size_t)e->size > wn)
                continue;
            for (k = 0; k < (size_t)e->size; k++) {
                if (latin1(w[k]) != s[k])
                    break;
            }
            if (k == (size_t)e->size) {
                *index = (uint32_t)e->index;
                return 1;
            }
        }
        return 0;
    }
    return 0;
}

int wsjtx_js8t_jsc_compress(const uint16_t *in, size_t n,
    wsjtx_js8t_jsc_pair_t *out, int max_pairs)
{
    size_t start = 0, wi = 0, nwords = 1, i;
    int total = 0;

    for (i = 0; i < n; i++) {
        if (in[i] == 0x20)
            nwords++;
    }
    for (i = 0; i <= n; i++) {
        static const uint16_t sp[1] = { 0x20 };
        const uint16_t *w;
        size_t wn, ws = start;
        int is_last, is_space = 0;

        if (i < n && in[i] != 0x20)
            continue;
        is_last = wi + 1 == nwords;
        wi++;
        if (ws == i && !is_last) {
            w = sp;
            wn = 1;
            is_space = 1;
        } else {
            w = in + ws;
            wn = i - ws;
        }
        start = i + 1;
        while (wn > 0) {
            uint32_t index = 0;
            const wsjtx_js8t_jsc_map_t *t;
            size_t take;
            int last, sep;

            if (!lookup_units(w, wn, &index))
                break;
            t = &wsjtx_js8t_jsc_map[index];
            take = (size_t)t->size;
            if (take > wn)
                take = wn;
            w += take;
            wn -= take;
            last = wn == 0;
            sep = last && !is_space && !is_last;
            if (total < max_pairs) {
                out[total].nbits =
                    wsjtx_js8t_jsc_codeword(index, sep,
                        out[total].bits, 32);
                out[total].chars = t->size + (sep ? 1 : 0);
            }
            total++;
        }
    }
    return total;
}

int wsjtx_js8t_jsc_decompress(const uint8_t *bits, size_t n,
    uint16_t *out, size_t cap)
{
    uint32_t base[8], pwr = 1;
    size_t i = 0, o = 0;
    int k;

    base[0] = 0;
    for (k = 1; k < 8; k++) {
        base[k] = base[k - 1] + 7u * pwr;
        pwr *= 9u;
    }
    for (;;) {
        uint32_t j = 0;
        int nk = 0, sep = 0, nb;

        for (;;) {
            if (i + 4 > n)
                return (int)o;
            nb = (bits[i] != 0 ? 8 : 0) +
                (bits[i + 1] != 0 ? 4 : 0) +
                (bits[i + 2] != 0 ? 2 : 0) +
                (bits[i + 3] != 0 ? 1 : 0);
            i += 4;
            if (nb < 7)
                break;
            j = j * 9 + (uint32_t)(nb - 7);
            nk++;
        }
        if (i < n && bits[i] != 0)
            sep = 1;
        i++;
        /* Upstream indexes base[] out of bounds past 7;
         * stop instead. */
        if (j >= 262144 || nk >= 8)
            return (int)o;
        j = j * 7 + (uint32_t)nb + base[nk];
        if (j >= 262144)
            return (int)o;
        {
            const char *s = wsjtx_js8t_jsc_map[j].str;

            while (*s != 0) {
                if (o >= cap)
                    return -1;
                out[o++] =
                    (uint16_t)(unsigned char)*s;
                s++;
            }
            if (sep) {
                if (o >= cap)
                    return -1;
                out[o++] = 0x20;
            }
        }
    }
}

int wsjtx_js8t_extended_chars(uint16_t *out, size_t cap)
{
    size_t o = 0;
    uint32_t i;

    for (i = 0; i < 103; i++) {
        const wsjtx_js8t_jsc_list_t *p =
            &wsjtx_js8t_jsc_prefix[i];

        if (p->size != 1)
            continue;
        if (o >= cap)
            return -1;
        out[o++] = (uint16_t)(unsigned char)lstr(p)[0];
    }
    return (int)o;
}

static uint32_t fnv_bytes(uint32_t h, const char *s)
{
    while (*s != 0) {
        h = (h ^ (uint32_t)(unsigned char)*s) *
            0x01000193u;
        s++;
    }
    return h;
}

static uint32_t fnv_int(uint32_t h, int v)
{
    int k;

    for (k = 0; k < 4; k++) {
        h = (h ^ (uint32_t)((v >> (8 * k)) & 0xFF)) *
            0x01000193u;
    }
    return h;
}

uint32_t wsjtx_js8t_jsc_table_hash(void)
{
    uint32_t h = 0x811C9DC5u, i;

    for (i = 0; i < 262144; i++) {
        h = fnv_bytes(h, wsjtx_js8t_jsc_map[i].str);
        h = fnv_int(h, wsjtx_js8t_jsc_map[i].size);
        h = fnv_int(h, wsjtx_js8t_jsc_map[i].index);
    }
    for (i = 0; i < 262144; i++) {
        h = fnv_bytes(h, lstr(&wsjtx_js8t_jsc_list[i]));
        h = fnv_int(h, wsjtx_js8t_jsc_list[i].size);
        h = fnv_int(h, wsjtx_js8t_jsc_list[i].index);
    }
    for (i = 0; i < 103; i++) {
        h = fnv_bytes(h, lstr(&wsjtx_js8t_jsc_prefix[i]));
        h = fnv_int(h, wsjtx_js8t_jsc_prefix[i].size);
        h = fnv_int(h, wsjtx_js8t_jsc_prefix[i].index);
    }
    return h;
}
