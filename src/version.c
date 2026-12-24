/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <wsjtx/version.h>

#define WSJTX_STR_(x) #x
#define WSJTX_STR(x) WSJTX_STR_(x)

const char *wsjtx_version_string(void)
{
    return WSJTX_STR(WSJTX_VERSION_MAJOR) "."
        WSJTX_STR(WSJTX_VERSION_MINOR) "."
        WSJTX_STR(WSJTX_VERSION_PATCH);
}
