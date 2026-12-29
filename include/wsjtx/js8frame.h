// Copyright (c) Charles J. Cliffe
// SPDX-License-Identifier: GPL-2.0+
#ifndef WSJTX_JS8FRAME_H
#define WSJTX_JS8FRAME_H

/* JS8 frame field codecs ported from the js8call v2.3.1
 * Varicode layer. Pack/unpack work on byte strings over the
 * wire alphabets; escape, unescape, and the strips work on
 * UTF-16 units like QString. Callers own all output buffers;
 * functions returning int give the output length or -1 when
 * the buffer is too small. */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 41-character wire alphabet codecs. Single-character
 * packs return the character. Unpacks return 255 for
 * empty input or a character outside the alphabet. */
char wsjtx_js8f_pack5(uint8_t v);
uint8_t wsjtx_js8f_unpack5(const char *s);
char wsjtx_js8f_pack6(uint8_t v);
uint8_t wsjtx_js8f_unpack6(const char *s);

/* Multi-character packs need 4, 7, 13, and 13 bytes.
 * Unpacks need at least 3, 3, 6, and 12 bytes of input
 * and yield 0 with a zero remainder when short. */
int wsjtx_js8f_pack16(uint16_t v, char *out, size_t cap);
uint16_t wsjtx_js8f_unpack16(const char *s);
int wsjtx_js8f_pack32(uint32_t v, char *out, size_t cap);
uint32_t wsjtx_js8f_unpack32(const char *s);
int wsjtx_js8f_pack64(uint64_t v, char *out, size_t cap);
uint64_t wsjtx_js8f_unpack64(const char *s);
int wsjtx_js8f_pack72(uint64_t v, uint8_t rem, char *out,
    size_t cap);
uint64_t wsjtx_js8f_unpack72(const char *s, uint8_t *rem);

/* Packed alphanumeric words. The 22-bit form needs 5
 * bytes out; the 50-bit form needs 12. */
uint32_t wsjtx_js8f_pack_an22(const char *s, int is_flag);
int wsjtx_js8f_unpack_an22(uint32_t v, int *is_flag,
    char *out, size_t cap);
uint64_t wsjtx_js8f_pack_an50(const char *s);
int wsjtx_js8f_unpack_an50(uint64_t v, char *out,
    size_t cap);

/* Callsigns. Pack needs *portable set to 0 and writes it
 * only for /P suffixes; unpack needs 12 bytes out. Values
 * past the base table guard the first character. */
uint32_t wsjtx_js8f_pack_call(const char *s, int *portable);
int wsjtx_js8f_unpack_call(uint32_t v, int portable,
    char *out, size_t cap);
int wsjtx_js8f_is_basecall(const uint16_t *in, size_t n);

/* Maidenhead grids. Pack yields 32767 when short; unpack
 * needs 5 bytes out. grid2deg needs 4 or more characters
 * and yields zeros when short. */
uint16_t wsjtx_js8f_pack_grid(const char *s);
int wsjtx_js8f_unpack_grid(uint16_t v, char *out,
    size_t cap);
int wsjtx_js8f_deg2grid(float dlong, float dlat, char *out,
    size_t cap);
void wsjtx_js8f_grid2deg(const char *s, float *dlong,
    float *dlat);

/* Signal report numbers and directed command bytes. */
uint8_t wsjtx_js8f_pack_num(const char *s, int *ok);
uint8_t wsjtx_js8f_pack_cmd(uint8_t cmd, uint8_t num,
    int *packed_num);
uint8_t wsjtx_js8f_unpack_cmd(uint8_t v, uint8_t *num);

/* Directed command predicates. */
int wsjtx_js8f_is_snr_cmd(const char *s);
int wsjtx_js8f_is_cmd_allowed(const char *s);
int wsjtx_js8f_cmd_id(const char *s, int *found);
const char *wsjtx_js8f_cmd_str(int id);
int wsjtx_js8f_is_cmd_buffered(const char *s);
int wsjtx_js8f_cmd_checksum_size(const char *s);
int wsjtx_js8f_is_cmd_autoreply(const char *s);

/* Frame checksums over the input bytes. The 16-bit form
 * needs 4 bytes out; the 32-bit form needs 7. */
int wsjtx_js8f_crc16(const char *s, char *out, size_t cap);
int wsjtx_js8f_crc16_valid(const char *sum, const char *s);
int wsjtx_js8f_crc32(const char *s, char *out, size_t cap);
int wsjtx_js8f_crc32_valid(const char *sum, const char *s);

/* UTF-16 text helpers. Escape needs 6x units out; the rest
 * need len. Surrogate units pass through untouched. */
int wsjtx_js8f_isspace_unit(uint16_t u);
int wsjtx_js8f_escape(const uint16_t *in, size_t n,
    uint16_t *out, size_t cap);
int wsjtx_js8f_unescape(const uint16_t *in, size_t n,
    uint16_t *out, size_t cap);
int wsjtx_js8f_rstrip(const uint16_t *in, size_t n,
    uint16_t *out, size_t cap);
int wsjtx_js8f_lstrip(const uint16_t *in, size_t n,
    uint16_t *out, size_t cap);

/* CQ and heartbeat mnemonics. */
const char *wsjtx_js8f_cq_str(int n);
const char *wsjtx_js8f_hb_str(int n);
int wsjtx_js8f_starts_with_cq(const char *s);
int wsjtx_js8f_starts_with_hb(const char *s);

/* Signal report formatting needs 5 bytes out. */
int wsjtx_js8f_format_snr(int snr, char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif
