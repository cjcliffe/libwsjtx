/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#ifndef WSJTX_JT77CODE_H
#define WSJTX_JT77CODE_H

/** 77-bit message codec shared by the Q65, FT8, FT4, and MSK144
 *  decoders. Handles standard and contest messages, callsign
 *  hashes with the recent-call cache, grids, and free text. */

/** Entries in the recent-call cache. */
#define WSJTX_JT77_MAXRECENT 10

typedef struct wsjtx_jt77code wsjtx_jt77code_t;

wsjtx_jt77code_t *wsjtx_jt77code_alloc(void);
void wsjtx_jt77code_free(wsjtx_jt77code_t *c);

/** Identity context for hash resolution. Calls are blank-padded
 *  to 13 chars; base to 6. */
void wsjtx_jt77code_set_mycall(wsjtx_jt77code_t *c, const char *call);
void wsjtx_jt77code_set_dxcall(wsjtx_jt77code_t *c, const char *call);
void wsjtx_jt77code_set_dxbase(wsjtx_jt77code_t *c, const char *base);

/** Pack msg into 77 bits. msg is a NUL-terminated string; only
 *  the first 37 characters are used. i3 and n3 are type hints
 *  on entry (pass -1 for none) and the packed type on return.
 *  c77 receives 77 '0'/'1' characters, no terminator. */
void wsjtx_jt77code_pack77(wsjtx_jt77code_t *c, const char *msg,
    int *i3, int *n3, char c77[77]);

/** Unpack 77 bits into a 37-character space-padded message, no
 *  terminator. nrx is 1 for received messages, 0 for messages
 *  to transmit. Returns nonzero on success; msg is set either
 *  way. */
int wsjtx_jt77code_unpack77(wsjtx_jt77code_t *c, const char c77[77],
    int nrx, char msg[37]);

/** Nonzero when the 12-character space-padded callsign has
 *  standard structure: a digit call area in position 2 or 3
 *  with letters around it. Lowercase, slashes, and other
 *  marks count as neither letters nor digits. */
int wsjtx_jt77code_is_standard_call(const char callsign12[12]);

/** Save a 13-character space-padded callsign in the hash
 *  caches and return its 10, 12, and 22-bit hashes. Blank,
 *  short, and <...> calls leave the outputs untouched. */
void wsjtx_jt77code_save_hash_call(wsjtx_jt77code_t *c,
    const char callsign13[13], int *n10, int *n12, int *n22);

/** Copy the 13-character space-padded recent call at
 *  index (zero-based) into out. */
void wsjtx_jt77code_recent_call(wsjtx_jt77code_t *c, int index,
    char out[13]);

/** Pack a 13-character space-padded callsign or token into 28
 *  bits. Returns the 28-bit value masked to range. */
int wsjtx_jt77code_pack28(wsjtx_jt77code_t *c, const char c13[13]);

/** Unpack 28 bits into a 13-character space-padded callsign, no
 *  terminator. Returns nonzero on success; c13 is set either
 *  way. */
int wsjtx_jt77code_unpack28(wsjtx_jt77code_t *c, int n28, char c13[13]);

#endif
