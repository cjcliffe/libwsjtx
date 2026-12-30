// Copyright (c) Charles J. Cliffe
// SPDX-License-Identifier: GPL-2.0+
#include "wsjtx/js8tx.h"
#include "wsjtx/js8code.h"

#include <limits.h>
#include <math.h>
#include <string.h>

#define JS8TX_TAU (2.0 * 3.14159265358979323846)
#define JS8TX_CRC_POLY 0xC06u
#define JS8TX_CRC_XOR 42

static const char wire_alpha[] =
    "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz-+";

/* Generator rows in the live order, as harvested
 * upstream from ldpc_174_87_params. */
static const char *const gen_rows[87] = {
    "23bba830e23b6b6f50982e", "1f8e55da218c5df3309052",
    "ca7b3217cd92bd59a5ae20", "56f78313537d0f4382964e",
    "6be396b5e2e819e373340c", "293548a138858328af4210",
    "cb6c6afcdc28bb3f7c6e86", "3f2a86f5c5bd225c961150",
    "849dd2d63673481860f62c", "56cdaec6e7ae14b43feeee",
    "04ef5cfa3766ba778f45a4", "c525ae4bd4f627320a3974",
    "41fd9520b2e4abeb2f989c", "7fb36c24085a34d8c1dbc4",
    "40fc3e44bb7d2bb2756e44", "d38ab0a1d2e52a8ec3bc76",
    "3d0f929ef3949bd84d4734", "45d3814f504064f80549ae",
    "f14dbf263825d0bd04b05e", "db714f8f64e8ac7af1a76e",
    "8d0274de71e7c1a8055eb0", "51f81573dd4049b082de14",
    "d8f937f31822e57c562370", "b6537f417e61d1a7085336",
    "ecbd7c73b9cd34c3720c8a", "3d188ea477f6fa41317a4e",
    "1ac4672b549cd6dba79bcc", "a377253773ea678367c3f6",
    "0dbd816fba1543f721dc72", "ca4186dd44c3121565cf5c",
    "29c29dba9c545e267762fe", "1616d78018d0b4745ca0f2",
    "fe37802941d66dde02b99c", "a9fa8e50bcb032c85e3304",
    "83f640f1a48a8ebc0443ea", "3776af54ccfbae916afde6",
    "a8fc906976c35669e79ce0", "f08a91fb2e1f78290619a8",
    "cc9da55fe046d0cb3a770c", "d36d662a69ae24b74dcbd8",
    "40907b01280f03c0323946", "d037db825175d851f3af00",
    "1bf1490607c54032660ede", "0af7723161ec223080be86",
    "eca9afa0f6b01d92305edc", "7a8dec79a51e8ac5388022",
    "9059dfa2bb20ef7ef73ad4", "6abb212d9739dfc02580f2",
    "f6ad4824b87c80ebfce466", "d747bfc5fd65ef70fbd9bc",
    "612f63acc025b6ab476f7c", "05209a0abb530b9e7e34b0",
    "45b7ab6242b77474d9f11a", "6c280d2a0523d9c4bc5946",
    "f1627701a2d692fd9449e6", "8d9071b7e7a6a2eed6965e",
    "bf4f56e073271f6ab4bf80", "c0fc3ec4fb7d2bb2756644",
    "57da6d13cb96a7689b2790", "a9fa2eefa6f8796a355772",
    "164cc861bdd803c547f2ac", "cc6de59755420925f90ed2",
    "a0c0033a52ab6299802fd2", "b274db8abd3c6f396ea356",
    "97d4169cb33e7435718d90", "81cfc6f18c35b1e1f17114",
    "481a2a0df8a23583f82d6c", "081c29a10d468ccdbcecb6",
    "2c4142bf42b01e71076acc", "a6573f3dc8b16c9d19f746",
    "c87af9a5d5206abca532a8", "012dee2198eba82b19a1da",
    "b1ca4ea2e3d173bad4379c", "b33ec97be83ce413f9acc8",
    "5b0f7742bca86b8012609a", "37d8e0af9258b9e8c5f9b2",
    "35ad3fb0faeb5f1b0c30dc", "6114e08483043fd3f38a8a",
    "cd921fdf59e882683763f6", "95e45ecd0135aca9d6e6ae",
    "2e547dd7a05f6597aac516", "14cd0f642fc0c5fe3a65ca",
    "3a0a1dfd7eee29c2e827e0", "c8b5dffc335095dcdcaf2a",
    "3dd01a59d86310743ec752", "8abdb889efbe39a510a118",
    "3f231f212055371cf3e2a2"
};

static const int costas_orig[3][7] = {
    { 4, 2, 5, 6, 1, 3, 0 },
    { 4, 2, 5, 6, 1, 3, 0 },
    { 4, 2, 5, 6, 1, 3, 0 }
};

static const int costas_mod[3][7] = {
    { 0, 6, 2, 3, 5, 4, 1 },
    { 1, 5, 0, 2, 3, 6, 4 },
    { 2, 5, 0, 6, 4, 1, 3 }
};

static int alpha_index(char c)
{
    const char *p = strchr(wire_alpha, c);

    return p == NULL ? -1 : (int)(p - wire_alpha);
}

/* Raw CRC-12 remainder over the 11 input bytes, bits
 * shifted in at the bottom like upstream
 * boost::augmented_crc, which appends no zero bits. */
static int crc12_rem(const unsigned char *data)
{
    unsigned rem = 0;
    int i, b;

    for (i = 0; i < 11; i++) {
        for (b = 7; b >= 0; b--) {
            unsigned bit = ((unsigned)data[i] >> b) & 1u;
            unsigned out = (rem >> 11) & 1u;

            rem = ((rem << 1) | bit) & 0xFFFu;
            if (out)
                rem ^= JS8TX_CRC_POLY;
        }
    }
    return (int)rem;
}

static int hex_val(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    return c - 'a' + 10;
}

int wsjtx_js8tx_encode(const char frame[12], int i3,
    int submode, int tones[79])
{
    unsigned char bytes[11] = { 0 };
    int msgbits[87];
    int i, j;
    int crc;
    const int (*costas)[7];

    if (submode != 0 && submode != 1 && submode != 2 &&
        submode != 4 && submode != 8)
        return -1;
    for (i = 0; i < 12; i += 4) {
        unsigned words = 0;

        for (j = 0; j < 4; j++) {
            int v = alpha_index(frame[i + j]);

            if (v < 0)
                return -1;
            words |= (unsigned)v << (18 - 6 * j);
        }
        bytes[i / 4 * 3] = (unsigned char)(words >> 16);
        bytes[i / 4 * 3 + 1] = (unsigned char)(words >> 8);
        bytes[i / 4 * 3 + 2] = (unsigned char)words;
    }
    bytes[9] = (unsigned char)((i3 & 7) << 5);
    crc = crc12_rem(bytes) ^ JS8TX_CRC_XOR;
    bytes[9] |= (unsigned char)((crc >> 7) & 0x1F);
    bytes[10] = (unsigned char)((crc & 0x7F) << 1);
    for (i = 0; i < 87; i++)
        msgbits[i] = (bytes[i / 8] >> (7 - i % 8)) & 1;
    costas = submode == 0 ? costas_orig : costas_mod;
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 7; j++)
            tones[i * 36 + j] = costas[i][j];
    }
    for (i = 0; i < 87; i++) {
        int parity = 0;

        for (j = 0; j < 87; j++) {
            int nib = hex_val(gen_rows[i][j / 4]);

            if ((nib >> (3 - j % 4)) & 1)
                parity ^= msgbits[j];
        }
        if (i % 3 == 0) {
            tones[7 + i / 3] = parity << 2;
            tones[43 + i / 3] = msgbits[i] << 2;
        } else if (i % 3 == 1) {
            tones[7 + i / 3] |= parity << 1;
            tones[43 + i / 3] |= msgbits[i] << 1;
        } else {
            tones[7 + i / 3] |= parity;
            tones[43 + i / 3] |= msgbits[i];
        }
    }
    return 0;
}

int wsjtx_js8tx_nsamples(int submode)
{
    wsjtx_js8sub_t sub;

    if (!wsjtx_js8_submode(submode, &sub))
        return 0;
    return 79 * 4 * sub.nsps;
}

int wsjtx_js8tx_modulate(int submode, const int tones[79],
    double freq, int16_t *out, size_t cap)
{
    wsjtx_js8sub_t sub;
    double spacing, dphi = 0.0, phi = 0.0, amp;
    unsigned i0, isym0 = UINT_MAX;
    size_t n, i;

    if (!wsjtx_js8_submode(submode, &sub))
        return -1;
    n = (size_t)79 * 4 * (size_t)sub.nsps;
    if (cap < n)
        return -1;
    spacing = 12000.0 / (double)sub.nsps;
    i0 = (unsigned)((79 - 0.017) * 4.0 * (double)sub.nsps);
    amp = 32767.0;
    for (i = 0; i < n; i++) {
        unsigned isym =
            (unsigned)((double)i / (4.0 * (double)sub.nsps));

        if (isym != isym0) {
            dphi = JS8TX_TAU *
                (freq + (double)tones[isym] * spacing) /
                48000.0;
            isym0 = isym;
        }
        phi += dphi;
        if (phi > JS8TX_TAU)
            phi -= JS8TX_TAU;
        if (i > i0)
            amp *= 0.98;
        out[i] = (int16_t)lround(amp * sin(phi));
    }
    return 0;
}
