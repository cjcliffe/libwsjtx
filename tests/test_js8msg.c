/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/js8msg.h>
#include <wsjtx/js8frame.h>
#include "js8msg_vectors.inc"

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

static void check_u16(const char *tag, int i,
    const uint16_t *got, int ngot, const uint16_t *want,
    int nwant)
{
    int k;

    if (ngot != nwant) {
        printf("FAIL %s-%d got n=%d want n=%d\n", tag, i,
            ngot, nwant);
        fails++;
        return;
    }
    for (k = 0; k < nwant; k++) {
        if (got[k] != want[k])
            break;
    }
    if (k != nwant) {
        printf("FAIL %s-%d content\n", tag, i);
        fails++;
    }
}

int main(void)
{
    int i;

    for (i = 0; i < js8m_key_n; i++) {
        int found = 0;
        int id = wsjtx_js8f_cmd_id(js8m_key_vec[i].key,
            &found);

        check_int("key", i, "found", found, 1);
        check_int("key", i, "id", id,
            js8m_key_vec[i].id);
        check_int("key", i, "allowed",
            wsjtx_js8f_is_cmd_allowed(js8m_key_vec[i].key),
            1);
    }
    for (i = 0; i < js8m_cmdstr_n; i++) {
        check_str("cmdstr", i, "key",
            wsjtx_js8f_cmd_str(js8m_cmdstr_vec[i].id),
            js8m_cmdstr_vec[i].key);
    }
    for (i = 0; i < js8m_packcmd_n; i++) {
        int packed = 0;
        unsigned got = wsjtx_js8f_pack_cmd(
            (uint8_t)js8m_packcmd_vec[i].cmd,
            (uint8_t)js8m_packcmd_vec[i].num, &packed);

        check_int("packcmd", i, "value", (int)got,
            (int)js8m_packcmd_vec[i].value);
        check_int("packcmd", i, "packed", packed,
            js8m_packcmd_vec[i].packed);
    }
    for (i = 0; i < js8m_unpackcmd_n; i++) {
        uint8_t num = 0;
        uint8_t cmd = wsjtx_js8f_unpack_cmd(
            (uint8_t)js8m_unpackcmd_vec[i].v, &num);

        check_int("unpackcmd", i, "cmd", cmd,
            (int)js8m_unpackcmd_vec[i].cmd);
        check_int("unpackcmd", i, "num", num,
            (int)js8m_unpackcmd_vec[i].num);
    }
    for (i = 0; i < js8m_framepack_n; i++) {
        char frame[13] = { 0 };
        int ok = wsjtx_js8msg_pack_frame(
            js8m_framepack_vec[i].call,
            js8m_framepack_vec[i].type,
            js8m_framepack_vec[i].num,
            js8m_framepack_vec[i].bits3, frame);

        check_int("framepack", i, "ok", ok,
            js8m_framepack_vec[i].frame[0] != 0 ? 1 : 0);
        check_str("framepack", i, "frame", frame,
            js8m_framepack_vec[i].frame);
    }
    for (i = 0; i < js8m_hbpack_n; i++) {
        char frame[13] = { 0 };
        int n = -999;
        int ok = wsjtx_js8msg_pack_heartbeat(
            js8m_hbpack_vec[i].text,
            (size_t)js8m_hbpack_vec[i].ntext,
            js8m_hbpack_vec[i].mycall,
            (size_t)js8m_hbpack_vec[i].nmycall, frame,
            &n);

        check_int("hbpack", i, "ok", ok,
            js8m_hbpack_vec[i].frame[0] != 0 ? 1 : 0);
        check_str("hbpack", i, "frame", frame,
            js8m_hbpack_vec[i].frame);
        check_int("hbpack", i, "n", n,
            js8m_hbpack_vec[i].n);
    }
    for (i = 0; i < js8m_mpack_n; i++) {
        char frame[13] = { 0 };
        int n = -999;
        int ok = wsjtx_js8msg_pack_compound(
            js8m_mpack_vec[i].text,
            (size_t)js8m_mpack_vec[i].ntext, frame, &n);

        check_int("mpack", i, "ok", ok,
            js8m_mpack_vec[i].frame[0] != 0 ? 1 : 0);
        check_str("mpack", i, "frame", frame,
            js8m_mpack_vec[i].frame);
        check_int("mpack", i, "n", n,
            js8m_mpack_vec[i].n);
    }
    for (i = 0; i < js8m_dpack_n; i++) {
        char frame[13] = { 0 };
        char to[16] = "UNSET";
        char cmd[20] = "UNSET";
        char num[8] = "UNSET";
        int tc = -999, n = -999;
        int ok = wsjtx_js8msg_pack_directed(
            js8m_dpack_vec[i].text,
            (size_t)js8m_dpack_vec[i].ntext,
            js8m_dpack_vec[i].mycall,
            (size_t)js8m_dpack_vec[i].nmycall, frame, to,
            &tc, cmd, num, &n);

        check_int("dpack", i, "ok", ok,
            js8m_dpack_vec[i].frame[0] != 0 ? 1 : 0);
        check_str("dpack", i, "frame", frame,
            js8m_dpack_vec[i].frame);
        check_str("dpack", i, "to", to,
            js8m_dpack_vec[i].to);
        check_int("dpack", i, "tocompound", tc,
            js8m_dpack_vec[i].tocompound);
        check_str("dpack", i, "cmd", cmd,
            js8m_dpack_vec[i].cmd);
        check_str("dpack", i, "num", num,
            js8m_dpack_vec[i].num);
        check_int("dpack", i, "n", n,
            js8m_dpack_vec[i].n);
    }
    for (i = 0; i < js8m_apack_n; i++) {
        char frame[13] = { 0 };
        int n = -999;
        int ok = wsjtx_js8msg_pack_data(
            js8m_apack_vec[i].text,
            (size_t)js8m_apack_vec[i].ntext, frame, &n);

        check_int("apack", i, "ok", ok, 1);
        check_str("apack", i, "frame", frame,
            js8m_apack_vec[i].frame);
        check_int("apack", i, "n", n,
            js8m_apack_vec[i].n);
    }
    for (i = 0; i < js8m_spack_n; i++) {
        char frame[13] = { 0 };
        int n = -999;
        int ok = wsjtx_js8msg_pack_fast(
            js8m_spack_vec[i].text,
            (size_t)js8m_spack_vec[i].ntext, frame, &n);

        check_int("spack", i, "ok", ok, 1);
        check_str("spack", i, "frame", frame,
            js8m_spack_vec[i].frame);
        check_int("spack", i, "n", n,
            js8m_spack_vec[i].n);
    }
    for (i = 0; i < js8m_frunpack_n; i++) {
        wsjtx_js8msg_frame_t fr;
        int ok = wsjtx_js8msg_unpack_frame(
            js8m_frunpack_vec[i].frame, &fr);

        check_int("frunpack", i, "ok", ok,
            js8m_frunpack_vec[i].ok);
        check_str("frunpack", i, "call", fr.call,
            js8m_frunpack_vec[i].call);
        check_int("frunpack", i, "nparts", fr.nparts,
            js8m_frunpack_vec[i].nparts);
        check_int("frunpack", i, "type", fr.type,
            js8m_frunpack_vec[i].type);
        check_int("frunpack", i, "num", (int)fr.num,
            (int)js8m_frunpack_vec[i].num);
        check_int("frunpack", i, "bits3", (int)fr.bits3,
            (int)js8m_frunpack_vec[i].bits3);
    }
    for (i = 0; i < js8m_hbunpack_n; i++) {
        wsjtx_js8msg_hb_t hb;
        int ok = wsjtx_js8msg_unpack_heartbeat(
            js8m_hbunpack_vec[i].frame, &hb);

        check_int("hbunpack", i, "ok", ok,
            js8m_hbunpack_vec[i].ok);
        check_str("hbunpack", i, "call", hb.call,
            js8m_hbunpack_vec[i].call);
        check_str("hbunpack", i, "grid", hb.grid,
            js8m_hbunpack_vec[i].grid);
        check_int("hbunpack", i, "nparts", hb.nparts,
            js8m_hbunpack_vec[i].nparts);
        check_int("hbunpack", i, "type", hb.type,
            js8m_hbunpack_vec[i].type);
        check_int("hbunpack", i, "isalt", hb.is_alt,
            js8m_hbunpack_vec[i].isalt);
        check_int("hbunpack", i, "bits3", (int)hb.bits3,
            (int)js8m_hbunpack_vec[i].bits3);
    }
    for (i = 0; i < js8m_munpack_n; i++) {
        wsjtx_js8msg_cp_t cp;
        int ok = wsjtx_js8msg_unpack_compound(
            js8m_munpack_vec[i].frame, &cp);

        check_int("munpack", i, "ok", ok,
            js8m_munpack_vec[i].ok);
        check_str("munpack", i, "call", cp.call,
            js8m_munpack_vec[i].call);
        check_str("munpack", i, "extra", cp.extra,
            js8m_munpack_vec[i].extra);
        check_str("munpack", i, "snr", cp.snr,
            js8m_munpack_vec[i].snr);
        check_int("munpack", i, "nparts", cp.nparts,
            js8m_munpack_vec[i].nparts);
        check_int("munpack", i, "type", cp.type,
            js8m_munpack_vec[i].type);
        check_int("munpack", i, "bits3", (int)cp.bits3,
            (int)js8m_munpack_vec[i].bits3);
    }
    for (i = 0; i < js8m_dunpack_n; i++) {
        wsjtx_js8msg_dr_t dr;
        int ok = wsjtx_js8msg_unpack_directed(
            js8m_dunpack_vec[i].frame, &dr);

        check_int("dunpack", i, "ok", ok,
            js8m_dunpack_vec[i].ok);
        check_str("dunpack", i, "from", dr.from,
            js8m_dunpack_vec[i].from);
        check_str("dunpack", i, "to", dr.to,
            js8m_dunpack_vec[i].to);
        check_str("dunpack", i, "cmd", dr.cmd,
            js8m_dunpack_vec[i].cmd);
        check_str("dunpack", i, "num", dr.num,
            js8m_dunpack_vec[i].num);
        check_int("dunpack", i, "hasnum", dr.has_num,
            js8m_dunpack_vec[i].hasnum);
        check_int("dunpack", i, "nparts", dr.nparts,
            js8m_dunpack_vec[i].nparts);
        check_int("dunpack", i, "type", dr.type,
            js8m_dunpack_vec[i].type);
    }
    for (i = 0; i < js8m_aunpack_n; i++) {
        uint16_t text[384];
        int n = wsjtx_js8msg_unpack_data(
            js8m_aunpack_vec[i].frame, text,
            sizeof(text) / sizeof(text[0]));

        check_u16("aunpack", i, text, n,
            js8m_aunpack_vec[i].text,
            js8m_aunpack_vec[i].ntext);
    }
    for (i = 0; i < js8m_sunpack_n; i++) {
        uint16_t text[384];
        int n = wsjtx_js8msg_unpack_fast(
            js8m_sunpack_vec[i].frame, text,
            sizeof(text) / sizeof(text[0]));

        check_u16("sunpack", i, text, n,
            js8m_sunpack_vec[i].text,
            js8m_sunpack_vec[i].ntext);
    }
    for (i = 0; i < js8m_decode_n; i++) {
        wsjtx_js8msg_decoded_t d;
        uint16_t msg[512];
        int k, n = wsjtx_js8msg_decode(
            js8m_decode_vec[i].frame,
            js8m_decode_vec[i].bits, &d, msg,
            sizeof(msg) / sizeof(msg[0]));

        check_int("decode", i, "type", d.type,
            js8m_decode_vec[i].type);
        check_u16("decode", i, msg, n,
            js8m_decode_vec[i].message,
            js8m_decode_vec[i].nmessage);
        check_str("decode", i, "compound", d.compound,
            js8m_decode_vec[i].compound);
        check_int("decode", i, "ndirected", d.ndirected,
            js8m_decode_vec[i].ndirected);
        for (k = 0; k < 4; k++) {
            char field[16];

            snprintf(field, sizeof(field), "directed%d",
                k);
            check_str("decode", i, field, d.directed[k],
                js8m_decode_vec[i].directed[k]);
        }
        check_str("decode", i, "extra", d.extra,
            js8m_decode_vec[i].extra);
        check_int("decode", i, "isalt", d.is_alt,
            js8m_decode_vec[i].isalt);
        check_int("decode", i, "ishb", d.is_heartbeat,
            js8m_decode_vec[i].ishb);
    }
    {
        static const char *names[] = {
            "FrameHeartbeat", "FrameCompound",
            "FrameCompoundDirected", "FrameDirected",
            "FrameData", "FrameUnknown",
            "FrameDataCompressed",
        };

        for (i = 0; i < 7; i++)
            check_str("typename", i, "name",
                wsjtx_js8msg_frame_type_str(i), names[i]);
        check_str("typename", 7, "name",
            wsjtx_js8msg_frame_type_str(7), "FrameUnknown");
        check_str("typename", 8, "name",
            wsjtx_js8msg_frame_type_str(255),
            "FrameUnknown");
        check_str("typename", 9, "name",
            wsjtx_js8msg_frame_type_str(-1),
            "FrameUnknown");
    }
    {
        wsjtx_js8msg_decoded_t d;
        uint16_t msg[512];
        uint16_t tiny[1];

        if (wsjtx_js8msg_decode("2URtg4DOP+++", 0, &d,
            msg, 0) != -1 ||
            wsjtx_js8msg_unpack_data("tYuMzoX+++++",
            tiny, 0) != -1 ||
            wsjtx_js8msg_unpack_fast("UBXRtA7+++++",
            tiny, 0) != -1) {
            printf("FAIL guard-cap\n");
            fails++;
        }
    }

    if (fails == 0)
        printf("js8msg: all ok\n");
    return fails != 0;
}
