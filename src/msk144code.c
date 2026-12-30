/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/jt77code.h>
#include <wsjtx/msk144code.h>

/* Message layer ported from WSJT-X lib/genmsk_128_90.f90,
 * lib/encode_128_90.f90, lib/genmsk40.f90, and
 * lib/encode_msk40.f90 with the CRC13, lookup3 hash,
 * and message-format helpers inline. The transmit
 * waveform arrays stay out; the tone map reads the
 * channel bits directly. */

#define MSK_M 38
#define MSK_K 90

struct wsjtx_msk144code {
    int8_t gen[MSK_M][MSK_K];
    int8_t gen40[16][16];
};

static const char *msk_genrows[MSK_M] = {
    "a08ea80879050a5e94da994",
    "59f3b48040ca089c81ee880",
    "e4070262802e31b7b17d3dc",
    "95cbcbaf032dc3d960bacc8",
    "c4d79b5dcc21161a254ffbc",
    "93fde9cdbf2622a70868424",
    "e73b888bb1b01167379ba28",
    "45a0d0a0f39a7ad2439949c",
    "759acef19444bcad79c4964",
    "71eb4dddf4f5ed9e2ea17e0",
    "80f0ad76fb247d6b4ca8d38",
    "184fff3aa1b82dc66640104",
    "ca4e320bb382ed14cbb1094",
    "52514447b90e25b9e459e28",
    "dd10c1666e071956bd0df38",
    "99c332a0b792a2da8ef1ba8",
    "7bd9f688e7ed402e231aaac",
    "00fcad76eb647d6a0ca8c38",
    "6ac8d0499c43b02eed78d70",
    "2c2c764baf795b4788db010",
    "0e907bf9e280d2624823dd0",
    "b857a6e315afd8c1c925e64",
    "8deb58e22d73a141cae3778",
    "22d3cb80d92d6ac132dfe08",
    "754763877b28c187746855c",
    "1d1bb7cf6953732e04ebca4",
    "2c65e0ea4466ab9f5e1deec",
    "6dc530ca37fc916d1f84870",
    "49bccbbee152355be7ac984",
    "e8387f3f4367cf45a150448",
    "8ce25e03d67d51091c81884",
    "b798012ffa40a93852752c8",
    "2e43307933adfca37adc3c8",
    "ca06e0a42ca1ec782d6c06c",
    "c02b762927556a7039e638c",
    "4a3e9b7d08b6807f8619fac",
    "45e8030f68997bb68544424",
    "7e79362c16773efc6482e30",
};

static const uint16_t msk_g40[16] = {
    0x4428, 0x5a6b, 0x1b04, 0x2c12, 0x60c4, 0x1071,
    0xbe6a, 0x36dd, 0xc580, 0xad9a, 0xeca2, 0x7843,
    0x332e, 0xa685, 0x5906, 0x1efe,
};

static const int8_t msk_colorder[32] = {
    4, 1, 2, 3, 0, 8, 6, 10, 13, 28, 20, 23, 17, 15,
    27, 25, 16, 12, 18, 19, 7, 21, 22, 11, 24, 5,
    26, 14, 9, 29, 30, 31,
};

static const int8_t msk_s8[8] = { 0, 1, 1, 1, 0, 0, 1, 0 };
static const int8_t msk_s8r[8] = { 1, 0, 1, 1, 0, 0, 0, 1 };

static const char msk_rpt[16][5] = {
    "-03 ", "+00 ", "+03 ", "+06 ", "+10 ", "+13 ",
    "+16 ", "R-03", "R+00", "R+03", "R+06", "R+10",
    "R+13", "R+16", "RRR ", "73  ",
};

wsjtx_msk144code_t *wsjtx_msk144code_alloc(void)
{
    wsjtx_msk144code_t *f =
        (wsjtx_msk144code_t *)calloc(1, sizeof(*f));
    int i, j, jj;

    if (f == NULL)
        return NULL;
    for (i = 0; i < MSK_M; i++) {
        for (j = 0; j < 23; j++) {
            char c = msk_genrows[i][j];
            int v = c >= 'a' ? c - 'a' + 10 : c - '0';
            int nb = j == 22 ? 2 : 4;

            for (jj = 0; jj < nb; jj++) {
                if ((v >> (3 - jj)) & 1)
                    f->gen[i][j * 4 + jj] = 1;
            }
        }
    }
    for (i = 0; i < 16; i++) {
        for (j = 0; j < 16; j++) {
            if ((msk_g40[i] >> (15 - j)) & 1)
                f->gen40[i][j] = 1;
        }
    }
    return f;
}

void wsjtx_msk144code_free(wsjtx_msk144code_t *f)
{
    free(f);
}

/* Bit-serial CRC-13 division, poly 0x15D7, over 96 bits:
 * 77 message bits plus 19 zero pad bits, matching the raw
 * remainder upstream computes over the same padded input. */
static int msk_crc13(const int *bits)
{
    unsigned rem = 0;
    int i;

    for (i = 0; i < 96; i++) {
        unsigned bit = (unsigned)bits[i] & 1u;
        unsigned out = (rem >> 12) & 1u;

        rem = ((rem << 1) | bit) & 0x1FFFu;
        if (out)
            rem ^= 0x15D7u;
    }
    return (int)rem;
}

static uint32_t msk_rot(uint32_t x, int k)
{
    return (x << k) | (x >> (32 - k));
}

static void msk_mix(uint32_t *a, uint32_t *b, uint32_t *c)
{
    *a -= *c;
    *a ^= msk_rot(*c, 4);
    *c += *b;
    *b -= *a;
    *b ^= msk_rot(*a, 6);
    *a += *c;
    *c -= *b;
    *c ^= msk_rot(*b, 8);
    *b += *a;
    *a -= *c;
    *a ^= msk_rot(*c, 16);
    *c += *b;
    *b -= *a;
    *b ^= msk_rot(*a, 19);
    *a += *c;
    *c -= *b;
    *c ^= msk_rot(*b, 4);
    *b += *a;
}

static void msk_final(uint32_t *a, uint32_t *b, uint32_t *c)
{
    *c ^= *b;
    *c -= msk_rot(*b, 14);
    *a ^= *c;
    *a -= msk_rot(*c, 11);
    *b ^= *a;
    *b -= msk_rot(*a, 25);
    *c ^= *b;
    *c -= msk_rot(*b, 16);
    *a ^= *c;
    *a -= msk_rot(*c, 4);
    *b ^= *a;
    *b -= msk_rot(*a, 14);
    *c ^= *b;
    *c -= msk_rot(*b, 24);
}

/* Lookup3 little-endian hash over bytes, masked to 15
 * bits. The byte path matches the aligned paths bit
 * for bit. */
static uint32_t msk_nhash(const uint8_t *key, size_t length,
    uint32_t initval)
{
    uint32_t a, b, c;

    a = b = c = 0xdeadbeefu + (uint32_t)length + initval;
    while (length > 12) {
        a += key[0];
        a += (uint32_t)key[1] << 8;
        a += (uint32_t)key[2] << 16;
        a += (uint32_t)key[3] << 24;
        b += key[4];
        b += (uint32_t)key[5] << 8;
        b += (uint32_t)key[6] << 16;
        b += (uint32_t)key[7] << 24;
        c += key[8];
        c += (uint32_t)key[9] << 8;
        c += (uint32_t)key[10] << 16;
        c += (uint32_t)key[11] << 24;
        msk_mix(&a, &b, &c);
        length -= 12;
        key += 12;
    }
    switch (length) {
    case 12:
        c += (uint32_t)key[11] << 24;
        /* fall through */
    case 11:
        c += (uint32_t)key[10] << 16;
        /* fall through */
    case 10:
        c += (uint32_t)key[9] << 8;
        /* fall through */
    case 9:
        c += key[8];
        /* fall through */
    case 8:
        b += (uint32_t)key[7] << 24;
        /* fall through */
    case 7:
        b += (uint32_t)key[6] << 16;
        /* fall through */
    case 6:
        b += (uint32_t)key[5] << 8;
        /* fall through */
    case 5:
        b += key[4];
        /* fall through */
    case 4:
        a += (uint32_t)key[3] << 24;
        /* fall through */
    case 3:
        a += (uint32_t)key[2] << 16;
        /* fall through */
    case 2:
        a += (uint32_t)key[1] << 8;
        /* fall through */
    case 1:
        a += key[0];
        break;
    case 0:
        return c & 32767u;
    }
    msk_final(&a, &b, &c);
    return c & 32767u;
}

/* Upper-case and collapse blank runs in a 37-char
 * image. */
static void msk_fmtmsg(char *msg)
{
    int iz = 37, i, iter;

    for (i = 0; i < 37; i++) {
        if (msg[i] >= 'a' && msg[i] <= 'z')
            msg[i] = (char)(msg[i] + 'A' - 'a');
        if (msg[i] != ' ')
            iz = i + 1;
    }
    for (iter = 0; iter < 37; iter++) {
        int ib2 = -1;

        for (i = 0; i + 1 < iz; i++) {
            if (msg[i] == ' ' && msg[i + 1] == ' ') {
                ib2 = i;
                break;
            }
        }
        if (ib2 < 0)
            return;
        memmove(msg + ib2, msg + ib2 + 1,
            (size_t)(37 - ib2 - 1));
        msg[36] = ' ';
        iz--;
    }
}

/* One-based index of c in msg, 0 when absent. */
static int msk_index(const char *msg, int n, char c)
{
    int i;

    for (i = 0; i < n; i++) {
        if (msg[i] == c)
            return i + 1;
    }
    return 0;
}

/* (32,16) short encode with the column reorder. */
static void msk_encode40(wsjtx_msk144code_t *f,
    const int8_t *message, int8_t *codeword)
{
    int8_t itmp[32];
    int i, j;

    for (i = 0; i < 16; i++) {
        int nsum = 0;

        for (j = 0; j < 16; j++)
            nsum += message[j] * f->gen40[i][j];
        itmp[i] = (int8_t)(nsum % 2);
    }
    for (i = 0; i < 16; i++)
        itmp[16 + i] = message[i];
    for (i = 0; i < 32; i++)
        codeword[msk_colorder[i]] = itmp[i];
}

/* Short message encode: report table, 12-bit call hash,
 * and the (32,16) code. msg is the 37-char image,
 * modified in place. itone takes 144 tones; only the
 * first 40 assign. */
static void msk_gen40(wsjtx_msk144code_t *f, char *msg,
    int ichk, int *itone, char *msgsent, int *itype)
{
    static const char bad[] = "*** bad message ***";
    char hashmsg[37];
    int8_t message[16], codeword[32], bitseq[40];
    int i1, i, irpt = -1, ig, ihash;

    *itype = -1;
    memcpy(msgsent, bad, sizeof(bad) - 1);
    memset(msgsent + sizeof(bad) - 1, ' ',
        37 - (sizeof(bad) - 1));
    for (i = 0; i < 144; i++)
        itone[i] = 0;
    i1 = msk_index(msg, 37, '>');
    if (i1 < 9)
        return;
    msk_fmtmsg(msg);
    if (i1 + 4 >= 37)
        return;
    for (i = 0; i < 16; i++) {
        if (memcmp(msg + i1 + 1, msk_rpt[i], 4) == 0) {
            irpt = i;
            break;
        }
    }
    if (irpt < 0)
        return;
    if (ichk < 10000) {
        memset(hashmsg, ' ', sizeof(hashmsg));
        memcpy(hashmsg, msg + 1, (size_t)(i1 - 2));
        ihash = (int)(msk_nhash((const uint8_t *)hashmsg,
            sizeof(hashmsg), 146) & 32767u);
        ihash &= 4095;
        ig = 16 * ihash + irpt;
    } else {
        ig = ichk - 10000;
    }
    for (i = 0; i < 16; i++)
        message[i] = (int8_t)((ig >> i) & 1);
    msk_encode40(f, message, codeword);
    for (i = 0; i < 8; i++)
        bitseq[i] = msk_s8r[i];
    for (i = 0; i < 32; i++)
        bitseq[8 + i] = codeword[i];
    for (i = 0; i < 40; i++)
        bitseq[i] = (int8_t)(2 * bitseq[i] - 1);
    for (i = 0; i < 20; i++) {
        itone[2 * i] =
            (bitseq[2 * i + 1] * bitseq[2 * i] + 1) / 2;
        itone[2 * i + 1] = -(bitseq[2 * i + 1] *
            bitseq[(2 * i + 2) % 40] - 1) / 2;
    }
    for (i = 0; i < 40; i++)
        itone[i] = -itone[i] + 1;
    memcpy(msgsent, msg, 37);
    *itype = 7;
}

/* (128,90) encode: CRC13 over the 77 message bits plus
 * padding, then the generator multiply. */
static void msk_encode128(wsjtx_msk144code_t *f,
    const int8_t *msgbits, int8_t *codeword)
{
    int bits[96];
    int message[90];
    int i, j;

    for (i = 0; i < 96; i++)
        bits[i] = 0;
    for (i = 0; i < 77; i++)
        bits[i] = msgbits[i];
    i = msk_crc13(bits);
    for (j = 0; j < 77; j++)
        message[j] = msgbits[j];
    for (j = 0; j < 13; j++)
        message[77 + j] = (i >> (12 - j)) & 1;
    for (i = 0; i < MSK_M; i++) {
        int nsum = 0;

        for (j = 0; j < MSK_K; j++)
            nsum += message[j] * f->gen[i][j];
        codeword[MSK_K + i] = (int8_t)(nsum % 2);
    }
    for (i = 0; i < MSK_K; i++)
        codeword[i] = (int8_t)message[i];
}

/* Fixed-tone frequency from the four chars past '@',
 * defaulting to 1000 like the list-directed read. */
static int msk_atfreq(const char *s, int *nfreq)
{
    int i = 0, neg = 0, n = 0, nd = 0;

    while (i < 4 && s[i] == ' ')
        i++;
    if (i < 4 && (s[i] == '+' || s[i] == '-')) {
        neg = s[i] == '-';
        i++;
    }
    while (i < 4 && s[i] >= '0' && s[i] <= '9') {
        n = n * 10 + s[i] - '0';
        nd++;
        i++;
    }
    if (nd == 0)
        return 0;
    while (i < 4 && s[i] != '\0') {
        if (s[i] != ' ')
            return 0;
        i++;
    }
    *nfreq = neg ? -n : n;
    return 1;
}

void wsjtx_msk144code_genmsk(wsjtx_msk144code_t *f,
    wsjtx_jt77code_t *code, const char *msg0, int ichk,
    char *msgsent, int *itone, int *itype)
{
    char message[38];
    char c77[77];
    int8_t msgbits[77], codeword[128], bitseq[144];
    int i1, i2, i, i3, n3;

    *itype = 1;
    if (msg0[0] == '@') {
        int nfreq = 1000;

        msk_atfreq(msg0 + 1, &nfreq);
        itone[0] = nfreq;
        return;
    }
    memset(message, ' ', 37);
    message[37] = '\0';
    for (i = 0; i < 37 && msg0[i] != '\0'; i++)
        message[i] = msg0[i];
    /* The shift grows with the loop index; only the
     * first pass ever runs, since every caller
     * collapses blanks first. */
    for (i = 1; i <= 37; i++) {
        if (message[0] != ' ')
            break;
        memmove(message, message + i, (size_t)(37 - i));
        memset(message + 37 - i, ' ', (size_t)i);
    }
    if (message[0] == '<') {
        i2 = msk_index(message, 37, '>');
        i1 = 0;
        if (i2 > 0)
            i1 = msk_index(message, i2, ' ');
        if (i1 > 0) {
            msk_gen40(f, message, ichk, itone, msgsent,
                itype);
            msgsent[37] = '\0';
            if (*itype < 0)
                return;
            itone[40] = -40;
            return;
        }
    }
    i3 = -1;
    n3 = -1;
    wsjtx_jt77code_pack77(code, message, &i3, &n3, c77);
    wsjtx_jt77code_unpack77(code, c77, 0, msgsent);
    msgsent[37] = '\0';
    if (ichk == 1)
        return;
    for (i = 0; i < 77; i++)
        msgbits[i] = (int8_t)(c77[i] == '1');
    msk_encode128(f, msgbits, codeword);
    for (i = 0; i < 8; i++)
        bitseq[i] = msk_s8[i];
    for (i = 0; i < 48; i++)
        bitseq[8 + i] = codeword[i];
    for (i = 0; i < 8; i++)
        bitseq[56 + i] = msk_s8[i];
    for (i = 0; i < 80; i++)
        bitseq[64 + i] = codeword[48 + i];
    for (i = 0; i < 144; i++)
        bitseq[i] = (int8_t)(2 * bitseq[i] - 1);
    for (i = 0; i < 72; i++) {
        itone[2 * i] =
            (bitseq[2 * i + 1] * bitseq[2 * i] + 1) / 2;
        itone[2 * i + 1] = -(bitseq[2 * i + 1] *
            bitseq[(2 * i + 2) % 144] - 1) / 2;
    }
    for (i = 0; i < 144; i++)
        itone[i] = -itone[i] + 1;
}
