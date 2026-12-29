/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/js8frame.h>
#include "js8frame_vectors.inc"

static int fails = 0;

#define CHECK_STR(field, i, got, want) do { \
    if (strcmp((got), (want)) != 0) { \
        printf("FAIL " field "-%d got %s want %s\n", \
            (i), (got), (want)); \
        fails++; \
    } \
} while (0)

#define CHECK_INT(field, i, got, want) do { \
    if ((got) != (want)) { \
        printf("FAIL " field "-%d got %d want %d\n", \
            (i), (got), (want)); \
        fails++; \
    } \
} while (0)

static void check_u16(const char *field, int i,
    const uint16_t *got, int ngot, const uint16_t *want,
    int nwant)
{
    int k, lim;

    if (ngot == nwant) {
        for (k = 0; k < ngot; k++) {
            if (got[k] != want[k])
                break;
        }
        if (k == ngot)
            return;
    }
    printf("FAIL %s-%d got n=%d want n=%d\n", field, i,
        ngot, nwant);
    printf("  got:");
    lim = ngot < 12 ? ngot : 12;
    for (k = 0; k < lim; k++)
        printf(" %04x", got[k]);
    printf("\n  want:");
    lim = nwant < 12 ? nwant : 12;
    for (k = 0; k < lim; k++)
        printf(" %04x", want[k]);
    printf("\n");
    fails++;
}

int main(void)
{
    int i;

    for (i = 0; i < js8f_pack5_n; i++) {
        char got[2];

        got[0] = wsjtx_js8f_pack5(
            (uint8_t)js8f_pack5_vec[i].vin);
        got[1] = 0;
        CHECK_STR("pack5", i, got, js8f_pack5_vec[i].vout);
    }
    for (i = 0; i < js8f_unpack5_n; i++) {
        unsigned got = wsjtx_js8f_unpack5(
            js8f_unpack5_vec[i].vin);

        if (got != js8f_unpack5_vec[i].vout) {
            printf("FAIL unpack5-%d got %u want %u\n", i,
                got, js8f_unpack5_vec[i].vout);
            fails++;
        }
    }
    for (i = 0; i < js8f_pack6_n; i++) {
        char got[2];

        got[0] = wsjtx_js8f_pack6(
            (uint8_t)js8f_pack6_vec[i].vin);
        got[1] = 0;
        CHECK_STR("pack6", i, got, js8f_pack6_vec[i].vout);
    }
    for (i = 0; i < js8f_unpack6_n; i++) {
        unsigned got = wsjtx_js8f_unpack6(
            js8f_unpack6_vec[i].vin);

        if (got != js8f_unpack6_vec[i].vout) {
            printf("FAIL unpack6-%d got %u want %u\n", i,
                got, js8f_unpack6_vec[i].vout);
            fails++;
        }
    }
    for (i = 0; i < js8f_pack16_n; i++) {
        char got[4];

        wsjtx_js8f_pack16(
            (uint16_t)js8f_pack16_vec[i].vin, got,
            sizeof(got));
        CHECK_STR("pack16", i, got,
            js8f_pack16_vec[i].vout);
    }
    for (i = 0; i < js8f_unpack16_n; i++) {
        unsigned got = wsjtx_js8f_unpack16(
            js8f_unpack16_vec[i].vin);

        if (got != js8f_unpack16_vec[i].vout) {
            printf("FAIL unpack16-%d got %u want %u\n",
                i, got, js8f_unpack16_vec[i].vout);
            fails++;
        }
    }
    for (i = 0; i < js8f_pack32_n; i++) {
        char got[7];

        wsjtx_js8f_pack32(js8f_pack32_vec[i].vin, got,
            sizeof(got));
        CHECK_STR("pack32", i, got,
            js8f_pack32_vec[i].vout);
    }
    for (i = 0; i < js8f_unpack32_n; i++) {
        unsigned got = wsjtx_js8f_unpack32(
            js8f_unpack32_vec[i].vin);

        if (got != js8f_unpack32_vec[i].vout) {
            printf("FAIL unpack32-%d got %u want %u\n",
                i, got, js8f_unpack32_vec[i].vout);
            fails++;
        }
    }
    for (i = 0; i < js8f_pack64_n; i++) {
        char got[13];

        wsjtx_js8f_pack64(js8f_pack64_vec[i].vin, got,
            sizeof(got));
        CHECK_STR("pack64", i, got,
            js8f_pack64_vec[i].vout);
    }
    for (i = 0; i < js8f_unpack64_n; i++) {
        unsigned long long got = wsjtx_js8f_unpack64(
            js8f_unpack64_vec[i].vin);

        if (got != js8f_unpack64_vec[i].vout) {
            printf("FAIL unpack64-%d got %llu want %llu\n",
                i, got, js8f_unpack64_vec[i].vout);
            fails++;
        }
    }
    for (i = 0; i < js8f_pack72_n; i++) {
        char got[13];

        wsjtx_js8f_pack72(js8f_pack72_vec[i].vin,
            (uint8_t)js8f_pack72_vec[i].rin, got,
            sizeof(got));
        CHECK_STR("pack72", i, got,
            js8f_pack72_vec[i].vout);
    }
    for (i = 0; i < js8f_unpack72_n; i++) {
        uint8_t rem = 0;
        unsigned long long got = wsjtx_js8f_unpack72(
            js8f_unpack72_vec[i].vin, &rem);

        if (got != js8f_unpack72_vec[i].vout ||
            rem != js8f_unpack72_vec[i].rout) {
            printf("FAIL unpack72-%d got %llu/%u"
                " want %llu/%u\n", i, got, rem,
                js8f_unpack72_vec[i].vout,
                js8f_unpack72_vec[i].rout);
            fails++;
        }
    }
    for (i = 0; i < js8f_an22_n; i++) {
        unsigned got = wsjtx_js8f_pack_an22(
            js8f_an22_vec[i].vin, js8f_an22_vec[i].flag);

        if (got != js8f_an22_vec[i].vout) {
            printf("FAIL an22-%d got %u want %u\n", i,
                got, js8f_an22_vec[i].vout);
            fails++;
        }
    }
    for (i = 0; i < js8f_unan22_n; i++) {
        char got[5];
        int flag = -1;

        wsjtx_js8f_unpack_an22(js8f_unan22_vec[i].vin,
            &flag, got, sizeof(got));
        CHECK_STR("unan22", i, got,
            js8f_unan22_vec[i].vout);
        CHECK_INT("unan22f", i, flag,
            js8f_unan22_vec[i].flag);
    }
    for (i = 0; i < js8f_an50_n; i++) {
        unsigned long long got = wsjtx_js8f_pack_an50(
            js8f_an50_vec[i].vin);

        if (got != js8f_an50_vec[i].vout) {
            printf("FAIL an50-%d got %llu want %llu\n",
                i, got, js8f_an50_vec[i].vout);
            fails++;
        }
    }
    for (i = 0; i < js8f_unan50_n; i++) {
        char got[12];

        wsjtx_js8f_unpack_an50(js8f_unan50_vec[i].vin,
            got, sizeof(got));
        CHECK_STR("unan50", i, got,
            js8f_unan50_vec[i].vout);
    }
    for (i = 0; i < js8f_call_n; i++) {
        int portable = 0;
        unsigned got = wsjtx_js8f_pack_call(
            js8f_call_vec[i].vin, &portable);

        if (got != js8f_call_vec[i].vout ||
            portable != js8f_call_vec[i].portable) {
            printf("FAIL call-%d got %u/%d want %u/%d\n",
                i, got, portable, js8f_call_vec[i].vout,
                js8f_call_vec[i].portable);
            fails++;
        }
    }
    for (i = 0; i < js8f_uncall_n; i++) {
        char got[12];

        wsjtx_js8f_unpack_call(js8f_uncall_vec[i].vin,
            js8f_uncall_vec[i].portable, got, sizeof(got));
        CHECK_STR("uncall", i, got,
            js8f_uncall_vec[i].vout);
    }
    for (i = 0; i < js8f_grid_n; i++) {
        unsigned got = wsjtx_js8f_pack_grid(
            js8f_grid_vec[i].vin);

        if (got != js8f_grid_vec[i].vout) {
            printf("FAIL grid-%d got %u want %u\n", i,
                got, js8f_grid_vec[i].vout);
            fails++;
        }
    }
    for (i = 0; i < js8f_ungrid_n; i++) {
        char got[5];

        wsjtx_js8f_unpack_grid(
            (uint16_t)js8f_ungrid_vec[i].vin, got,
            sizeof(got));
        CHECK_STR("ungrid", i, got,
            js8f_ungrid_vec[i].vout);
    }
    for (i = 0; i < js8f_deg2grid_n; i++) {
        char got[7];

        wsjtx_js8f_deg2grid(js8f_deg2grid_vec[i].dlong,
            js8f_deg2grid_vec[i].dlat, got, sizeof(got));
        CHECK_STR("deg2grid", i, got,
            js8f_deg2grid_vec[i].vout);
    }
    for (i = 0; i < js8f_grid2deg_n; i++) {
        float dlong = 0, dlat = 0;

        wsjtx_js8f_grid2deg(js8f_grid2deg_vec[i].vin,
            &dlong, &dlat);
        if (dlong != js8f_grid2deg_vec[i].dlong ||
            dlat != js8f_grid2deg_vec[i].dlat) {
            printf("FAIL grid2deg-%d got %.9g/%.9g"
                " want %.9g/%.9g\n", i, dlong, dlat,
                js8f_grid2deg_vec[i].dlong,
                js8f_grid2deg_vec[i].dlat);
            fails++;
        }
    }
    for (i = 0; i < js8f_num_n; i++) {
        int ok = -1;
        unsigned got = wsjtx_js8f_pack_num(
            js8f_num_vec[i].vin, &ok);

        if (got != js8f_num_vec[i].vout ||
            ok != js8f_num_vec[i].ok) {
            printf("FAIL num-%d got %u/%d want %u/%d\n",
                i, got, ok, js8f_num_vec[i].vout,
                js8f_num_vec[i].ok);
            fails++;
        }
    }
    for (i = 0; i < js8f_packcmd_n; i++) {
        int packed = -1;
        unsigned got = wsjtx_js8f_pack_cmd(
            (uint8_t)js8f_packcmd_vec[i].cmd,
            (uint8_t)js8f_packcmd_vec[i].num, &packed);

        if (got != js8f_packcmd_vec[i].vout ||
            packed != js8f_packcmd_vec[i].packed) {
            printf("FAIL packcmd-%d got %u/%d"
                " want %u/%d\n", i, got, packed,
                js8f_packcmd_vec[i].vout,
                js8f_packcmd_vec[i].packed);
            fails++;
        }
    }
    for (i = 0; i < js8f_uncmd_n; i++) {
        uint8_t num = 0;
        unsigned got = wsjtx_js8f_unpack_cmd(
            (uint8_t)js8f_uncmd_vec[i].vin, &num);

        if (got != js8f_uncmd_vec[i].vout ||
            num != js8f_uncmd_vec[i].num) {
            printf("FAIL uncmd-%d got %u/%u want %u/%u\n",
                i, got, num, js8f_uncmd_vec[i].vout,
                js8f_uncmd_vec[i].num);
            fails++;
        }
    }
    for (i = 0; i < js8f_pred_n; i++) {
        int snr = wsjtx_js8f_is_snr_cmd(
            js8f_pred_vec[i].vin);
        int allow = wsjtx_js8f_is_cmd_allowed(
            js8f_pred_vec[i].vin);
        int buf = wsjtx_js8f_is_cmd_buffered(
            js8f_pred_vec[i].vin);
        int ck = wsjtx_js8f_cmd_checksum_size(
            js8f_pred_vec[i].vin);
        int au = wsjtx_js8f_is_cmd_autoreply(
            js8f_pred_vec[i].vin);

        if (snr != js8f_pred_vec[i].snr ||
            allow != js8f_pred_vec[i].allow ||
            buf != js8f_pred_vec[i].buf ||
            ck != js8f_pred_vec[i].cksum ||
            au != js8f_pred_vec[i].auto_) {
            printf("FAIL pred-%d got %d/%d/%d/%d/%d"
                " want %d/%d/%d/%d/%d\n", i, snr, allow,
                buf, ck, au, js8f_pred_vec[i].snr,
                js8f_pred_vec[i].allow,
                js8f_pred_vec[i].buf,
                js8f_pred_vec[i].cksum,
                js8f_pred_vec[i].auto_);
            fails++;
        }
    }
    for (i = 0; i < js8f_crc_n; i++) {
        char s16[4], s32[7];

        wsjtx_js8f_crc16(js8f_crc_vec[i].vin, s16,
            sizeof(s16));
        wsjtx_js8f_crc32(js8f_crc_vec[i].vin, s32,
            sizeof(s32));
        CHECK_STR("crc16", i, s16, js8f_crc_vec[i].sum16);
        CHECK_STR("crc32", i, s32, js8f_crc_vec[i].sum32);
    }
    for (i = 0; i < js8f_crcvalid_n; i++) {
        int ok16 = wsjtx_js8f_crc16_valid(
            js8f_crcvalid_vec[i].sum,
            js8f_crcvalid_vec[i].vin);
        int ok32 = wsjtx_js8f_crc32_valid(
            js8f_crcvalid_vec[i].sum,
            js8f_crcvalid_vec[i].vin);

        if (ok16 != js8f_crcvalid_vec[i].ok16 ||
            ok32 != js8f_crcvalid_vec[i].ok32) {
            printf("FAIL crcvalid-%d got %d/%d"
                " want %d/%d\n", i, ok16, ok32,
                js8f_crcvalid_vec[i].ok16,
                js8f_crcvalid_vec[i].ok32);
            fails++;
        }
    }
    for (i = 0; i < js8f_escape_n; i++) {
        uint16_t got[96];
        int n = wsjtx_js8f_escape(js8f_escape_vec[i].vin,
            (size_t)js8f_escape_vec[i].nin, got, 96);

        check_u16("escape", i, got, n,
            js8f_escape_vec[i].vout,
            js8f_escape_vec[i].nout);
    }
    for (i = 0; i < js8f_unescape_n; i++) {
        uint16_t got[16];
        int n = wsjtx_js8f_unescape(
            js8f_unescape_vec[i].vin,
            (size_t)js8f_unescape_vec[i].nin, got, 16);

        check_u16("unescape", i, got, n,
            js8f_unescape_vec[i].vout,
            js8f_unescape_vec[i].nout);
    }
    for (i = 0; i < js8f_strip_n; i++) {
        uint16_t r[16], l[16];
        int nr = wsjtx_js8f_rstrip(js8f_strip_vec[i].vin,
            (size_t)js8f_strip_vec[i].nin, r, 16);
        int nl = wsjtx_js8f_lstrip(js8f_strip_vec[i].vin,
            (size_t)js8f_strip_vec[i].nin, l, 16);

        check_u16("rstrip", i, r, nr, js8f_strip_vec[i].r,
            js8f_strip_vec[i].nr);
        check_u16("lstrip", i, l, nl, js8f_strip_vec[i].l,
            js8f_strip_vec[i].nl);
    }
    {
        int u, shown = 0;

        for (u = 0; u < 65536; u++) {
            int want = (js8f_isspace_vec[u / 8] >>
                (unsigned)(u % 8)) & 1;

            if (wsjtx_js8f_isspace_unit((uint16_t)u) !=
                want) {
                if (shown < 8) {
                    printf("FAIL isspace-%04x got %d"
                        " want %d\n", u, !want, want);
                }
                shown++;
                fails++;
            }
        }
        if (shown > 8) {
            printf("FAIL isspace: %d total\n", shown);
        }
    }
    for (i = 0; i < js8f_cqhb_n; i++) {
        CHECK_STR("cqstr", i,
            wsjtx_js8f_cq_str(js8f_cqhb_vec[i].nin),
            js8f_cqhb_vec[i].cq);
        CHECK_STR("hbstr", i,
            wsjtx_js8f_hb_str(js8f_cqhb_vec[i].nin),
            js8f_cqhb_vec[i].hb);
    }
    for (i = 0; i < js8f_startswith_n; i++) {
        int cq = wsjtx_js8f_starts_with_cq(
            js8f_startswith_vec[i].vin);
        int hb = wsjtx_js8f_starts_with_hb(
            js8f_startswith_vec[i].vin);

        if (cq != js8f_startswith_vec[i].cq ||
            hb != js8f_startswith_vec[i].hb) {
            printf("FAIL startswith-%d got %d/%d"
                " want %d/%d\n", i, cq, hb,
                js8f_startswith_vec[i].cq,
                js8f_startswith_vec[i].hb);
            fails++;
        }
    }
    for (i = 0; i < js8f_format_n; i++) {
        char got[5];

        wsjtx_js8f_format_snr(js8f_format_vec[i].vin, got,
            sizeof(got));
        CHECK_STR("format", i, got,
            js8f_format_vec[i].vout);
    }

    /* Port-defined guards for inputs the oracle leaves
     * undefined. */
    CHECK_INT("guard", 0, wsjtx_js8f_unpack5(""), 255);
    CHECK_INT("guard", 1, wsjtx_js8f_unpack6(""), 255);
    if (wsjtx_js8f_unpack16("00") != 0 ||
        wsjtx_js8f_unpack32("0") != 0 ||
        wsjtx_js8f_unpack64("0") != 0) {
        printf("FAIL guard-short\n");
        fails++;
    }
    {
        uint8_t rem = 9;
        uint64_t v = wsjtx_js8f_unpack72("short", &rem);

        if (v != 0 || rem != 0) {
            printf("FAIL guard-72\n");
            fails++;
        }
    }
    {
        char got[12];
        float dlong = 1, dlat = 1;
        int portable = 0;

        wsjtx_js8f_unpack_call(0xFFFFFFFFU, 0, got,
            sizeof(got));
        if (got[0] != '?') {
            printf("FAIL guard-uncall\n");
            fails++;
        }
        wsjtx_js8f_grid2deg("AB", &dlong, &dlat);
        if (dlong != 0.0f || dlat != 0.0f) {
            printf("FAIL guard-grid2deg\n");
            fails++;
        }
        if (wsjtx_js8f_pack_call("3X", &portable) != 0 ||
            portable != 0) {
            printf("FAIL guard-3x\n");
            fails++;
        }
    }
    {
        char tiny[2];
        uint16_t a[1] = { 'A' }, o[1];

        if (wsjtx_js8f_pack16(0, tiny, sizeof(tiny)) != -1 ||
            wsjtx_js8f_escape(a, 1, o, 0) != -1 ||
            wsjtx_js8f_unescape(a, 1, o, 0) != -1 ||
            wsjtx_js8f_rstrip(a, 1, o, 0) != -1 ||
            wsjtx_js8f_lstrip(a, 1, o, 0) != -1 ||
            wsjtx_js8f_unpack_call(0, 0, tiny,
                sizeof(tiny)) != -1) {
            printf("FAIL guard-cap\n");
            fails++;
        }
    }

    if (fails == 0)
        printf("js8frame: all ok\n");
    return fails != 0;
}
