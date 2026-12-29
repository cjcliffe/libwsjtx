/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/js8framer.h>
#include "js8framer_vectors.inc"

static int fails = 0;

static void check_str(const char *tag, int i,
    const char *field, const char *got, const char *want)
{
    if (strcmp(got, want) != 0) {
        printf("FAIL %s-%d %s got [%s] want [%s]\n", tag,
            i, field, got, want);
        fails++;
    }
}

static void check_int(const char *tag, int i,
    const char *field, int got, int want)
{
    if (got != want) {
        printf("FAIL %s-%d %s got %d want %d\n", tag, i,
            field, got, want);
        fails++;
    }
}

static void one_vec(const char *tag, int i,
    const js8fr_build_t *v)
{
    char frames[64][13];
    char tiny[1][13];
    int itypes[64];
    int tiny_types[1];
    wsjtx_js8fr_info_t info;
    int k, nfull, ntiny, nnull;

    memset(frames, 0xA5, sizeof(frames));
    memset(itypes, 0xA5, sizeof(itypes));
    memcpy(info.to, "UNSET", 6);
    memcpy(info.cmd, "UNSET", 6);
    memcpy(info.num, "UNSET", 6);
    nfull = wsjtx_js8fr_build(v->mycall, (size_t)v->nmycall,
        v->mygrid, (size_t)v->nmygrid, v->sel,
        (size_t)v->nsel, v->text, (size_t)v->ntext,
        v->force_identify, v->force_data, v->submode,
        frames, itypes, 64, &info);
    check_int(tag, i, "nframes", nfull, v->nframes);
    if (nfull != v->nframes)
        return;
    for (k = 0; k < v->nframes; k++) {
        char field[24];

        snprintf(field, sizeof(field), "frame%d", k);
        check_str(tag, i, field, frames[k], v->frames[k]);
        snprintf(field, sizeof(field), "itype%d", k);
        check_int(tag, i, field, itypes[k], v->itypes[k]);
    }
    check_str(tag, i, "to", info.to, v->info_to);
    check_str(tag, i, "cmd", info.cmd, v->info_cmd);
    check_str(tag, i, "num", info.num, v->info_num);
    /* A NULL info run must build identical frames. */
    nnull = wsjtx_js8fr_build(v->mycall,
        (size_t)v->nmycall, v->mygrid, (size_t)v->nmygrid,
        v->sel, (size_t)v->nsel, v->text, (size_t)v->ntext,
        v->force_identify, v->force_data, v->submode,
        frames, itypes, 64, NULL);
    check_int(tag, i, "null-n", nnull, v->nframes);
    /* A one-row cap keeps the first frame only. */
    ntiny = wsjtx_js8fr_build(v->mycall,
        (size_t)v->nmycall, v->mygrid, (size_t)v->nmygrid,
        v->sel, (size_t)v->nsel, v->text, (size_t)v->ntext,
        v->force_identify, v->force_data, v->submode,
        tiny, tiny_types, 1, NULL);
    if (v->nframes <= 1)
        check_int(tag, i, "tiny-n", ntiny, v->nframes);
    else
        check_int(tag, i, "tiny-n", ntiny, -1);
    if (v->nframes > 0) {
        int want_type = v->nframes == 1 ? v->itypes[0] :
            v->itypes[0] & ~WSJTX_JS8FR_TX_LAST;

        check_str(tag, i, "tiny-frame", tiny[0],
            v->frames[0]);
        check_int(tag, i, "tiny-itype", tiny_types[0],
            want_type);
    }
}

int main(void)
{
    int i;

    for (i = 0; i < js8fr_build_n; i++)
        one_vec("build", i, &js8fr_build_vec[i]);
    for (i = 0; i < js8fr_div_n; i++)
        one_vec("div", i, &js8fr_div_vec[i]);
    if (fails == 0)
        printf("js8framer: all ok\n");
    return fails != 0;
}
