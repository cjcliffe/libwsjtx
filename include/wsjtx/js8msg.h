// Copyright (c) Charles J. Cliffe
// SPDX-License-Identifier: GPL-2.0+
#ifndef WSJTX_JS8MSG_H
#define WSJTX_JS8MSG_H

/* JS8 message pack/unpack plus frame dispatch ported from the
 * js8call v2.3.1 Varicode layer and DecodedText. Message text
 * inputs are UTF-16 units like QString; frames are byte
 * strings with Latin-1 unit mapping. */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Frame types carried in the 3-bit flag. */
enum {
    WSJTX_JS8MSG_FRAME_HEARTBEAT = 0,
    WSJTX_JS8MSG_FRAME_COMPOUND = 1,
    WSJTX_JS8MSG_FRAME_COMPOUND_DIRECTED = 2,
    WSJTX_JS8MSG_FRAME_DIRECTED = 3,
    WSJTX_JS8MSG_FRAME_DATA = 4,
    WSJTX_JS8MSG_FRAME_DATA_COMPRESSED = 6,
    WSJTX_JS8MSG_FRAME_UNKNOWN = 255
};

/* Transmission bits carried beside the frame. */
enum {
    WSJTX_JS8MSG_TX_FIRST = 1,
    WSJTX_JS8MSG_TX_LAST = 2,
    WSJTX_JS8MSG_TX_DATA = 4
};

/* Decoded message room: fourteen 26-unit words plus gaps. */
#define WSJTX_JS8MSG_MESSAGE_MAX 384

const char *wsjtx_js8msg_frame_type_str(int type);

/* Compound frame codec. The call is ASCII bytes; frame
 * needs 13 bytes. Returns 1 with the frame, 0 with "". */
int wsjtx_js8msg_pack_frame(const char *call, int type,
    unsigned num, unsigned bits3, char *frame);

typedef struct {
    char call[12];
    int nparts, type;
    unsigned num, bits3;
} wsjtx_js8msg_frame_t;

/* Returns 1 on success, 0 with a zeroed struct. */
int wsjtx_js8msg_unpack_frame(const char *frame,
    wsjtx_js8msg_frame_t *out);

/* Heartbeat messages. Frame needs 13 bytes. Returns 1
 * with the frame, 0 with "". */
int wsjtx_js8msg_pack_heartbeat(const uint16_t *text,
    size_t ntext, const uint16_t *mycall, size_t nmycall,
    char *frame, int *n);

typedef struct {
    char call[12];
    char grid[8];
    int nparts, type, is_alt;
    unsigned bits3;
} wsjtx_js8msg_hb_t;

int wsjtx_js8msg_unpack_heartbeat(const char *frame,
    wsjtx_js8msg_hb_t *out);

/* Compound messages. */
int wsjtx_js8msg_pack_compound(const uint16_t *text,
    size_t ntext, char *frame, int *n);

typedef struct {
    char call[12];
    char extra[16];
    char snr[8];
    int nparts, type;
    unsigned bits3;
} wsjtx_js8msg_cp_t;

int wsjtx_js8msg_unpack_compound(const char *frame,
    wsjtx_js8msg_cp_t *out);

/* Directed messages. The frame needs 13 bytes, to 16,
 * cmd 20, num 8. Outputs stay untouched when packing
 * fails before they are assigned. Returns 1 with the
 * frame, 0 with "". */
int wsjtx_js8msg_pack_directed(const uint16_t *text,
    size_t ntext, const uint16_t *mycall, size_t nmycall,
    char *frame, char *to, int *to_compound, char *cmd,
    char *num, int *n);

typedef struct {
    char from[12];
    char to[12];
    char cmd[20];
    char num[8];
    int has_num, nparts, type;
} wsjtx_js8msg_dr_t;

int wsjtx_js8msg_unpack_directed(const char *frame,
    wsjtx_js8msg_dr_t *out);

/* Data messages. Frame needs 13 bytes. Always packed. */
int wsjtx_js8msg_pack_data(const uint16_t *text,
    size_t ntext, char *frame, int *n);

/* Returns decoded units, 0 for empty, -1 past cap. */
int wsjtx_js8msg_unpack_data(const char *frame,
    uint16_t *out, size_t cap);
int wsjtx_js8msg_pack_fast(const uint16_t *text,
    size_t ntext, char *frame, int *n);
int wsjtx_js8msg_unpack_fast(const char *frame,
    uint16_t *out, size_t cap);

/* Frame dispatch. The message needs WSJTX_JS8MSG_MESSAGE_MAX
 * units. Returns message units, -1 past cap. */
typedef struct {
    int type, is_alt, is_heartbeat, ndirected;
    char compound[16];
    char directed[4][20];
    char extra[24];
} wsjtx_js8msg_decoded_t;

int wsjtx_js8msg_decode(const char *frame, int bits,
    wsjtx_js8msg_decoded_t *out, uint16_t *message,
    size_t msg_cap);

#ifdef __cplusplus
}
#endif
#endif
