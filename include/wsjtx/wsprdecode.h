/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_WSPRDECODE_H
#define WSJTX_WSPRDECODE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** WSPR sequential decode: metric setup, Fano and
 *  stack decoders, message recovery, and hard-error
 *  count. */

/** Metric table setup from the Es/No row with bias. */
void wsjtx_wsprdecode_metrics(int mettab[2][256],
    float bias);

/** Fano decode of nbits from deinterleaved symbols.
 *  data takes 11 zeroed bytes. Returns 0 on success,
 *  -1 on timeout. */
int wsjtx_wsprdecode_fano(unsigned int *metric,
    unsigned int *cycles, unsigned int *maxnp,
    unsigned char *data, const unsigned char *symbols,
    unsigned int nbits, int mettab[2][256], int delta,
    unsigned int maxcycles);

/** Stack node. */
typedef struct {
    uint64_t encstate;
    int gamma;
    unsigned int depth;
    unsigned int jpointer;
} wsjtx_wsprdecode_snode_t;

/** Stack decode. stack holds stacksize nodes; data
 *  takes 11 bytes. Returns 0 on success, -1 on
 *  timeout or oversize nbits. */
int wsjtx_wsprdecode_stack(unsigned int *metric,
    unsigned int *cycles, unsigned char *data,
    const unsigned char *symbols, unsigned int nbits,
    unsigned int stacksize,
    wsjtx_wsprdecode_snode_t *stack, int mettab[2][256],
    unsigned int maxcycles);

/** Recover a message from decoder bytes. decdata holds
 *  11 bytes, zero-padded past decoder output. Updates
 *  the hash tables. Returns nonzero on success; msg
 *  and call set on success only. */
int wsjtx_wsprdecode_message(const unsigned char *decdata,
    char *hashtab, char *loctab, char msg[23],
    char call[13]);

/** Hard errors between deinterleaved symbols and
 *  channel tones. */
unsigned int wsjtx_wsprdecode_hard_errors(
    const unsigned char *symbols, const int *tones);

/** OSD retry over deinterleaved soft symbols. symbols
 *  holds 162 bytes and apmask 162 bytes of a-priori
 *  mask. ndepth selects the search order. Returns the
 *  best codeword in cw with its hard-error count and
 *  distance. Returns 0 on success, -1 on allocation
 *  failure. */
int wsjtx_wsprdecode_osd(const unsigned char *symbols,
    const unsigned char *apmask, int ndepth, int8_t *cw,
    int *nhardmin, float *dmin);

/** Hash-gated OSD accept over decoder bytes. decdata
 *  holds 11 bytes, zero-padded past decoder output.
 *  Returns nonzero when the bytes unpack to a
 *  table-known call. */
int wsjtx_wsprdecode_osd_accept(const unsigned char *decdata,
    const char *hashtab, const char *loctab);

#ifdef __cplusplus
}
#endif

#endif
