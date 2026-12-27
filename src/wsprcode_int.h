/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_WSPRCODE_INT_H
#define WSJTX_WSPRCODE_INT_H

#include <stdint.h>

/* Shared WSPR message helpers, internal to the library. */

int wspr_unpackcall(int32_t ncall, char *call);
int wspr_unpackgrid(int32_t ngrid, char *grid);
int wspr_unpackpfx(int32_t nprefix, char *call);

#endif
