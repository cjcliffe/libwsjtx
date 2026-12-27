/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JTTYFEC_H
#define WSJTX_JTTYFEC_H

#include <stdint.h>
#include <wsjtx/complex.h>

/** JTTY error control: CRC-12, tail-biting
 *  convolutional encode, and the coherent-ladder
 *  list decode. Correlations are symbol-major:
 *  corr[symbol][tone]. */

/** Payload, check, and information bit counts with
 *  the frame tone count. */
#define WSJTX_JTTY_PAYLOAD_BITS 34
#define WSJTX_JTTY_CRC_BITS 12
#define WSJTX_JTTY_INFO_BITS 46
#define WSJTX_JTTY_FRAME_TONES 59

/** Encode a 34-bit payload to 46 codeword tones
 *  with the gray mapping. bits takes the 92
 *  encoder outputs in pairs when not NULL. */
void wsjtx_jttyfec_encode(const int *payload,
    int tones[WSJTX_JTTY_INFO_BITS],
    int *bits);

/** Encode a 34-bit payload to 59 frame tones: the
 *  sync word plus the codeword. */
void wsjtx_jttyfec_frame(const int *payload,
    int tones[WSJTX_JTTY_FRAME_TONES]);

/** Decode result. */
typedef struct {
    int accepted_rank;
    int exported_count;
    int circular_count;
    int block_length;
    int evals;
    int64_t accepted_identity;
    double accepted_metric;
    int used_half;
} wsjtx_jttyfecres_t;

/** Opaque decoder holding the ladder plans. */
typedef struct wsjtx_jttyfec wsjtx_jttyfec_t;

/** Allocate a decoder. Returns NULL on failure. */
wsjtx_jttyfec_t *wsjtx_jttyfec_alloc(void);

/** Release a decoder. NULL-safe. */
void wsjtx_jttyfec_free(wsjtx_jttyfec_t *fec);

/** Run the decode ladder over full and half-symbol
 *  correlations. payload takes 34 bits; res takes
 *  the ladder result. Returns nonzero on success. */
int wsjtx_jttyfec_decode(wsjtx_jttyfec_t *fec,
    const wsjtx_complex_f corr[WSJTX_JTTY_INFO_BITS][4],
    const wsjtx_complex_f half[WSJTX_JTTY_INFO_BITS][4],
    int *payload, wsjtx_jttyfecres_t *res);

#endif
