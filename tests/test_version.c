/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <string.h>
#include <wsjtx/version.h>

int main(void)
{
    char expect[32];
    const char *got = wsjtx_version_string();

    snprintf(expect, sizeof(expect), "%d.%d.%d",
        WSJTX_VERSION_MAJOR, WSJTX_VERSION_MINOR, WSJTX_VERSION_PATCH);
    printf("libwsjtx version: %s\n", got);
    if (strcmp(got, expect) != 0) {
        fprintf(stderr, "mismatch: header says %s, library says %s\n",
            expect, got);
        return 1;
    }
    return 0;
}
