// Copyright (c) Charles J. Cliffe
// SPDX-License-Identifier: GPL-2.0+
#include <wsjtx/js8frame.h>

static const char alpha41[] =
    "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ+-./?";
static const char alpha72[] =
    "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz-+/?.";

static int index_of(const char *alpha, char c)
{
    int i;

    for (i = 0; alpha[i] != 0; i++) {
        if (alpha[i] == c)
            return i;
    }
    return -1;
}

char wsjtx_js8f_pack5(uint8_t v)
{
    return alpha41[v % 32];
}

uint8_t wsjtx_js8f_unpack5(const char *s)
{
    if (s[0] == 0)
        return 255;
    return (uint8_t)index_of(alpha41, s[0]);
}

char wsjtx_js8f_pack6(uint8_t v)
{
    return alpha41[v % 41];
}

uint8_t wsjtx_js8f_unpack6(const char *s)
{
    if (s[0] == 0)
        return 255;
    return (uint8_t)index_of(alpha41, s[0]);
}

int wsjtx_js8f_pack16(uint16_t v, char *out, size_t cap)
{
    unsigned tmp;

    if (cap < 4)
        return -1;
    tmp = (unsigned)v / 1681;
    out[0] = alpha41[tmp];
    tmp = ((unsigned)v - tmp * 1681) / 41;
    out[1] = alpha41[tmp];
    out[2] = alpha41[(unsigned)v % 41];
    out[3] = 0;
    return 3;
}

uint16_t wsjtx_js8f_unpack16(const char *s)
{
    int a, b, c, unpacked;

    if (s[0] == 0 || s[1] == 0 || s[2] == 0)
        return 0;
    a = index_of(alpha41, s[0]);
    b = index_of(alpha41, s[1]);
    c = index_of(alpha41, s[2]);
    unpacked = 1681 * a + 41 * b + c;
    if (unpacked > 65535)
        return 0;
    return (uint16_t)(unpacked & 0xFFFF);
}

static size_t str_len(const char *s)
{
    size_t n = 0;

    while (s[n] != 0)
        n++;
    return n;
}

int wsjtx_js8f_pack32(uint32_t v, char *out, size_t cap)
{
    char a[4], b[4];
    int i;

    if (cap < 7)
        return -1;
    wsjtx_js8f_pack16((uint16_t)(v >> 16), a, sizeof(a));
    wsjtx_js8f_pack16((uint16_t)(v & 0xFFFF), b, sizeof(b));
    for (i = 0; i < 3; i++)
        out[i] = a[i];
    for (i = 0; i < 3; i++)
        out[3 + i] = b[i];
    out[6] = 0;
    return 6;
}

uint32_t wsjtx_js8f_unpack32(const char *s)
{
    size_t n = str_len(s);
    char left[4], right[4];
    size_t i;

    for (i = 0; i < 3 && i < n; i++)
        left[i] = s[i];
    left[i] = 0;
    for (i = 0; i < 3 && i < n; i++)
        right[i] = s[n > 3 ? n - 3 + i : i];
    right[i] = 0;
    return ((uint32_t)wsjtx_js8f_unpack16(left) << 16) |
        wsjtx_js8f_unpack16(right);
}

int wsjtx_js8f_pack64(uint64_t v, char *out, size_t cap)
{
    char a[7], b[7];
    int i;

    if (cap < 13)
        return -1;
    wsjtx_js8f_pack32((uint32_t)(v >> 32), a, sizeof(a));
    wsjtx_js8f_pack32((uint32_t)(v & 0xFFFFFFFF), b,
        sizeof(b));
    for (i = 0; i < 6; i++)
        out[i] = a[i];
    for (i = 0; i < 6; i++)
        out[6 + i] = b[i];
    out[12] = 0;
    return 12;
}

uint64_t wsjtx_js8f_unpack64(const char *s)
{
    size_t n = str_len(s);
    char left[7], right[7];
    size_t i;

    for (i = 0; i < 6 && i < n; i++)
        left[i] = s[i];
    left[i] = 0;
    for (i = 0; i < 6 && i < n; i++)
        right[i] = s[n > 6 ? n - 6 + i : i];
    right[i] = 0;
    return ((uint64_t)wsjtx_js8f_unpack32(left) << 32) |
        wsjtx_js8f_unpack32(right);
}

int wsjtx_js8f_pack72(uint64_t v, uint8_t rem, char *out,
    size_t cap)
{
    uint8_t rem_high, rem_low;
    int i;

    if (cap < 13)
        return -1;
    rem_high = (uint8_t)(((v & 0xF) << 2) | (rem >> 6));
    rem_low = (uint8_t)(rem & 0x3F);
    v >>= 4;
    out[11] = alpha72[rem_low];
    out[10] = alpha72[rem_high];
    for (i = 0; i < 10; i++) {
        out[9 - i] = alpha72[v & 0x3F];
        v >>= 6;
    }
    out[12] = 0;
    return 12;
}

uint64_t wsjtx_js8f_unpack72(const char *s, uint8_t *rem)
{
    uint64_t value = 0;
    uint8_t rem_high, rem_low;
    int i;

    if (str_len(s) < 12) {
        *rem = 0;
        return 0;
    }
    /* Qt6 widens the index to 64 bits before shifting. */
    for (i = 0; i < 10; i++) {
        uint64_t t = (uint64_t)(int64_t)index_of(alpha72,
            s[i]);

        value |= t << (58 - 6 * i);
    }
    rem_high = (uint8_t)index_of(alpha72, s[10]);
    rem_low = (uint8_t)index_of(alpha72, s[11]);
    value |= (uint64_t)(rem_high >> 2);
    *rem = (uint8_t)(((rem_high & 3) << 6) | rem_low);
    return value;
}

/* CRC-16/KERMIT: poly 0x1021 reflected, init 0. */
static uint16_t crc_kermit(const unsigned char *p, size_t n)
{
    uint16_t crc = 0;
    size_t i;
    int b;

    for (i = 0; i < n; i++) {
        crc ^= p[i];
        for (b = 0; b < 8; b++) {
            if (crc & 1)
                crc = (uint16_t)((crc >> 1) ^ 0x8408);
            else
                crc >>= 1;
        }
    }
    return crc;
}

/* CRC-32/BZIP2: poly 0x04C11DB7, init all ones, no
 * reflection, xor-out all ones. */
static uint32_t crc_bzip2(const unsigned char *p, size_t n)
{
    uint32_t crc = 0xFFFFFFFFU;
    size_t i;
    int b;

    for (i = 0; i < n; i++) {
        crc ^= (uint32_t)p[i] << 24;
        for (b = 0; b < 8; b++) {
            if (crc & 0x80000000U)
                crc = (crc << 1) ^ 0x04C11DB7U;
            else
                crc <<= 1;
        }
    }
    return crc ^ 0xFFFFFFFFU;
}

static const char alphanum[] =
    "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ /@";

uint32_t wsjtx_js8f_pack_an22(const char *s, int is_flag)
{
    char word[5];
    size_t n = 0, i;
    uint32_t packed;

    for (i = 0; s[i] != 0; i++) {
        char c = s[i];

        if (n < 4 &&
            ((c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '/' ||
            c == ' '))
            word[n++] = c;
    }
    while (n < 4)
        word[n++] = ' ';
    packed = 0;
    for (i = 0; i < 4; i++)
        packed = packed * 38 +
            (uint32_t)index_of(alphanum, word[i]);
    return (packed << 1) | (is_flag ? 1U : 0U);
}

int wsjtx_js8f_unpack_an22(uint32_t v, int *is_flag,
    char *out, size_t cap)
{
    char word[5];
    int i;

    if (cap < 5)
        return -1;
    *is_flag = (v & 1) != 0;
    v >>= 1;
    for (i = 3; i >= 0; i--) {
        word[i] = alphanum[v % 38];
        v /= 38;
    }
    word[4] = 0;
    for (i = 0; i < 5; i++)
        out[i] = word[i];
    return 4;
}

uint64_t wsjtx_js8f_pack_an50(const char *s)
{
    char word[16];
    size_t n = 0, i;
    uint64_t packed;

    for (i = 0; s[i] != 0; i++) {
        char c = s[i];

        if (n < 11 &&
            ((c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '/' ||
            c == ' ' || c == '@'))
            word[n++] = c;
    }
    if (n > 3 && word[3] != '/') {
        for (i = n; i > 3; i--)
            word[i] = word[i - 1];
        word[3] = ' ';
        n++;
    }
    if (n > 7 && word[7] != '/') {
        for (i = n; i > 7; i--)
            word[i] = word[i - 1];
        word[7] = ' ';
        n++;
    }
    while (n < 11)
        word[n++] = ' ';
    packed = 0;
    packed += (uint64_t)38 * 38 * 38 * 2 * 38 * 38 * 38 *
        2 * 38 * 38 * (uint64_t)index_of(alphanum, word[0]);
    packed += (uint64_t)38 * 38 * 38 * 2 * 38 * 38 * 38 *
        2 * 38 * (uint64_t)index_of(alphanum, word[1]);
    packed += (uint64_t)38 * 38 * 2 * 38 * 38 * 38 * 2 *
        38 * (uint64_t)index_of(alphanum, word[2]);
    packed += (uint64_t)(word[3] == '/') * 38 * 38 *
        38 * 2 * 38 * 38 * 38;
    packed += (uint64_t)38 * 38 * 2 * 38 * 38 * 38 *
        (uint64_t)index_of(alphanum, word[4]);
    packed += (uint64_t)38 * 2 * 38 * 38 * 38 *
        (uint64_t)index_of(alphanum, word[5]);
    packed += (uint64_t)2 * 38 * 38 * 38 *
        (uint64_t)index_of(alphanum, word[6]);
    packed += (uint64_t)(word[7] == '/') * 38 * 38 * 38;
    packed += (uint64_t)38 * 38 *
        (uint64_t)index_of(alphanum, word[8]);
    packed += (uint64_t)38 *
        (uint64_t)index_of(alphanum, word[9]);
    packed += (uint64_t)index_of(alphanum, word[10]);
    return packed;
}

int wsjtx_js8f_unpack_an50(uint64_t v, char *out,
    size_t cap)
{
    char word[12];
    size_t o = 0, i;
    uint64_t tmp;

    if (cap < 12)
        return -1;
    tmp = v % 38;
    v /= 38;
    word[10] = alphanum[tmp];
    tmp = v % 38;
    v /= 38;
    word[9] = alphanum[tmp];
    tmp = v % 38;
    v /= 38;
    word[8] = alphanum[tmp];
    tmp = v % 2;
    v /= 2;
    word[7] = tmp > 0 ? '/' : ' ';
    tmp = v % 38;
    v /= 38;
    word[6] = alphanum[tmp];
    tmp = v % 38;
    v /= 38;
    word[5] = alphanum[tmp];
    tmp = v % 38;
    v /= 38;
    word[4] = alphanum[tmp];
    tmp = v % 2;
    v /= 2;
    word[3] = tmp > 0 ? '/' : ' ';
    tmp = v % 38;
    v /= 38;
    word[2] = alphanum[tmp];
    tmp = v % 38;
    v /= 38;
    word[1] = alphanum[tmp];
    tmp = v % 39;
    word[0] = alphanum[tmp];
    for (i = 0; i < 11; i++) {
        if (word[i] != ' ')
            out[o++] = word[i];
    }
    out[o] = 0;
    return (int)o;
}

static const char *const basecalls[] = {
    "<....>", "@ALLCALL", "@JS8NET", "@DX/NA", "@DX/SA",
    "@DX/EU", "@DX/AS", "@DX/AF", "@DX/OC", "@DX/AN",
    "@REGION/1", "@REGION/2", "@REGION/3", "@GROUP/0",
    "@GROUP/1", "@GROUP/2", "@GROUP/3", "@GROUP/4",
    "@GROUP/5", "@GROUP/6", "@GROUP/7", "@GROUP/8",
    "@GROUP/9", "@COMMAND", "@CONTROL", "@NET", "@NTS",
    "@RESERVE/0", "@RESERVE/1", "@RESERVE/2", "@RESERVE/3",
    "@RESERVE/4", "@APRSIS", "@RAGCHEW", "@JS8", "@EMCOMM",
    "@ARES", "@MARS", "@AMRRON", "@RACES", "@RAYNET",
    "@RADAR", "@SKYWARN", "@CQ", "@HB", "@QSO",
    "@QSOPARTY", "@CONTEST", "@FIELDDAY", "@SOTA", "@IOTA",
    "@POTA", "@QRP", "@QRO",
};
#define NBASECALLS \
    (int)(sizeof(basecalls) / sizeof(basecalls[0]))
#define NBASECALL 262177560U

static int str_eq(const char *a, const char *b)
{
    size_t i = 0;

    for (;;) {
        if (a[i] != b[i])
            return 0;
        if (a[i] == 0)
            return 1;
        i++;
    }
}

static int basecall_id(const char *s)
{
    int i;

    for (i = 0; i < NBASECALLS; i++) {
        if (str_eq(basecalls[i], s))
            return i;
    }
    return -1;
}

static int pack_class_ok(const char *w)
{
    return (w[0] == ' ' || (w[0] >= '0' && w[0] <= '9') ||
            (w[0] >= 'A' && w[0] <= 'Z')) &&
        ((w[1] >= '0' && w[1] <= '9') ||
            (w[1] >= 'A' && w[1] <= 'Z')) &&
        (w[2] >= '0' && w[2] <= '9') &&
        (w[3] == ' ' || (w[3] >= 'A' && w[3] <= 'Z')) &&
        (w[4] == ' ' || (w[4] >= 'A' && w[4] <= 'Z')) &&
        (w[5] == ' ' || (w[5] >= 'A' && w[5] <= 'Z'));
}

uint32_t wsjtx_js8f_pack_call(const char *s, int *portable)
{
    char call[16];
    size_t n = 0, i, slen;
    char matched[7] = { 0 };
    int have = 0, id;
    uint32_t packed;

    while (*s == ' ' || *s == '\t' || *s == '\n' ||
        *s == '\v' || *s == '\f' || *s == '\r')
        s++;
    for (i = 0; s[i] != 0 && n < sizeof(call) - 1; i++) {
        char c = s[i];

        call[n++] = (c >= 'a' && c <= 'z') ?
            (char)(c - 'a' + 'A') : c;
    }
    call[n] = 0;
    while (n > 0) {
        char c = call[n - 1];

        if (c != ' ' && c != '\t' && c != '\n' &&
            c != '\v' && c != '\f' && c != '\r')
            break;
        call[--n] = 0;
    }
    slen = n;
    id = basecall_id(call);
    if (id >= 0)
        return NBASECALL + (uint32_t)id + 1;
    if (slen > 2 && call[slen - 2] == '/' &&
        call[slen - 1] == 'P') {
        call[slen - 2] = 0;
        slen -= 2;
        *portable = 1;
    }
    if (slen >= 4 && call[0] == '3' && call[1] == 'D' &&
        call[2] == 'A' && call[3] == '0') {
        for (i = 2; i < slen; i++)
            call[i] = call[i + 1];
        slen--;
    }
    if (slen >= 3 && call[0] == '3' && call[1] == 'X' &&
        call[2] >= 'A' && call[2] <= 'Z') {
        for (i = slen; i > 1; i--)
            call[i] = call[i - 1];
        call[1] = 'Q';
        slen++;
    }
    if (slen < 2 || slen > 6)
        return 0;
    {
        char perms[3][8];
        int nperms = 1, p;

        for (i = 0; i <= slen; i++)
            perms[0][i] = call[i];
        if (slen == 2) {
            perms[1][0] = ' ';
            for (i = 0; i <= slen; i++)
                perms[1][1 + i] = call[i];
            while (str_len(perms[1]) < 6) {
                size_t m = str_len(perms[1]);

                perms[1][m] = ' ';
                perms[1][m + 1] = 0;
            }
            nperms = 2;
        } else if (slen == 3 || slen == 4) {
            perms[1][0] = ' ';
            for (i = 0; i <= slen; i++)
                perms[1][1 + i] = call[i];
            while (str_len(perms[1]) < 6) {
                size_t m = str_len(perms[1]);

                perms[1][m] = ' ';
                perms[1][m + 1] = 0;
            }
            for (i = 0; i <= slen; i++)
                perms[2][i] = call[i];
            while (str_len(perms[2]) < 6) {
                size_t m = str_len(perms[2]);

                perms[2][m] = ' ';
                perms[2][m + 1] = 0;
            }
            nperms = 3;
        } else if (slen == 5) {
            perms[1][0] = ' ';
            for (i = 0; i <= slen; i++)
                perms[1][1 + i] = call[i];
            perms[1][6] = 0;
            for (i = 0; i <= slen; i++)
                perms[2][i] = call[i];
            perms[2][5] = ' ';
            perms[2][6] = 0;
            nperms = 3;
        }
        for (p = 0; p < nperms; p++) {
            if (str_len(perms[p]) >= 6 &&
                pack_class_ok(perms[p])) {
                for (i = 0; i < 6; i++)
                    matched[i] = perms[p][i];
                matched[6] = 0;
                have = 1;
            }
        }
    }
    if (!have)
        return 0;
    packed = (uint32_t)index_of(alphanum, matched[0]);
    packed = packed * 36 +
        (uint32_t)index_of(alphanum, matched[1]);
    packed = packed * 10 +
        (uint32_t)index_of(alphanum, matched[2]);
    packed = packed * 27 +
        (uint32_t)index_of(alphanum, matched[3]) - 10;
    packed = packed * 27 +
        (uint32_t)index_of(alphanum, matched[4]) - 10;
    packed = packed * 27 +
        (uint32_t)index_of(alphanum, matched[5]) - 10;
    return packed;
}

int wsjtx_js8f_unpack_call(uint32_t v, int portable,
    char *out, size_t cap)
{
    char word[12] = { 0 };
    size_t o = 0, i;
    uint32_t tmp;
    int b;

    for (b = 0; b < NBASECALLS; b++) {
        if (NBASECALL + (uint32_t)b + 1 == v) {
            size_t n = str_len(basecalls[b]);

            if (cap < n + 1)
                return -1;
            for (i = 0; i <= n; i++)
                out[i] = basecalls[b][i];
            return (int)n;
        }
    }
    if (cap < 12)
        return -1;
    tmp = v % 27 + 10;
    word[5] = alphanum[tmp];
    v /= 27;
    tmp = v % 27 + 10;
    word[4] = alphanum[tmp];
    v /= 27;
    tmp = v % 27 + 10;
    word[3] = alphanum[tmp];
    v /= 27;
    tmp = v % 10;
    word[2] = alphanum[tmp];
    v /= 10;
    tmp = v % 36;
    word[1] = alphanum[tmp];
    v /= 36;
    word[0] = v > 37 ? '?' : alphanum[v];
    word[6] = 0;
    if (word[0] == '3' && word[1] == 'D' &&
        word[2] == '0') {
        word[6] = word[5];
        word[5] = word[4];
        word[4] = word[3];
        word[3] = '0';
        word[2] = 'A';
        word[7] = 0;
    }
    if (word[0] == 'Q' && word[1] >= 'A' &&
        word[1] <= 'Z') {
        word[0] = '3';
        word[1] = 'X';
    }
    {
        size_t n = str_len(word), a = 0, e = n;

        while (a < e && word[a] == ' ')
            a++;
        while (e > a && word[e - 1] == ' ')
            e--;
        for (i = a; i < e; i++)
            out[o++] = word[i];
    }
    if (portable) {
        out[o++] = '/';
        out[o++] = 'P';
    }
    out[o] = 0;
    return (int)o;
}

int wsjtx_js8f_is_basecall(const uint16_t *in, size_t n)
{
    int i;

    for (i = 0; i < NBASECALLS; i++) {
        size_t k;

        for (k = 0; k < n; k++) {
            if (basecalls[i][k] == 0 ||
                (uint16_t)(unsigned char)basecalls[i][k] !=
                in[k])
                break;
        }
        if (k == n && basecalls[i][k] == 0)
            return 1;
    }
    return 0;
}

uint16_t wsjtx_js8f_pack_grid(const char *s)
{
    char grid[8];
    size_t n = 0, i;
    float dlong, dlat;
    int ilong, ilat;

    while (*s == ' ' || *s == '\t' || *s == '\n' ||
        *s == '\v' || *s == '\f' || *s == '\r')
        s++;
    for (i = 0; s[i] != 0 && n < sizeof(grid) - 1; i++)
        grid[n++] = s[i];
    grid[n] = 0;
    while (n > 0) {
        char c = grid[n - 1];

        if (c != ' ' && c != '\t' && c != '\n' &&
            c != '\v' && c != '\f' && c != '\r')
            break;
        grid[--n] = 0;
    }
    if (n < 4)
        return (1 << 15) - 1;
    grid[4] = 0;
    wsjtx_js8f_grid2deg(grid, &dlong, &dlat);
    ilong = (int)dlong;
    ilat = (int)(dlat + 90.0f);
    return (uint16_t)(((ilong + 180) / 2) * 180 + ilat);
}

int wsjtx_js8f_unpack_grid(uint16_t v, char *out,
    size_t cap)
{
    float dlong, dlat;
    char full[7];
    int i;

    if (cap < 5)
        return -1;
    if (v > 32400) {
        out[0] = 0;
        return 0;
    }
    dlat = (float)(v % 180 - 90);
    dlong = (float)(v / 180 * 2 - 180 + 2);
    wsjtx_js8f_deg2grid(dlong, dlat, full, sizeof(full));
    for (i = 0; i < 4; i++)
        out[i] = full[i];
    out[4] = 0;
    return 4;
}

int wsjtx_js8f_deg2grid(float dlong, float dlat, char *out,
    size_t cap)
{
    int nlong, nlat, n1, n2, n3;

    if (cap < 7)
        return -1;
    if (dlong > 180.0f)
        dlong -= 360.0f;
    if (dlong < -180.0f)
        dlong += 360.0f;
    nlong = (int)(60.0 * (180.0 - (double)dlong) / 5);
    nlat = (int)(60.0 * ((double)dlat + 90.0) / 2.5);
    n1 = nlong / 240;
    out[0] = (char)('A' + n1);
    n2 = (nlong - 240 * n1) / 24;
    out[2] = (char)('0' + n2);
    n3 = (nlong - 240 * n1) - 24 * n2;
    out[4] = (char)('a' + n3);
    n1 = nlat / 240;
    out[1] = (char)('A' + n1);
    n2 = (nlat - 240 * n1) / 24;
    out[3] = (char)('0' + n2);
    n3 = (nlat - 240 * n1) - 24 * n2;
    out[5] = (char)('a' + n3);
    out[6] = 0;
    return 6;
}

void wsjtx_js8f_grid2deg(const char *s, float *dlong,
    float *dlat)
{
    char g[8];
    size_t n = 0, i;
    int nlong, nlat;
    float xminlong, xminlat;

    n = str_len(s);
    if (n < 4) {
        *dlong = 0.0f;
        *dlat = 0.0f;
        return;
    }
    for (i = 0; i < 4; i++)
        g[i] = s[i];
    if (n < 6) {
        g[4] = 'm';
        g[5] = 'm';
    } else {
        g[4] = s[n - 2];
        g[5] = s[n - 1];
    }
    g[6] = 0;
    for (i = 0; i < 4; i++) {
        if (g[i] >= 'a' && g[i] <= 'z')
            g[i] = (char)(g[i] - 'a' + 'A');
    }
    for (i = 4; i < 6; i++) {
        if (g[i] >= 'A' && g[i] <= 'Z')
            g[i] = (char)(g[i] - 'A' + 'a');
    }
    nlong = 180 - 20 * (g[0] - 'A');
    nlong -= 2 * (g[2] - '0');
    xminlong = (float)(5 * ((g[4] - 'a') + 0.5));
    *dlong = (float)(nlong - xminlong / 60.0);
    nlat = -90 + 10 * (g[1] - 'A') + g[3] - '0';
    xminlat = (float)(2.5 * ((g[5] - 'a') + 0.5));
    *dlat = (float)(nlat + xminlat / 60.0);
}

static int is_ws(char c)
{
    return c == ' ' || c == '\t' || c == '\n' ||
        c == '\v' || c == '\f' || c == '\r';
}

uint8_t wsjtx_js8f_pack_num(const char *s, int *ok)
{
    long long val = 0, lim;
    int neg = 0, digits = 0;

    *ok = 0;
    if (s[0] == 0)
        return 0;
    while (is_ws(*s))
        s++;
    if (*s == '+' || *s == '-') {
        neg = *s == '-';
        s++;
    }
    lim = neg ? 2147483648LL : 2147483647LL;
    while (*s >= '0' && *s <= '9') {
        int d = *s - '0';

        digits = 1;
        if (val > (lim - d) / 10)
            return 31;
        val = val * 10 + d;
        s++;
    }
    if (!digits)
        return 31;
    while (is_ws(*s))
        s++;
    if (*s != 0)
        return 31;
    if (neg)
        val = -val;
    *ok = 1;
    if (val < -30)
        val = -30;
    if (val > 31)
        val = 31;
    return (uint8_t)(31 + val);
}

/* Directed commands in QString sort order so reverse
 * lookup matches QMap::key. */
static const struct {
    const char *cmd;
    int8_t id;
} directed_cmds[] = {
    { " ", 31 }, { "  ", 31 }, { " 73", 28 },
    { " ACK", 14 }, { " AGN?", 30 }, { " CMD", 24 },
    { " CQ", -1 }, { " DIT DIT", 1 }, { " FB", 18 },
    { " GRID", 15 }, { " GRID?", 4 }, { " HB", -1 },
    { " HEARING", 8 }, { " HEARING?", 3 },
    { " HEARTBEAT", -1 }, { " HEARTBEAT SNR", 29 },
    { " HW CPY?", 19 }, { " INFO", 17 }, { " INFO?", 16 },
    { " MSG", 9 }, { " MSG TO:", 10 }, { " NACK", 2 },
    { " NO", 26 }, { " QSL", 23 }, { " QSL?", 22 },
    { " QUERY", 11 }, { " QUERY CALL", 13 },
    { " QUERY MSGS", 12 }, { " QUERY MSGS?", 12 },
    { " RR", 21 }, { " SK", 20 }, { " SNR", 25 },
    { " SNR?", 0 }, { " STATUS", 7 }, { " STATUS?", 6 },
    { " YES", 27 }, { ">", 5 }, { "?", 0 },
};
#define NDIRECTED \
    (int)(sizeof(directed_cmds) / sizeof(directed_cmds[0]))

int wsjtx_js8f_cmd_id(const char *s, int *found)
{
    int i;

    for (i = 0; i < NDIRECTED; i++) {
        if (str_eq(directed_cmds[i].cmd, s)) {
            *found = 1;
            return directed_cmds[i].id;
        }
    }
    *found = 0;
    return 0;
}

const char *wsjtx_js8f_cmd_str(int id)
{
    int i;

    for (i = 0; i < NDIRECTED; i++) {
        if (directed_cmds[i].id == id)
            return directed_cmds[i].cmd;
    }
    return "";
}

uint8_t wsjtx_js8f_pack_cmd(uint8_t cmd, uint8_t num,
    int *packed_num)
{
    const char *s = wsjtx_js8f_cmd_str(cmd);

    if (wsjtx_js8f_is_snr_cmd(s)) {
        *packed_num = 1;
        return (uint8_t)(((2 | (cmd == 29)) << 6) +
            (num & 0x3F));
    }
    *packed_num = 0;
    return (uint8_t)(cmd & 0x7F);
}

uint8_t wsjtx_js8f_unpack_cmd(uint8_t v, uint8_t *num)
{
    if (v & 0x80) {
        *num = v & 0x3F;
        if (v & 0x40)
            return 29;
        return 25;
    }
    *num = 0;
    return (uint8_t)(v & 0x7F);
}

static const int8_t allowed_cmds[] = { -1, 0, 1, 2, 3, 4,
    5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18,
    19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31 };
static const int8_t autoreply_cmds[] = { 0, 2, 3, 4, 6,
    9, 10, 11, 12, 13, 14, 16, 30 };
static const int8_t buffered_cmds[] = { 5, 9, 10, 11,
    12, 13, 15, 24 };
static const int8_t snr_cmds[] = { 25, 29 };
static const struct {
    int8_t id, size;
} checksum_cmds[] = { { 5, 16 }, { 9, 16 }, { 10, 16 },
    { 11, 16 }, { 12, 16 }, { 13, 16 }, { 15, 0 },
    { 24, 16 } };

static int in_set(const int8_t *set, int n, int id)
{
    int i;

    for (i = 0; i < n; i++) {
        if (set[i] == id)
            return 1;
    }
    return 0;
}

int wsjtx_js8f_is_snr_cmd(const char *s)
{
    int found, id = wsjtx_js8f_cmd_id(s, &found);

    return found &&
        in_set(snr_cmds, (int)sizeof(snr_cmds), id);
}

int wsjtx_js8f_is_cmd_allowed(const char *s)
{
    int found, id = wsjtx_js8f_cmd_id(s, &found);

    return found &&
        in_set(allowed_cmds, (int)sizeof(allowed_cmds), id);
}

int wsjtx_js8f_is_cmd_buffered(const char *s)
{
    int found, id = wsjtx_js8f_cmd_id(s, &found);
    size_t i;

    if (!found)
        return 0;
    for (i = 0; s[i] != 0; i++) {
        if (s[i] == ' ')
            return 1;
    }
    return in_set(buffered_cmds, (int)sizeof(buffered_cmds),
        id);
}

int wsjtx_js8f_cmd_checksum_size(const char *s)
{
    int found, id = wsjtx_js8f_cmd_id(s, &found);
    size_t i;

    if (!found)
        return 0;
    for (i = 0; i < sizeof(checksum_cmds) /
        sizeof(checksum_cmds[0]); i++) {
        if (checksum_cmds[i].id == id)
            return checksum_cmds[i].size;
    }
    return 0;
}

int wsjtx_js8f_is_cmd_autoreply(const char *s)
{
    int found, id = wsjtx_js8f_cmd_id(s, &found);

    return found &&
        in_set(autoreply_cmds, (int)sizeof(autoreply_cmds),
            id);
}

int wsjtx_js8f_crc16(const char *s, char *out, size_t cap)
{
    uint16_t crc;

    if (cap < 4)
        return -1;
    crc = crc_kermit((const unsigned char *)s, str_len(s));
    return wsjtx_js8f_pack16(crc, out, cap);
}

int wsjtx_js8f_crc16_valid(const char *sum, const char *s)
{
    char want[4];

    wsjtx_js8f_crc16(s, want, sizeof(want));
    return str_eq(sum, want);
}

int wsjtx_js8f_crc32(const char *s, char *out, size_t cap)
{
    uint32_t crc;

    if (cap < 7)
        return -1;
    crc = crc_bzip2((const unsigned char *)s, str_len(s));
    return wsjtx_js8f_pack32(crc, out, cap);
}

int wsjtx_js8f_crc32_valid(const char *sum, const char *s)
{
    char want[7];

    wsjtx_js8f_crc32(s, want, sizeof(want));
    return str_eq(sum, want);
}

static const char hexdig[] = "0123456789abcdef";

int wsjtx_js8f_isspace_unit(uint16_t u)
{
    /* QChar::isSpace unit ranges probed by the v2.3.1
     * battery across the whole BMP. */
    static const uint16_t lo[] = { 0x09, 0x20, 0x85,
        0xA0, 0x1680, 0x2000, 0x2028, 0x202F, 0x205F,
        0x3000 };
    static const uint16_t hi[] = { 0x0D, 0x20, 0x85,
        0xA0, 0x1680, 0x200A, 0x2029, 0x202F, 0x205F,
        0x3000 };
    int i;

    for (i = 0; i < 10; i++) {
        if (u >= lo[i] && u <= hi[i])
            return 1;
    }
    return 0;
}

int wsjtx_js8f_escape(const uint16_t *in, size_t n,
    uint16_t *out, size_t cap)
{
    size_t o = 0, i;

    for (i = 0; i < n; i++) {
        uint16_t code = in[i];

        if (code < 0x80) {
            if (o + 1 > cap)
                return -1;
            out[o++] = code;
        } else {
            if (o + 6 > cap)
                return -1;
            out[o++] = '\\';
            out[o++] = 'U';
            out[o++] = (uint16_t)hexdig[(code >> 12) & 0xF];
            out[o++] = (uint16_t)hexdig[(code >> 8) & 0xF];
            out[o++] = (uint16_t)hexdig[(code >> 4) & 0xF];
            out[o++] = (uint16_t)hexdig[code & 0xF];
        }
    }
    return (int)o;
}

static int hex_val(uint16_t c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

int wsjtx_js8f_unescape(const uint16_t *in, size_t n,
    uint16_t *out, size_t cap)
{
    size_t o = 0, i = 0;

    /* Upstream rescans the mutated string after each
     * replacement; since matches are position-local this
     * is the same as a single left-to-right pass. */
    while (i < n) {
        int h0 = 0, h1 = 0, h2 = 0, h3 = 0;
        size_t j = i;
        int hit = 0;

        if ((in[j] == 'u' || in[j] == 'U') && j + 1 < n &&
            in[j + 1] == '+')
            j += 2;
        else if (in[j] == '\\' && j + 1 < n &&
            (in[j + 1] == 'u' || in[j + 1] == 'U'))
            j += 2;
        if (j != i && j + 4 <= n &&
            (h0 = hex_val(in[j])) >= 0 &&
            (h1 = hex_val(in[j + 1])) >= 0 &&
            (h2 = hex_val(in[j + 2])) >= 0 &&
            (h3 = hex_val(in[j + 3])) >= 0)
            hit = 1;
        if (!hit) {
            if (o + 1 > cap)
                return -1;
            out[o++] = in[i++];
            continue;
        }
        if (o + 1 > cap)
            return -1;
        out[o++] = (uint16_t)((h0 << 12) | (h1 << 8) |
            (h2 << 4) | h3);
        i = j + 4;
    }
    return (int)o;
}

int wsjtx_js8f_rstrip(const uint16_t *in, size_t n,
    uint16_t *out, size_t cap)
{
    size_t i;

    while (n > 0 && wsjtx_js8f_isspace_unit(in[n - 1]))
        n--;
    if (n > cap)
        return -1;
    for (i = 0; i < n; i++)
        out[i] = in[i];
    return (int)n;
}

int wsjtx_js8f_lstrip(const uint16_t *in, size_t n,
    uint16_t *out, size_t cap)
{
    size_t a = 0, i;

    while (a < n && wsjtx_js8f_isspace_unit(in[a]))
        a++;
    if (n - a > cap)
        return -1;
    for (i = a; i < n; i++)
        out[i - a] = in[i];
    return (int)(n - a);
}

static const char *const cqs[] = { "CQ CQ CQ", "CQ DX",
    "CQ QRP", "CQ CONTEST", "CQ FIELD", "CQ FD", "CQ CQ",
    "CQ" };
static const char *const hbs[] = { "HB", "HB", "HB",
    "HB", "HB", "HB", "HB", "HB" };

const char *wsjtx_js8f_cq_str(int n)
{
    if (n < 0 || n > 7)
        return "";
    return cqs[n];
}

const char *wsjtx_js8f_hb_str(int n)
{
    if (n < 0 || n > 7)
        return "";
    return hbs[n];
}

int wsjtx_js8f_starts_with_cq(const char *s)
{
    int i;

    for (i = 0; i < 8; i++) {
        size_t k = 0;

        while (cqs[i][k] != 0 && s[k] == cqs[i][k])
            k++;
        if (cqs[i][k] == 0)
            return 1;
    }
    return 0;
}

int wsjtx_js8f_starts_with_hb(const char *s)
{
    int i;

    for (i = 0; i < 8; i++) {
        size_t k = 0;

        while (hbs[i][k] != 0 && s[k] == hbs[i][k])
            k++;
        if (hbs[i][k] == 0)
            return 1;
    }
    return 0;
}

int wsjtx_js8f_format_snr(int snr, char *out, size_t cap)
{
    if (snr < -60 || snr > 60) {
        if (cap < 1)
            return -1;
        out[0] = 0;
        return 0;
    }
    if (cap < 4)
        return -1;
    if (snr >= 0) {
        out[0] = '+';
        out[1] = (char)('0' + snr / 10);
        out[2] = (char)('0' + snr % 10);
    } else {
        out[0] = '-';
        out[1] = (char)('0' + (-snr) / 10);
        out[2] = (char)('0' + (-snr) % 10);
    }
    out[3] = 0;
    return 3;
}
