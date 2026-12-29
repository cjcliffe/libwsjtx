/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/js8text.h>
#include "js8text_vectors.inc"

static int fails = 0;

static void bits_of(const char *s, uint8_t *out)
{
    size_t i;

    for (i = 0; s[i] != 0; i++)
        out[i] = s[i] == '1' ? 1u : 0u;
}

static void check_bits(const char *tag, int i,
    const uint8_t *got, int ngot, const char *want)
{
    size_t k, n = strlen(want);

    if (ngot != (int)n) {
        printf("FAIL %s-%d bits got n=%d want n=%d\n", tag,
            i, ngot, (int)n);
        fails++;
        return;
    }
    for (k = 0; k < n; k++) {
        if (got[k] != (want[k] == '1' ? 1u : 0u))
            break;
    }
    if (k != n) {
        printf("FAIL %s-%d bits content\n", tag, i);
        fails++;
    }
}

static void check_u16(const char *tag, int i,
    const uint16_t *got, int ngot, const uint16_t *want,
    int nwant)
{
    int k;

    if (ngot != nwant) {
        printf("FAIL %s-%d got n=%d want n=%d\n", tag, i,
            ngot, nwant);
        fails++;
        return;
    }
    for (k = 0; k < nwant; k++) {
        if (got[k] != want[k])
            break;
    }
    if (k != nwant) {
        printf("FAIL %s-%d content\n", tag, i);
        fails++;
    }
}

int main(void)
{
    int i;

    for (i = 0; i < js8t_intbits_n; i++) {
        uint8_t got[72];
        int n = wsjtx_js8t_int_to_bits(
            js8t_intbits_vec[i].vin,
            js8t_intbits_vec[i].exp, got, sizeof(got));

        check_bits("intbits", i, got, n,
            js8t_intbits_vec[i].vout);
    }
    for (i = 0; i < js8t_bitsint_n; i++) {
        uint8_t bits[76];
        unsigned long long got;

        bits_of(js8t_bitsint_vec[i].vin, bits);
        got = wsjtx_js8t_bits_to_int(bits,
            strlen(js8t_bitsint_vec[i].vin));
        if (got != js8t_bitsint_vec[i].vout) {
            printf("FAIL bitsint-%d got %llu want %llu\n",
                i, got, js8t_bitsint_vec[i].vout);
            fails++;
        }
    }
    {
        /* Iterator form over one shared vector. */
        uint8_t bits[8];

        bits_of("10101", bits);
        if (wsjtx_js8t_bits_to_int_at(bits, 5, 0, 5) !=
            21 ||
            wsjtx_js8t_bits_to_int_at(bits, 5, 1, 3) !=
            2 ||
            wsjtx_js8t_bits_to_int_at(bits, 5, 4, 1) !=
            1 ||
            wsjtx_js8t_bits_to_int_at(bits, 5, 5, 0) !=
            0) {
            printf("FAIL bitsint-at\n");
            fails++;
        }
    }
    for (i = 0; i < js8t_strbits_n; i++) {
        uint8_t bits[10];
        char back[10];
        int n = wsjtx_js8t_str_to_bits(
            js8t_strbits_vec[i].vin, bits, sizeof(bits));

        check_bits("strbits", i, bits, n,
            js8t_strbits_vec[i].bits);
        if (wsjtx_js8t_bits_to_str(bits, (size_t)n, back,
            sizeof(back)) != n ||
            strcmp(back, js8t_strbits_vec[i].bits) != 0) {
            printf("FAIL strbits-%d roundtrip\n", i);
            fails++;
        }
    }
    {
        uint8_t bits[6];
        char back[8];

        if (wsjtx_js8t_bytes_to_bits(js8t_bytes_vin, 6,
            bits, sizeof(bits)) != 6 ||
            wsjtx_js8t_bits_to_str(bits, 6, back,
                sizeof(back)) != 6 ||
            strcmp(back, js8t_bytes_vout) != 0) {
            printf("FAIL bytes\n");
            fails++;
        }
        if (strcmp("010110", js8t_list_vout) != 0) {
            printf("FAIL list oracle\n");
            fails++;
        }
    }
    {
        /* Baked codes match the oracle table and stay
         * prefix-free. */
        int a, b;

        if (js8t_huffcode_n != 44) {
            printf("FAIL huffcode count %d\n",
                js8t_huffcode_n);
            fails++;
        }
        for (i = 0; i < js8t_huffcode_n; i++) {
            uint8_t got[8];
            int n = wsjtx_js8t_huff_code(
                (uint16_t)js8t_huffcode_vec[i].unit, got,
                sizeof(got));

            check_bits("huffcode", i, got, n,
                js8t_huffcode_vec[i].code);
            if (!wsjtx_js8t_is_huff_char(
                (uint16_t)js8t_huffcode_vec[i].unit)) {
                printf("FAIL huffcode-%d member\n", i);
                fails++;
            }
        }
        for (a = 0; a < js8t_huffcode_n; a++) {
            size_t la = strlen(js8t_huffcode_vec[a].code);

            for (b = 0; b < js8t_huffcode_n; b++) {
                if (a != b && strncmp(
                    js8t_huffcode_vec[a].code,
                    js8t_huffcode_vec[b].code, la) == 0) {
                    printf("FAIL huffcode prefix %d/%d\n",
                        a, b);
                    fails++;
                }
            }
        }
        if (wsjtx_js8t_is_huff_char('a') ||
            wsjtx_js8t_is_huff_char(0xE9) ||
            wsjtx_js8t_huff_code('a', 0, 0) != 0) {
            printf("FAIL huffcode guard\n");
            fails++;
        }
    }
    for (i = 0; i < js8t_huffenc_n; i++) {
        wsjtx_js8t_huff_pair_t pairs[16];
        int k, n = wsjtx_js8t_huff_encode(
            js8t_huffenc_vec[i].vin,
            (size_t)js8t_huffenc_vec[i].nin, pairs, 16);

        if (n != js8t_huffenc_vec[i].npair) {
            printf("FAIL huffenc-%d got %d want %d\n", i,
                n, js8t_huffenc_vec[i].npair);
            fails++;
            continue;
        }
        for (k = 0; k < n; k++) {
            if (pairs[k].chars !=
                js8t_huffenc_vec[i].pchars[k]) {
                printf("FAIL huffenc-%d-%d chars\n", i,
                    k);
                fails++;
            }
            check_bits("huffenc", i * 100 + k,
                pairs[k].bits, pairs[k].nbits,
                js8t_huffenc_vec[i].pbits[k]);
        }
    }
    for (i = 0; i < js8t_huffdec_n; i++) {
        uint8_t bits[300];
        uint16_t got[128];
        int n;

        bits_of(js8t_huffdec_vec[i].vin, bits);
        n = wsjtx_js8t_huff_decode(bits,
            strlen(js8t_huffdec_vec[i].vin), got, 128);
        check_u16("huffdec", i, got, n,
            js8t_huffdec_vec[i].vout,
            js8t_huffdec_vec[i].nout);
    }
    for (i = 0; i < js8t_lookup_n; i++) {
        uint32_t idx = 0xFFFFFFFFu;
        int found = wsjtx_js8t_jsc_lookup(
            js8t_lookup_vec[i].vin, &idx);

        if (found != js8t_lookup_vec[i].found ||
            idx != js8t_lookup_vec[i].idx) {
            printf("FAIL lookup-%d got %d/%u want %d/%u\n",
                i, found, idx, js8t_lookup_vec[i].found,
                js8t_lookup_vec[i].idx);
            fails++;
        }
    }
    for (i = 0; i < js8t_exists_n; i++) {
        uint32_t idx = 0xFFFFFFFFu;
        int e = wsjtx_js8t_jsc_exists(
            js8t_exists_vec[i].vin, &idx);

        if (e != js8t_exists_vec[i].found ||
            idx != js8t_exists_vec[i].idx) {
            printf("FAIL exists-%d got %d/%u want %d/%u\n",
                i, e, idx, js8t_exists_vec[i].found,
                js8t_exists_vec[i].idx);
            fails++;
        }
    }
    for (i = 0; i < js8t_codeword_n; i++) {
        uint8_t got[32];
        int n = wsjtx_js8t_jsc_codeword(
            js8t_codeword_vec[i].idx,
            js8t_codeword_vec[i].sep, got, sizeof(got));

        check_bits("codeword", i, got, n,
            js8t_codeword_vec[i].bits);
    }
    for (i = 0; i < js8t_compress_n; i++) {
        wsjtx_js8t_jsc_pair_t pairs[32];
        int k, n = wsjtx_js8t_jsc_compress(
            js8t_compress_vec[i].vin,
            (size_t)js8t_compress_vec[i].nin, pairs, 32);

        if (n != js8t_compress_vec[i].npair) {
            printf("FAIL compress-%d got %d want %d\n", i,
                n, js8t_compress_vec[i].npair);
            fails++;
            continue;
        }
        for (k = 0; k < n; k++) {
            if (pairs[k].chars !=
                js8t_compress_vec[i].pchars[k]) {
                printf("FAIL compress-%d-%d chars\n", i,
                    k);
                fails++;
            }
            check_bits("compress", i * 100 + k,
                pairs[k].bits, pairs[k].nbits,
                js8t_compress_vec[i].pbits[k]);
        }
    }
    for (i = 0; i < js8t_decompress_n; i++) {
        uint8_t bits[201];
        uint16_t got[64];
        int n;

        bits_of(js8t_decompress_vec[i].vin, bits);
        n = wsjtx_js8t_jsc_decompress(bits,
            strlen(js8t_decompress_vec[i].vin), got, 64);
        check_u16("decompress", i, got, n,
            js8t_decompress_vec[i].vout,
            js8t_decompress_vec[i].nout);
    }
    {
        int u, shown = 0;

        for (u = 0; u < 65536; u++) {
            int want = (js8t_huffinput_vec[u / 8] >>
                (unsigned)(u % 8)) & 1;

            if (wsjtx_js8t_is_huff_input((uint16_t)u) !=
                want) {
                if (shown < 8)
                    printf("FAIL huffinput-%04x\n", u);
                shown++;
                fails++;
            }
        }
        if (shown > 8)
            printf("FAIL huffinput: %d total\n", shown);
    }
    {
        uint16_t got[128];
        int n = wsjtx_js8t_extended_chars(got, 128);

        check_u16("extended", 0, got, n,
            js8t_extended_vec, js8t_extended_n);
    }
    if (wsjtx_js8t_jsc_table_hash() != js8t_table_hash) {
        printf("FAIL table-hash got 0x%08x want 0x%08x\n",
            wsjtx_js8t_jsc_table_hash(), js8t_table_hash);
        fails++;
    }
    {
        uint8_t tiny[1] = { 0 };
        uint16_t uo[1];
        char so[1];

        if (wsjtx_js8t_int_to_bits(0xFF, 0, tiny, 0) != -1 ||
            wsjtx_js8t_str_to_bits("1", tiny, 0) != -1 ||
            wsjtx_js8t_bits_to_str(tiny, 1, so, 1) != -1 ||
            wsjtx_js8t_huff_decode(tiny, 0, uo, 0) != 0 ||
            wsjtx_js8t_jsc_codeword(0, 0, tiny, 0) != -1 ||
            wsjtx_js8t_jsc_decompress(tiny, 0, uo, 1) !=
            0 ||
            wsjtx_js8t_extended_chars(uo, 0) != -1) {
            printf("FAIL guard-cap\n");
            fails++;
        }
    }

    if (fails == 0)
        printf("js8text: all ok\n");
    return fails != 0;
}
