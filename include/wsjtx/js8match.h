// Copyright (c) Charles J. Cliffe
// SPDX-License-Identifier: GPL-2.0+
#ifndef WSJTX_JS8MATCH_H
#define WSJTX_JS8MATCH_H

/* JS8 message matchers and validators ported from the js8call
 * v2.3.1 Varicode layer. Inputs are UTF-16 units like QString;
 * captures are spans into the input. All captures hold ASCII;
 * absent captures have n == 0 and at == -1. */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int at, n;
} wsjtx_js8m_span_t;

typedef struct {
    int len;
    wsjtx_js8m_span_t call, cmd, num;
} wsjtx_js8m_directed_t;

typedef struct {
    int len;
    wsjtx_js8m_span_t call, type, grid;
} wsjtx_js8m_heartbeat_t;

typedef struct {
    int len;
    wsjtx_js8m_span_t call, grid, cmd, num, extra;
} wsjtx_js8m_compound_t;

/* Regex classes probed from QRegularExpression. */
int wsjtx_js8m_is_ws_unit(uint16_t u);
int wsjtx_js8m_is_word_unit(uint16_t u);

/* Anchored message matchers. Return 1 on match, 0 otherwise. */
int wsjtx_js8m_match_directed(const uint16_t *in, size_t n,
    wsjtx_js8m_directed_t *out);
int wsjtx_js8m_match_heartbeat(const uint16_t *in, size_t n,
    wsjtx_js8m_heartbeat_t *out);
int wsjtx_js8m_match_compound(const uint16_t *in, size_t n,
    wsjtx_js8m_compound_t *out);

/* Callsign validators. */
int wsjtx_js8m_is_valid_call(const uint16_t *in, size_t n,
    int *is_compound);
int wsjtx_js8m_is_compound_call(const uint16_t *in, size_t n);
int wsjtx_js8m_is_group_allowed(const char *s);

/* Global extractors. Return the total count, filling up to
 * max_items spans. */
int wsjtx_js8m_parse_calls(const uint16_t *in, size_t n,
    wsjtx_js8m_span_t *out, int max_items);
int wsjtx_js8m_parse_grids(const uint16_t *in, size_t n,
    wsjtx_js8m_span_t *out, int max_items);

#ifdef __cplusplus
}
#endif
#endif
