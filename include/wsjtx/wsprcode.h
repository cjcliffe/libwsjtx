/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_WSPRCODE_H
#define WSJTX_WSPRCODE_H

/** WSPR message layer: 50-bit pack and unpack over the
 *  three message types, the grid and power codecs, the
 *  callsign hash, the bit interleaver, the
 *  convolutional encode, and the channel symbol
 *  assembly with sync vector. Absorbed from the
 *  upstream C sources; only the packing tokenizer is
 *  reimplemented, without static state. */

#include <stdint.h>

/** Channel symbol count. */
#define WSJTX_WSPR_NSYM 162

/** Packed message bytes, 50 bits plus tail. */
#define WSJTX_WSPR_NDATA 11

/** Callsign hash table entries. */
#define WSJTX_WSPR_NHASH 32768

/** Hash entry lengths, terminators excluded. */
#define WSJTX_WSPR_CALLEN 12
#define WSJTX_WSPR_LOCEN 4

/** Decoded message length, terminator excluded. */
#define WSJTX_WSPR_MSGLEN 22

/** Pack text into data bytes. Returns the message type
 *  1, 2, or 3, or 0 when the message is rejected:
 *  empty, overlong past truncation, missing tokens,
 *  malformed grids, or a slash outside the first
 *  token. Upstream faults or reads out of bounds on
 *  some of these; valid inputs pack identically. */
int wsjtx_wsprcode_pack(const char *msg, int8_t data[11]);

/** Convolutionally encode data bytes into code bits.
 *  The trailing tail bits past 162 are dropped, as
 *  downstream does. */
void wsjtx_wsprcode_encode(const int8_t data[11],
    uint8_t bits[162]);

/** Map code bits to 4-FSK tones, adding the sync
 *  vector. */
void wsjtx_wsprcode_tones(const uint8_t bits[162],
    int tones[162]);

/** Pack text straight to channel tones. Returns the
 *  message type, or 0 on rejection. */
int wsjtx_wsprcode_channel_symbols(const char *msg,
    int tones[162]);

/** Interleave and deinterleave code bits in place. */
void wsjtx_wsprcode_interleave(uint8_t sym[162]);
void wsjtx_wsprcode_deinterleave(uint8_t sym[162]);

/** Split data bytes into the 28- and 22-bit fields. */
void wsjtx_wsprcode_unpack50(const int8_t data[11],
    int32_t *n1, int32_t *n2);

/** Callsign hash with the upstream seed. */
uint32_t wsjtx_wsprcode_nhash(const char *call);

/** Unpack data bytes into a message. hashtab holds
 *  32768 13-byte call entries and loctab 32768 5-byte
 *  grid entries; both update on standard decodes.
 *  Returns nonzero on success; msg and call are
 *  NUL-terminated, set on success only. Hash entries
 *  past 10 characters truncate; upstream overruns its
 *  buffers there. */
int wsjtx_wsprcode_unpack(const int8_t data[11],
    char *hashtab, char *loctab, char msg[23],
    char call[13]);

/** Shared 8-bit parity table, also used by the
 *  sequential decoders. */
extern const unsigned char wsjtx_wsprcode_partab[256];

#endif
