/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JTTYCODE_H
#define WSJTX_JTTYCODE_H

#include <wsjtx/jt77code.h>

/** JTTY message layer: source atoms, minimum-frame
 *  packing, and message rendering. Messages are
 *  NUL-terminated; frames hold 34 '0'/'1'
 *  characters plus the terminator. */

/** Atom kinds. */
#define WSJTX_JTTY_ATOM_CALL 0
#define WSJTX_JTTY_ATOM_EXCH_NUM 1
#define WSJTX_JTTY_ATOM_EXCH_LOC 2
#define WSJTX_JTTY_ATOM_EXCH_PAIR 3
#define WSJTX_JTTY_ATOM_EXCH_NUM_TIME 4
#define WSJTX_JTTY_ATOM_CONTROL 5
#define WSJTX_JTTY_ATOM_GRID4 6
#define WSJTX_JTTY_ATOM_TEXT5 7

/** Call actions. */
#define WSJTX_JTTY_CALL_CQ 0
#define WSJTX_JTTY_CALL_CALL 1
#define WSJTX_JTTY_CALL_TU_CQ 2
#define WSJTX_JTTY_CALL_CALL_TU 3
#define WSJTX_JTTY_CALL_CALL_AGN 4
#define WSJTX_JTTY_CALL_TU_NOW 5

/** Exchange profiles. */
#define WSJTX_JTTY_EXCHANGE_UNKNOWN 0
#define WSJTX_JTTY_EXCHANGE_FIELD_DAY 1
#define WSJTX_JTTY_EXCHANGE_RTTY 2

/** Limits: message and atom text lengths without the
 *  terminator, frames per message, bits per frame. */
#define WSJTX_JTTY_MSG_LEN 80
#define WSJTX_JTTY_TEXT_LEN 13
#define WSJTX_JTTY_MAX_FRAMES 16
#define WSJTX_JTTY_FRAME_BITS 34

/** Source atom. text is NUL-terminated. */
typedef struct {
    int kind;
    int subtype;
    int role;
    int value;
    int value2;
    char text[WSJTX_JTTY_TEXT_LEN + 1];
} wsjtx_jttyatom_t;

/** Opaque codec holding the callsign tables. */
typedef struct wsjtx_jttycode wsjtx_jttycode_t;

/** Allocate a codec. Returns NULL on failure. */
wsjtx_jttycode_t *wsjtx_jttycode_alloc(void);

/** Release a codec. NULL-safe. */
void wsjtx_jttycode_free(wsjtx_jttycode_t *c);

/** Pack one atom to a frame with the end-of-message
 *  bit from eom. Returns nonzero on success. */
int wsjtx_jttycode_pack_atom(wsjtx_jttycode_t *c,
    const wsjtx_jttyatom_t *atom, int eom,
    char frame[WSJTX_JTTY_FRAME_BITS + 1]);

/** Unpack one frame to an atom with the
 *  end-of-message bit. Returns nonzero on success. */
int wsjtx_jttycode_unpack_atom(wsjtx_jttycode_t *c,
    const char *frame, wsjtx_jttyatom_t *atom, int *eom);

/** Render one atom to text. Returns nonzero on
 *  success. */
int wsjtx_jttycode_render_atom(wsjtx_jttycode_t *c,
    const wsjtx_jttyatom_t *atom,
    char text[WSJTX_JTTY_MSG_LEN + 1]);

/** Pack a message to frames under the exchange
 *  profile, normalizing msg in place. starts takes
 *  the 1-based column of each frame. is_final zero
 *  clears the end-of-message flag. Returns the
 *  frame count, 0 for an empty message, or -1 when
 *  the message does not fit or the profile is
 *  unknown. */
int wsjtx_jttycode_pack(wsjtx_jttycode_t *c, char *msg,
    int profile, int is_final,
    char frames[WSJTX_JTTY_MAX_FRAMES]
        [WSJTX_JTTY_FRAME_BITS + 1],
    int starts[WSJTX_JTTY_MAX_FRAMES]);

/** Unpack frames to a message with the trailing
 *  separator, last-frame, and validity flags.
 *  Returns nonzero when every frame is valid. */
int wsjtx_jttycode_unpack(wsjtx_jttycode_t *c,
    const char frames[WSJTX_JTTY_MAX_FRAMES]
        [WSJTX_JTTY_FRAME_BITS + 1],
    int nframes, char *msg, int *trailing_sep,
    int *is_last_frame, int *source_valid);

#endif
