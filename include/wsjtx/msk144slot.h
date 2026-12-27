/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_MSK144SLOT_H
#define WSJTX_MSK144SLOT_H

#include <stdint.h>
#include <wsjtx/jt77code.h>

/** MSK144 block slot: normalization, analytic front
 *  end, power estimate, long- and short-ping
 *  decoders, deep averages, SNR estimate, dupe
 *  suppression, and the report line. Training stays
 *  out: the equalizer runs at zero coefficients and
 *  the train flag only marks the line. */

/** Block length and report line length (61 text plus
 *  NUL, empty when nothing prints). */
#define WSJTX_MSK144SLOT_NZ 7168
#define WSJTX_MSK144SLOT_LINE_LEN 62

/** Slot workspace. Holds the owned decoder
 *  workspaces, the noise estimate, the dupe memory,
 *  and the short-list hashes. */
typedef struct wsjtx_msk144slot wsjtx_msk144slot_t;

/** Allocate a workspace. Returns NULL on failure. */
wsjtx_msk144slot_t *wsjtx_msk144slot_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_msk144slot_free(wsjtx_msk144slot_t *slot);

/** Decode one 7168-sample block. id2 takes the raw
 *  samples; nutc0 the UTC; tsec the block time;
 *  ntol the tolerance; nrxfreq the center; ndepth
 *  the depth (1 ping decoders only, 2 two deep
 *  averages, else four); mycall and hiscall are
 *  NUL-terminated; bshmsg wants short decodes;
 *  btrain marks training; bswl wants the short
 *  list. line takes 62 bytes. */
void wsjtx_msk144slot_decode(wsjtx_msk144slot_t *slot,
    wsjtx_jt77code_t *code, const int16_t *id2, int nutc0,
    float tsec, int ntol, int nrxfreq, int ndepth,
    const char *mycall, const char *hiscall, int bshmsg,
    int btrain, int bswl, char *line);

#endif
