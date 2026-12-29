/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdlib.h>
#include <wsjtx/js8code.h>

/* Message layer ported from js8call v2.3.1 lib/js8/genjs8.f90,
 * lib/ft8/encode174.f90, lib/ft8/extractmessage174.f90,
 * lib/ft8/chkcrc12a.f90, and lib/js8/js8*_params.f90, with the
 * (174,87) generator and column order embedded below. */

#define JS8_N 174
#define JS8_K 87
#define JS8_M (JS8_N - JS8_K)
#define JS8_NSYM 79
#define JS8_NDATA 58
#define JS8_NMSG 12
#define JS8_CRC_POLY 0xC06
#define JS8_CRC_XOR 42

static const char *js8_gen_hex[JS8_M] = {
    "23bba830e23b6b6f50982e",
    "1f8e55da218c5df3309052",
    "ca7b3217cd92bd59a5ae20",
    "56f78313537d0f4382964e",
    "29c29dba9c545e267762fe",
    "6be396b5e2e819e373340c",
    "293548a138858328af4210",
    "cb6c6afcdc28bb3f7c6e86",
    "3f2a86f5c5bd225c961150",
    "849dd2d63673481860f62c",
    "56cdaec6e7ae14b43feeee",
    "04ef5cfa3766ba778f45a4",
    "c525ae4bd4f627320a3974",
    "fe37802941d66dde02b99c",
    "41fd9520b2e4abeb2f989c",
    "40907b01280f03c0323946",
    "7fb36c24085a34d8c1dbc4",
    "40fc3e44bb7d2bb2756e44",
    "d38ab0a1d2e52a8ec3bc76",
    "3d0f929ef3949bd84d4734",
    "45d3814f504064f80549ae",
    "f14dbf263825d0bd04b05e",
    "f08a91fb2e1f78290619a8",
    "7a8dec79a51e8ac5388022",
    "ca4186dd44c3121565cf5c",
    "db714f8f64e8ac7af1a76e",
    "8d0274de71e7c1a8055eb0",
    "51f81573dd4049b082de14",
    "d037db825175d851f3af00",
    "d8f937f31822e57c562370",
    "1bf1490607c54032660ede",
    "1616d78018d0b4745ca0f2",
    "a9fa8e50bcb032c85e3304",
    "83f640f1a48a8ebc0443ea",
    "eca9afa0f6b01d92305edc",
    "3776af54ccfbae916afde6",
    "6abb212d9739dfc02580f2",
    "05209a0abb530b9e7e34b0",
    "612f63acc025b6ab476f7c",
    "0af7723161ec223080be86",
    "a8fc906976c35669e79ce0",
    "45b7ab6242b77474d9f11a",
    "b274db8abd3c6f396ea356",
    "9059dfa2bb20ef7ef73ad4",
    "3d188ea477f6fa41317a4e",
    "8d9071b7e7a6a2eed6965e",
    "a377253773ea678367c3f6",
    "ecbd7c73b9cd34c3720c8a",
    "b6537f417e61d1a7085336",
    "6c280d2a0523d9c4bc5946",
    "d36d662a69ae24b74dcbd8",
    "d747bfc5fd65ef70fbd9bc",
    "a9fa2eefa6f8796a355772",
    "cc9da55fe046d0cb3a770c",
    "f6ad4824b87c80ebfce466",
    "cc6de59755420925f90ed2",
    "164cc861bdd803c547f2ac",
    "c0fc3ec4fb7d2bb2756644",
    "0dbd816fba1543f721dc72",
    "a0c0033a52ab6299802fd2",
    "bf4f56e073271f6ab4bf80",
    "57da6d13cb96a7689b2790",
    "81cfc6f18c35b1e1f17114",
    "481a2a0df8a23583f82d6c",
    "1ac4672b549cd6dba79bcc",
    "c87af9a5d5206abca532a8",
    "97d4169cb33e7435718d90",
    "a6573f3dc8b16c9d19f746",
    "2c4142bf42b01e71076acc",
    "081c29a10d468ccdbcecb6",
    "5b0f7742bca86b8012609a",
    "012dee2198eba82b19a1da",
    "f1627701a2d692fd9449e6",
    "35ad3fb0faeb5f1b0c30dc",
    "b1ca4ea2e3d173bad4379c",
    "37d8e0af9258b9e8c5f9b2",
    "cd921fdf59e882683763f6",
    "6114e08483043fd3f38a8a",
    "2e547dd7a05f6597aac516",
    "95e45ecd0135aca9d6e6ae",
    "b33ec97be83ce413f9acc8",
    "c8b5dffc335095dcdcaf2a",
    "3dd01a59d86310743ec752",
    "14cd0f642fc0c5fe3a65ca",
    "3a0a1dfd7eee29c2e827e0",
    "8abdb889efbe39a510a118",
    "3f231f212055371cf3e2a2",
};

static const int js8_colorder[JS8_N] = {
    0, 1, 2, 3, 30, 4, 5, 6, 7, 8, 9, 10,
    11, 32, 12, 40, 13, 14, 15, 16, 17, 18, 37, 45,
    29, 19, 20, 21, 41, 22, 42, 31, 33, 34, 44, 35,
    47, 51, 50, 43, 36, 52, 63, 46, 25, 55, 27, 24,
    23, 53, 39, 49, 59, 38, 48, 61, 60, 57, 28, 62,
    56, 58, 65, 66, 26, 70, 64, 69, 68, 67, 74, 71,
    54, 76, 72, 75, 78, 77, 80, 79, 73, 83, 84, 81,
    82, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95,
    96, 97, 98, 99, 100, 101, 102, 103, 104, 105, 106, 107,
    108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 118, 119,
    120, 121, 122, 123, 124, 125, 126, 127, 128, 129, 130, 131,
    132, 133, 134, 135, 136, 137, 138, 139, 140, 141, 142, 143,
    144, 145, 146, 147, 148, 149, 150, 151, 152, 153, 154, 155,
    156, 157, 158, 159, 160, 161, 162, 163, 164, 165, 166, 167,
    168, 169, 170, 171, 172, 173,
};

static const char js8_alphabet[] =
    "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz-+/?.";
static const int js8_costas_orig[3][7] = {
    { 4, 2, 5, 6, 1, 3, 0 },
    { 4, 2, 5, 6, 1, 3, 0 },
    { 4, 2, 5, 6, 1, 3, 0 },
};
static const int js8_costas_sym[3][7] = {
    { 0, 6, 2, 3, 5, 4, 1 },
    { 1, 5, 0, 2, 3, 6, 4 },
    { 2, 5, 0, 6, 4, 1, 3 },
};

struct wsjtx_js8code {
    unsigned char gen[JS8_M][JS8_K];
};

static int hexval(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return 0;
}

wsjtx_js8code_t *wsjtx_js8code_alloc(void)
{
    wsjtx_js8code_t *f =
        (wsjtx_js8code_t *)calloc(1, sizeof(*f));
    int i, j, jj;

    if (f == NULL)
        return NULL;
    for (i = 0; i < JS8_M; i++) {
        for (j = 0; j < 22; j++) {
            int v = hexval(js8_gen_hex[i][j]);
            int nb = j == 21 ? 3 : 4;

            for (jj = 0; jj < nb; jj++)
                f->gen[i][j * 4 + jj] =
                    (unsigned char)((v >> (3 - jj)) & 1);
        }
    }
    return f;
}

void wsjtx_js8code_free(wsjtx_js8code_t *f)
{
    free(f);
}

/* Bit-serial CRC-12 division, poly 0xC06, over 11 bytes plus the
 * 12 zero bits the upstream augmented CRC appends. */
static int crc12_rem(const unsigned char *data)
{
    unsigned rem = 0;
    int i, b;

    for (i = 0; i < 11; i++) {
        rem ^= (unsigned)data[i] << 4;
        for (b = 0; b < 8; b++) {
            if (rem & 0x800u)
                rem = ((rem << 1) ^ JS8_CRC_POLY) & 0xFFFu;
            else
                rem = (rem << 1) & 0xFFFu;
        }
    }
    for (b = 0; b < 12; b++) {
        if (rem & 0x800u)
            rem = ((rem << 1) ^ JS8_CRC_POLY) & 0xFFFu;
        else
            rem = (rem << 1) & 0xFFFu;
    }
    return (int)rem;
}

static int alpha_index(char c)
{
    int i;

    for (i = 0; js8_alphabet[i] != '\0'; i++) {
        if (js8_alphabet[i] == c)
            return i;
    }
    return -1;
}

/* Pack 12 characters plus i3bit into the 75 message bits; the
 * wire carries only values 0-63, so anything else reads as 0. */
static void pack75(const char msg[12], int i3bit, int bits[75])
{
    int i, b;

    for (i = 0; i < JS8_NMSG; i++) {
        int v = alpha_index(msg[i]);

        if (v < 0 || v > 63)
            v = 0;
        for (b = 0; b < 6; b++)
            bits[i * 6 + b] = (v >> (5 - b)) & 1;
    }
    i3bit &= 7;
    for (b = 0; b < 3; b++)
        bits[72 + b] = (i3bit >> (2 - b)) & 1;
}

/* Fold 75 message bits into the 11 CRC bytes: full bytes
 * MSB-first, i3bit in the top of byte 10, the rest zero. */
static void crc_bytes(const int bits[75], unsigned char data[11])
{
    int i;

    for (i = 0; i < 11; i++)
        data[i] = 0;
    for (i = 0; i < 75; i++) {
        if (bits[i])
            data[i / 8] |= (unsigned char)(0x80u >> (i % 8));
    }
}

int wsjtx_js8code_crc12(wsjtx_js8code_t *f, const char msg[12],
    int i3bit)
{
    int bits[75];
    unsigned char data[11];

    (void)f;
    pack75(msg, i3bit, bits);
    crc_bytes(bits, data);
    return crc12_rem(data) ^ JS8_CRC_XOR;
}

void wsjtx_js8code_encode_nocrc(wsjtx_js8code_t *f,
    const int message87[87], int codeword[174])
{
    int message[JS8_K];
    int itmp[JS8_N];
    int i, j;

    for (i = 0; i < JS8_K; i++)
        message[i] = message87[i] == 1;
    for (i = 0; i < JS8_M; i++) {
        int nsum = 0;

        for (j = 0; j < JS8_K; j++)
            nsum += message[j] * f->gen[i][j];
        itmp[i] = nsum & 1;
    }
    for (i = 0; i < JS8_K; i++)
        itmp[JS8_M + i] = message[i];
    for (i = 0; i < JS8_N; i++)
        codeword[js8_colorder[i]] = itmp[i];
}

void wsjtx_js8code_encode(wsjtx_js8code_t *f, const char msg[12],
    int icos, int i3bit, int tones[79], int codeword[174],
    int msgbits[87])
{
    int bits[75];
    int message[JS8_K];
    int cw[JS8_N];
    const int (*costas)[7];
    int crc, i, j, k;

    pack75(msg, i3bit, bits);
    crc = wsjtx_js8code_crc12(f, msg, i3bit);
    for (i = 0; i < 75; i++)
        message[i] = bits[i];
    for (i = 0; i < 12; i++)
        message[75 + i] = (crc >> (11 - i)) & 1;
    wsjtx_js8code_encode_nocrc(f, message, cw);
    if (codeword != NULL) {
        for (i = 0; i < JS8_N; i++)
            codeword[i] = cw[i];
    }
    if (msgbits != NULL) {
        for (i = 0; i < JS8_K; i++)
            msgbits[i] = message[i];
    }
    costas = icos == 1 ? js8_costas_orig : js8_costas_sym;
    for (i = 0; i < 7; i++) {
        tones[i] = costas[0][i];
        tones[36 + i] = costas[1][i];
        tones[72 + i] = costas[2][i];
    }
    k = 7;
    for (j = 1; j <= JS8_NDATA; j++) {
        int b0 = cw[3 * j - 3];
        int b1 = cw[3 * j - 2];
        int b2 = cw[3 * j - 1];

        if (j == 30)
            k += 7;
        tones[k++] = b0 * 4 + b1 * 2 + b2;
    }
}

int wsjtx_js8code_check(wsjtx_js8code_t *f,
    const int decoded87[87])
{
    int bits[75];
    unsigned char data[11];
    int ncrc = 0;
    int i;

    (void)f;
    for (i = 0; i < 75; i++)
        bits[i] = decoded87[i] == 1;
    for (i = 0; i < 12; i++)
        ncrc |= (decoded87[75 + i] == 1) << (11 - i);
    crc_bytes(bits, data);
    return ncrc == (crc12_rem(data) ^ JS8_CRC_XOR);
}

int wsjtx_js8code_unpack(wsjtx_js8code_t *f,
    const int decoded87[87], char msg[13])
{
    int i, b;

    if (!wsjtx_js8code_check(f, decoded87))
        return 0;
    for (i = 0; i < JS8_NMSG; i++) {
        int v = 0;

        for (b = 0; b < 6; b++)
            v |= (decoded87[i * 6 + b] == 1) << (5 - b);
        msg[i] = js8_alphabet[v];
    }
    msg[JS8_NMSG] = '\0';
    return 1;
}

int wsjtx_js8_submode(int nsubmode, wsjtx_js8sub_t *out)
{
    static const struct {
        int nsubmode;
        char id;
        int costas;
        int nsps;
        int ntxdur;
        int ndownsps;
        int ndd;
        int jz;
        double astart;
        double azfact;
    } table[] = {
        { 0, 'A', 1, 1920, 15, 32, 100, 62, 0.5, 0.64 },
        { 1, 'B', 2, 1200, 10, 20, 100, 144, 0.2, 0.8 },
        { 2, 'C', 2, 600, 6, 12, 120, 172, 0.1, 0.6 },
        { 4, 'E', 2, 3840, 28, 32, 90, 32, 0.5, 0.64 },
        { 8, 'I', 2, 384, 4, 12, 125, 250, 0.1, 0.64 },
    };
    unsigned i;

    for (i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
        if (table[i].nsubmode != nsubmode)
            continue;
        out->nsubmode = table[i].nsubmode;
        out->id = table[i].id;
        out->costas = table[i].costas;
        out->nsps = table[i].nsps;
        out->ntxdur = table[i].ntxdur;
        out->ndownsps = table[i].ndownsps;
        out->ndd = table[i].ndd;
        out->jz = table[i].jz;
        out->astart = table[i].astart;
        out->asyncmin = 1.5;
        out->az = 12000.0 / table[i].nsps * table[i].azfact;
        return 1;
    }
    return 0;
}

