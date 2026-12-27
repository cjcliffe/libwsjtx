/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JT65CODE_H
#define WSJTX_JT65CODE_H

/** JT65 message codec: 22-character text messages to twelve 6-bit
 *  symbols and back, Reed-Solomon(63,12) channel coding, symbol
 *  interleaving, and Gray coding. Ports packjt, interleave63,
 *  graycode65, chkmsg, fmtmsg, grid2deg, deg2grid, pfx, and the
 *  wrapkarn RS glue from WSJT-X lib/. */
#define WSJTX_JT65_MSG_LEN 22
#define WSJTX_JT65_DAT_LEN 12
#define WSJTX_JT65_CODE_LEN 63

/** Opaque message-codec context: Reed-Solomon codec plus settings. */
typedef struct wsjtx_jt65code wsjtx_jt65code_t;

/** Allocate a codec context. Returns NULL on failure. */
wsjtx_jt65code_t *wsjtx_jt65code_alloc(void);

/** Release a codec context. NULL-safe. */
void wsjtx_jt65code_free(wsjtx_jt65code_t *code);

/** Set the additional callsign prefix (used by compound-callsign
 *  packing); blank by default. Keeps up to 8 characters. */
void wsjtx_jt65code_set_prefix(wsjtx_jt65code_t *code, const char *prefix);

/** Pack a message to twelve 6-bit symbols. msg holds up to 22
 *  characters; shorter input is blank-padded. itype reports the
 *  message type (1-5 structured, 6 free text). */
void wsjtx_jt65code_pack(wsjtx_jt65code_t *code, const char *msg, int *dat,
    int *itype);

/** Unpack twelve symbols to a message. msg needs 23 bytes: 22
 *  blank-padded characters plus NUL. */
void wsjtx_jt65code_unpack(wsjtx_jt65code_t *code, const int *dat, char *msg);

/** Uppercase and collapse multiple blanks over the first 22 chars. */
void wsjtx_jt65code_format(char *msg);

/** Split off the OOO flag and detect shorthand messages. msg is a
 *  22-char image updated in place; cok takes "OOO" or blanks (4
 *  bytes); nspecial reports 0, or 2/3/4 for RO/RRR/73; flip is +1
 *  or -1. */
void wsjtx_jt65code_check(char *msg, char *cok, int *nspecial, float *flip);

/** Reed-Solomon(63,12) encode: twelve 6-bit symbols to 63. */
void wsjtx_jt65code_rs_encode(wsjtx_jt65code_t *code, const int *dat,
    int *sent);

/** Decode 63 symbols with nera erasure positions to twelve symbols.
 *  era holds wire-order positions 0-62; out-of-range entries are
 *  ignored, and era may be NULL when nera is 0. fixed receives the
 *  corrected codeword when not NULL. Returns corrected errors, or
 *  -1 when uncorrectable. */
int wsjtx_jt65code_rs_decode(wsjtx_jt65code_t *code, const int *rec,
    const int *era, int nera, int *dat, int *fixed);

/** Interleave (idir >= 0) or de-interleave 63 symbols in place. */
void wsjtx_jt65code_interleave(int *d, int idir);

/** Gray-code (idir > 0) or decode n symbols in place. */
void wsjtx_jt65code_gray(int *d, int n, int idir);

/** Encode msg0 into 126 channel tones. code packs and
 *  encodes the message. msgsent takes 23 chars, itone
 *  126 tones. Nonzero ichk stops after unpacking,
 *  leaving itone untouched. RO/RRR/73 encode as
 *  shorthand with itype 7. A leading '@' with a
 *  following number writes that number to itone[0]
 *  and nothing else; anything else unparseable
 *  encodes as message text. */
void wsjtx_jt65code_gen(wsjtx_jt65code_t *code, const char *msg0,
    int ichk, char *msgsent, int *itone, int *itype);

#endif
