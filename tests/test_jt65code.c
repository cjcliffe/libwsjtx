/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <string.h>
#include <wsjtx/jt65code.h>

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

static int checksum22(const char *img)
{
    int i, sum = 0;

    for (i = 0; i < 22; i++)
        sum += (i + 1) * (unsigned char)img[i];
    return sum;
}

/* Oracle fixtures from WSJT-X lib/testmsg.f90 plus the five extra
 * messages jt65code -t appends: input, expected 22-char image with
 * dots for blanks, itype, and image checksum. */
static const struct {
    const char *in, *dots;
    int itype, sum;
} cases[] = {
    { "CQ WB9XYZ EN34", "CQ.WB9XYZ.EN34........", 1, 11625 },
    { "CQ DX WB9XYZ EN34", "CQ.DX.WB9XYZ.EN34.....", 1, 13270 },
    { "QRZ WB9XYZ EN34", "QRZ.WB9XYZ.EN34.......", 1, 12222 },
    { "KA1ABC WB9XYZ EN34", "KA1ABC.WB9XYZ.EN34....", 1, 13792 },
    { "KA1ABC WB9XYZ RO", "KA1ABC.WB9XYZ.RO......", 1, 13320 },
    { "KA1ABC WB9XYZ -21", "KA1ABC.WB9XYZ.-21.....", 1, 12590 },
    { "KA1ABC WB9XYZ R-19", "KA1ABC.WB9XYZ.R-19....", 1, 13515 },
    { "KA1ABC WB9XYZ RRR", "KA1ABC.WB9XYZ.RRR.....", 1, 14218 },
    { "KA1ABC WB9XYZ 73", "KA1ABC.WB9XYZ.73......", 1, 12467 },
    { "KA1ABC WB9XYZ", "KA1ABC.WB9XYZ.........", 1, 11818 },
    { "CQ 010 WB9XYZ EN34", "CQ.010.WB9XYZ.EN34....", 1, 13498 },
    { "CQ 999 WB9XYZ EN34", "CQ.999.WB9XYZ.EN34....", 1, 13628 },
    { "CQ EU WB9XYZ EN34", "CQ.EU.WB9XYZ.EN34.....", 1, 13259 },
    { "CQ WY WB9XYZ EN34", "CQ.WY.WB9XYZ.EN34.....", 1, 13351 },
    { "1A/KA1ABC WB9XYZ", "1A/KA1ABC.WB9XYZ......", 2, 13386 },
    { "E5/KA1ABC WB9XYZ", "E5/KA1ABC.WB9XYZ......", 2, 13382 },
    { "KA1ABC 1A/WB9XYZ", "KA1ABC.1A/WB9XYZ......", 2, 13256 },
    { "KA1ABC E5/WB9XYZ", "KA1ABC.E5/WB9XYZ......", 2, 13308 },
    { "KA1ABC/P WB9XYZ", "KA1ABC/P.WB9XYZ.......", 3, 12877 },
    { "KA1ABC/A WB9XYZ", "KA1ABC/A.WB9XYZ.......", 3, 12757 },
    { "KA1ABC WB9XYZ/P", "KA1ABC.WB9XYZ/P.......", 3, 12748 },
    { "KA1ABC WB9XYZ/A", "KA1ABC.WB9XYZ/A.......", 3, 12523 },
    { "CQ KA1ABC/P", "CQ.KA1ABC/P...........", 3, 10164 },
    { "CQ WB9XYZ/A", "CQ.WB9XYZ/A...........", 3, 10652 },
    { "QRZ KA1ABC/P", "QRZ.KA1ABC/P..........", 3, 10612 },
    { "QRZ WB9XYZ/A", "QRZ.WB9XYZ/A..........", 3, 11175 },
    { "DE KA1ABC/P", "DE.KA1ABC/P...........", 3, 10141 },
    { "DE WB9XYZ/A", "DE.WB9XYZ/A...........", 3, 10629 },
    { "CQ 1A/KA1ABC", "CQ.1A/KA1ABC..........", 2, 10394 },
    { "CQ E5/KA1ABC", "CQ.E5/KA1ABC..........", 2, 10414 },
    { "DE 1A/KA1ABC", "DE.1A/KA1ABC..........", 2, 10371 },
    { "DE E5/KA1ABC", "DE.E5/KA1ABC..........", 2, 10391 },
    { "QRZ 1A/KA1ABC", "QRZ.1A/KA1ABC.........", 2, 10844 },
    { "QRZ E5/KA1ABC", "QRZ.E5/KA1ABC.........", 2, 10872 },
    { "CQ WB9XYZ/1A", "CQ.WB9XYZ/1A..........", 5, 10872 },
    { "CQ WB9XYZ/E5", "CQ.WB9XYZ/E5..........", 5, 10948 },
    { "QRZ WB9XYZ/1A", "QRZ.WB9XYZ/1A.........", 5, 11412 },
    { "QRZ WB9XYZ/E5", "QRZ.WB9XYZ/E5.........", 5, 11496 },
    { "DE WB9XYZ/1A", "DE.WB9XYZ/1A..........", 5, 10849 },
    { "DE WB9XYZ/E5", "DE.WB9XYZ/E5..........", 5, 10925 },
    { "CQ A000/KA1ABC FM07", "CQ.A000/KA1ABC.FM07...", 4, 13099 },
    { "CQ ZZZZ/KA1ABC FM07", "CQ.ZZZZ/KA1ABC.FM07...", 4, 13955 },
    { "QRZ W4/KA1ABC FM07", "QRZ.W4/KA1ABC.FM07....", 4, 12932 },
    { "DE W4/KA1ABC FM07", "DE.W4/KA1ABC.FM07.....", 4, 12312 },
    { "CQ W4/KA1ABC -22", "CQ.W4/KA1ABC.-22......", 4, 11221 },
    { "DE W4/KA1ABC -22", "DE.W4/KA1ABC.-22......", 4, 11198 },
    { "QRZ W4/KA1ABC -22", "QRZ.W4/KA1ABC.-22.....", 4, 11745 },
    { "CQ W4/KA1ABC R-22", "CQ.W4/KA1ABC.R-22.....", 4, 11970 },
    { "DE W4/KA1ABC R-22", "DE.W4/KA1ABC.R-22.....", 4, 11947 },
    { "QRZ W4/KA1ABC R-22", "QRZ.W4/KA1ABC.R-22....", 4, 12544 },
    { "DE W4/KA1ABC 73", "DE.W4/KA1ABC.73.......", 4, 11065 },
    { "CQ KA1ABC FM07", "CQ.KA1ABC.FM07........", 1, 10974 },
    { "QRZ KA1ABC FM07", "QRZ.KA1ABC.FM07.......", 1, 11481 },
    { "DE KA1ABC/VE6 FM07", "DE.KA1ABC/VE6.FM07....", 5, 12913 },
    { "CQ KA1ABC/VE6 -22", "CQ.KA1ABC/VE6.-22.....", 5, 11749 },
    { "DE KA1ABC/VE6 -22", "DE.KA1ABC/VE6.-22.....", 5, 11726 },
    { "QRZ KA1ABC/VE6 -22", "QRZ.KA1ABC/VE6.-22....", 5, 12311 },
    { "CQ KA1ABC/VE6 R-22", "CQ.KA1ABC/VE6.R-22....", 5, 12548 },
    { "DE KA1ABC/VE6 R-22", "DE.KA1ABC/VE6.R-22....", 5, 12525 },
    { "QRZ KA1ABC/VE6 R-22", "QRZ.KA1ABC/VE6.R-22...", 5, 13160 },
    { "DE KA1ABC 73", "DE.KA1ABC.73..........", 1, 9944 },
    { "HELLO WORLD", "HELLO.WORLD...........", 6, 10800 },
    { "ZL4/KA1ABC 73", "ZL4/KA1ABC.73.........", 6, 10337 },
    { "KA1ABC XL/WB9XYZ", "KA1ABC.XL/WB9.........", 6, 11100 },
    { "KA1ABC WB9XYZ/W4", "KA1ABC.WB9XYZ.........", 6, 11818 },
    { "DE KA1ABC/QRP 2W", "DE.KA1ABC/QRP.........", 6, 11376 },
    { "KA1ABC/1 WB9XYZ/1", "KA1ABC/1.WB9X.........", 6, 10961 },
    { "123456789ABCDEFGH", "123456789ABCD.........", 6, 10693 },
    { "KA1ABC WB9XYZ EN34 OOO", "KA1ABC.WB9XYZ.EN34.OOO", 1, 16753 },
    { "KA1ABC WB9XYZ OOO", "KA1ABC.WB9XYZ.OOO.....", 1, 14074 },
    { "RO", "RO....................", -1, 8240 },
    { "RRR", "RRR...................", -1, 8396 },
    { "73", "73....................", -1, 8157 }
};

/* Packed and channel symbols from jt65code for four messages. */
static const char *vec_msgs[] = {
    "1A/KA1ABC WB9XYZ",
    "E5/KA1ABC WB9XYZ",
    "KA1ABC WB9XYZ EN34",
    "KA1ABC WB9XYZ -21"
};

static const int vec_dgen[4][12] = {
    { 34, 16, 49, 32, 51, 26, 31, 40, 41, 16, 2, 47 },
    { 34, 16, 49, 32, 51, 26, 31, 40, 41, 18, 63, 14 },
    { 34, 16, 49, 32, 51, 26, 31, 40, 41, 22, 0, 38 },
    { 34, 16, 49, 32, 51, 26, 31, 40, 41, 23, 58, 38 }
};

static const int vec_sent[4][63] = {
    { 37, 18, 10, 50, 26, 15, 18, 47, 23, 6, 37, 31, 29, 28, 21, 0, 15,
      16, 53, 50, 57, 61, 62, 2, 33, 51, 60, 46, 38, 54, 43, 62, 19,
      38, 24, 61, 49, 55, 24, 43, 49, 21, 54, 41, 24, 61, 13, 58, 49,
      22, 9, 10, 48, 3, 40, 38, 17, 7, 49, 15, 8, 42, 56 },
    { 46, 24, 15, 3, 63, 15, 58, 16, 23, 6, 9, 40, 41, 13, 38, 27, 13,
      16, 11, 24, 18, 52, 6, 61, 42, 51, 60, 40, 51, 63, 5, 30, 42, 18,
      24, 61, 18, 45, 27, 53, 47, 4, 55, 41, 27, 20, 59, 53, 33, 58,
      16, 43, 48, 32, 31, 27, 0, 57, 63, 33, 54, 42, 9 },
    { 3, 9, 34, 51, 45, 36, 45, 61, 23, 50, 18, 51, 58, 3, 44, 15, 28,
      16, 8, 36, 47, 61, 44, 50, 44, 51, 60, 46, 3, 28, 51, 36, 28,
      46, 24, 61, 55, 5, 30, 58, 45, 34, 62, 41, 29, 5, 63, 24, 45, 2,
      3, 9, 48, 0, 1, 30, 53, 45, 59, 63, 61, 42, 53 },
    { 6, 47, 41, 47, 20, 28, 30, 37, 23, 14, 39, 55, 58, 7, 4, 17, 52,
      16, 27, 29, 30, 10, 1, 24, 13, 51, 60, 16, 2, 36, 15, 22, 24,
      60, 24, 61, 59, 54, 40, 55, 28, 51, 24, 41, 28, 56, 13, 10, 2,
      35, 9, 53, 48, 39, 61, 1, 38, 17, 58, 24, 1, 42, 53 }
};

/* Prefix-table spot checks: each name pins its table slot through
 * the packed grid symbols, which identify the slot uniquely. */
static const struct {
    const char *pfx;
    int tail[3];
} spots[] = {
    { "1S", { 16, 2, 48 } },
    { "4U1U", { 16, 14, 1 } },
    { "7P", { 16, 22, 31 } },
    { "A5", { 16, 36, 33 } },
    { "CE0Y", { 16, 44, 62 } },
    { "EA8", { 16, 56, 15 } },
    { "H40", { 17, 17, 32 } },
    { "JDO", { 17, 34, 23 } },
    { "OA", { 17, 48, 30 } },
    { "R1M", { 17, 62, 32 } },
    { "T33", { 18, 6, 63 } },
    { "VK0M", { 18, 26, 43 } },
    { "XZ", { 18, 43, 35 } },
    { "KC4", { 18, 63, 13 } }
};

static void roundtrip(wsjtx_jt65code_t *code, int idx)
{
    char name[48], msg[23], msg1[23], decoded[23], cok[4], want[23];
    int nspecial, itype, dgen[12], sent[63], tmp[63], recd[12], nerr, i;
    float flip;

    memset(msg, ' ', 22);
    memcpy(msg, cases[idx].in, strlen(cases[idx].in));
    msg[22] = '\0';
    wsjtx_jt65code_format(msg);
    wsjtx_jt65code_check(msg, cok, &nspecial, &flip);
    memcpy(msg1, msg, 23);
    if (nspecial > 0) {
        memset(decoded, ' ', 22);
        decoded[22] = '\0';
        if (nspecial == 2)
            memcpy(decoded, "RO", 2);
        else if (nspecial == 3)
            memcpy(decoded, "RRR", 3);
        else
            memcpy(decoded, "73", 2);
        itype = -1;
    } else {
        wsjtx_jt65code_pack(code, msg1, dgen, &itype);
        wsjtx_jt65code_rs_encode(code, dgen, sent);
        wsjtx_jt65code_interleave(sent, 1);
        wsjtx_jt65code_gray(sent, 63, 1);
        memcpy(tmp, sent, sizeof(tmp));
        wsjtx_jt65code_gray(tmp, 63, -1);
        wsjtx_jt65code_interleave(tmp, -1);
        nerr = wsjtx_jt65code_rs_decode(code, tmp, NULL, 0, recd, NULL);
        snprintf(name, sizeof(name), "case %d nerr", idx + 1);
        check(name, nerr == 0);
        wsjtx_jt65code_unpack(code, recd, decoded);
        if (memcmp(cok, "OOO", 3) == 0)
            memcpy(decoded + 19, "OOO", 3);
        wsjtx_jt65code_format(decoded);
    }
    for (i = 0; i < 22; i++)
        want[i] = cases[idx].dots[i] == '.' ? ' ' : cases[idx].dots[i];
    want[22] = '\0';
    snprintf(name, sizeof(name), "case %d len", idx + 1);
    check(name, strlen(cases[idx].dots) == 22);
    snprintf(name, sizeof(name), "case %d itype", idx + 1);
    check(name, itype == cases[idx].itype);
    snprintf(name, sizeof(name), "case %d image", idx + 1);
    check(name, memcmp(decoded, want, 22) == 0);
    snprintf(name, sizeof(name), "case %d sum", idx + 1);
    check(name, checksum22(decoded) == cases[idx].sum);
    snprintf(name, sizeof(name), "case %d flip", idx + 1);
    if (idx == 68 || idx == 69)
        check(name, flip == -1.0f && memcmp(cok, "OOO", 3) == 0);
    else
        check(name, flip == 1.0f && memcmp(cok, "   ", 3) == 0);
}

static void vectors(wsjtx_jt65code_t *code)
{
    char name[48];
    int m, dgen[12], sent[63], itype;

    for (m = 0; m < 4; m++) {
        wsjtx_jt65code_pack(code, vec_msgs[m], dgen, &itype);
        snprintf(name, sizeof(name), "vec %d dgen", m);
        check(name, memcmp(dgen, vec_dgen[m], sizeof(dgen)) == 0);
        wsjtx_jt65code_rs_encode(code, dgen, sent);
        wsjtx_jt65code_interleave(sent, 1);
        wsjtx_jt65code_gray(sent, 63, 1);
        snprintf(name, sizeof(name), "vec %d sent", m);
        check(name, memcmp(sent, vec_sent[m], sizeof(sent)) == 0);
    }
}

static void tablespot(wsjtx_jt65code_t *code)
{
    static const int head[9] = { 34, 16, 49, 32, 51, 26, 31, 40, 41 };
    char name[48], msg[24];
    int s, dgen[12], want[12], itype;

    for (s = 0; s < 14; s++) {
        snprintf(msg, sizeof(msg), "%s/KA1ABC WB9XYZ", spots[s].pfx);
        wsjtx_jt65code_pack(code, msg, dgen, &itype);
        memcpy(want, head, sizeof(head));
        memcpy(want + 9, spots[s].tail, sizeof(spots[s].tail));
        snprintf(name, sizeof(name), "spot %s", spots[s].pfx);
        check(name, itype == 2 && memcmp(dgen, want, sizeof(want)) == 0);
    }
}

static void rscodes(wsjtx_jt65code_t *code)
{
    int dgen[12], sent[63], bad[63], recd[12], era[51], itype, nerr, i;

    wsjtx_jt65code_pack(code, "KA1ABC WB9XYZ EN34", dgen, &itype);
    wsjtx_jt65code_rs_encode(code, dgen, sent);
    memcpy(bad, sent, sizeof(bad));
    for (i = 0; i < 25; i++)
        bad[i] = (bad[i] + 1) % 64;
    nerr = wsjtx_jt65code_rs_decode(code, bad, NULL, 0, recd, NULL);
    check("rs 25 errors", nerr == 25 && memcmp(recd, dgen, sizeof(dgen)) == 0);
    for (i = 0; i < 11; i++)
        era[i] = i;
    nerr = wsjtx_jt65code_rs_decode(code, sent, era, 11, recd, NULL);
    check("rs flagged intact", nerr == 0 && memcmp(recd, dgen, sizeof(recd)) == 0);
    memcpy(bad, sent, sizeof(bad));
    for (i = 0; i < 12; i++) {
        era[i] = 51 + i;
        bad[51 + i] = 0;
    }
    for (; i < 51; i++) {
        era[i] = i - 12;
        bad[i - 12] = 0;
    }
    nerr = wsjtx_jt65code_rs_decode(code, bad, era, 51, recd, NULL);
    check("rs 51 erasures", nerr == 51 && memcmp(recd, dgen, sizeof(recd)) == 0);
    era[0] = 99;
    nerr = wsjtx_jt65code_rs_decode(code, sent, era, 1, recd, NULL);
    check("rs oob erasure", nerr == 0 && memcmp(recd, dgen, sizeof(recd)) == 0);
}

int main(void)
{
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    int i;

    check("alloc", code != NULL);
    if (code == NULL)
        return 1;
    for (i = 0; i < 73; i++)
        roundtrip(code, i);
    vectors(code);
    tablespot(code);
    rscodes(code);
    wsjtx_jt65code_free(code);
    return fails ? 1 : 0;
}
