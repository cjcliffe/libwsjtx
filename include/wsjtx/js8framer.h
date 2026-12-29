// Copyright (c) Charles J. Cliffe
// SPDX-License-Identifier: GPL-2.0+
#ifndef WSJTX_JS8FRAMER_H
#define WSJTX_JS8FRAMER_H

/* JS8 transmit framing ported from the js8call v2.3.1
 * Varicode layer. Splits message text into transmit
 * frames with heartbeat, compound, directed, and data
 * selection. Text inputs are UTF-16 units like QString;
 * frames are 12-unit byte strings. Checksum bytes use
 * UTF-8; upstream toLocal8Bit is locale dependent.
 * Where the oracle loops forever on text no packer
 * consumes, the port stops and keeps the frames built
 * so far. */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Submode codes. Only normal takes the data path. */
enum {
    WSJTX_JS8FR_NORMAL = 0,
    WSJTX_JS8FR_FAST = 1,
    WSJTX_JS8FR_TURBO = 2,
    WSJTX_JS8FR_SLOW = 4,
    WSJTX_JS8FR_ULTRA = 8
};

/* Transmission bits carried beside each frame. */
enum {
    WSJTX_JS8FR_TX_CALL = 0,
    WSJTX_JS8FR_TX_FIRST = 1,
    WSJTX_JS8FR_TX_LAST = 2,
    WSJTX_JS8FR_TX_DATA = 4
};

typedef struct {
    char to[16];
    char cmd[20];
    char num[8];
} wsjtx_js8fr_info_t;

/* Build the transmit frames for the text. Each frame
 * row needs 13 bytes. Info takes the last directed
 * pack outs, untouched without one or when NULL.
 * Returns the frame count, -1 past cap with the rows
 * that fit filled. */
int wsjtx_js8fr_build(const uint16_t *mycall, size_t nmycall,
    const uint16_t *mygrid, size_t nmygrid,
    const uint16_t *sel, size_t nsel,
    const uint16_t *text, size_t ntext,
    int force_identify, int force_data, int submode,
    char frames[][13], int *itypes, size_t cap,
    wsjtx_js8fr_info_t *info);

#ifdef __cplusplus
}
#endif
#endif
