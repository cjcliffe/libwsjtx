// Copyright (c) Charles J. Cliffe
// SPDX-License-Identifier: GPL-2.0+
#ifndef WSJTX_JS8JSCDATA_H
#define WSJTX_JS8JSCDATA_H

/* Private JSC word tables; see the generated js8jscmap.c and
 * js8jsclist.c. The list and prefix share the map strings by
 * position. */

typedef struct {
    const char *str;
    int size;
    int index;
} wsjtx_js8t_jsc_map_t;

typedef struct {
    int ref;
    int size;
    int index;
} wsjtx_js8t_jsc_list_t;

extern const wsjtx_js8t_jsc_map_t wsjtx_js8t_jsc_map[262144];
extern const wsjtx_js8t_jsc_list_t wsjtx_js8t_jsc_list[262144];
extern const wsjtx_js8t_jsc_list_t wsjtx_js8t_jsc_prefix[103];

#endif
