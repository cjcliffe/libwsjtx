/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/jt77code.h>
#include <wsjtx/jttycode.h>

/* Message layer ported from WSJT-X
 * lib/jtty/jtty_source_codec.f90 and
 * lib/jtty/jtty_mod.f90 with static copies of the
 * callsign check and the section table. */

#define JTTY_ROLE_FIELD_ONLY 0
#define JTTY_ROLE_FULL 1
#define JTTY_NUM_SERIAL 0
#define JTTY_NUM_CQ_ZONE 1
#define JTTY_NUM_ITU_ZONE 2
#define JTTY_NUM_AGE 3
#define JTTY_NUM_POWER 4
#define JTTY_NUM_CHECK 5
#define JTTY_NUM_LICENSE_YEAR 6
#define JTTY_NUM_GENERIC 7
#define JTTY_LOC_STATE_PROVINCE 0
#define JTTY_LOC_SECTION 1
#define JTTY_LOC_COUNTRY_PREFIX 2
#define JTTY_LOC_QTH 3
#define JTTY_LOC_ADMIN_CODE 4
#define JTTY_PAIR_ZONE_LOC3 0
#define JTTY_PAIR_CLASS_SECTION 1
#define JTTY_MISC_CONTROL 0
#define JTTY_MISC_GRID4 1
#define JTTY_NSEC 86

static const char jtty_alphabet[] =
    "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"
    " +-./?!\"#$%,&*()_\'=[]{}<>|:;";

static const char *const jtty_control_text[18] = {
    "AGN?", "CALL?", "AGN CALL", "NR?", "AGN NR", "EXCH?",
    "STATE?", "SECTION?", "ZONE?", "GRID?", "RPRT?",
    "QSL TU", "TU", "QRZ?", "QSO B4", "WAIT", "NIL?", "OK?"
};

static const char jtty_sections[JTTY_NSEC][4] = {
    "AB ", "AK ", "AL ", "AR ", "AZ ", "BC ", "CO ",
    "CT ", "DE ", "EB ", "EMA", "ENY", "EPA", "EWA",
    "GA ", "GH ", "IA ", "ID ", "IL ", "IN ", "KS ",
    "KY ", "LA ", "LAX", "NS ", "MB ", "MDC", "ME ",
    "MI ", "MN ", "MO ", "MS ", "MT ", "NC ", "ND ",
    "NE ", "NFL", "NH ", "NL ", "NLI", "NM ", "NNJ",
    "NNY", "TER", "NTX", "NV ", "OH ", "OK ", "ONE",
    "ONN", "ONS", "OR ", "ORG", "PAC", "PR ", "QC ",
    "RI ", "SB ", "SC ", "SCV", "SD ", "SDG", "SF ",
    "SFL", "SJV", "SK ", "SNJ", "STX", "SV ", "TN ",
    "UT ", "VA ", "VI ", "VT ", "WCF", "WI ", "WMA",
    "WNY", "WPA", "WTX", "WV ", "WWA", "WY ", "DX ",
    "PE ", "NB "
};

struct wsjtx_jttycode {
    wsjtx_jt77code_t *jt77;
};

static int jtty_isdigit(char c)
{
    return c >= '0' && c <= '9';
}

static int jtty_isletter(char c)
{
    return c >= 'A' && c <= 'Z';
}

static int jtty_trim_len(const char *s, int maxlen)
{
    int n = maxlen;

    while (n > 0 && s[n - 1] == ' ')
        n--;
    return n;
}

static void jtty_chkcall(const char *w, char *bc, int *cok)
{
    int n1, i0, nbc, i1, i, n;

    *cok = 1;
    memcpy(bc, w, 6);
    n1 = jtty_trim_len(w, 13);
    if (n1 > 11)
        goto fail;
    for (i = 0; i < 13; i++) {
        if (w[i] == '.' || w[i] == '+' || w[i] == '-' ||
            w[i] == '?')
            goto fail;
    }
    i0 = -1;
    for (i = 0; i < 13; i++) {
        if (w[i] == '/') {
            i0 = i;
            break;
        }
    }
    if (n1 > 6 && i0 < 0)
        goto fail;
    {
        int before = i0 < 0 ? n1 : i0;
        int after = i0 < 0 ? 0 : n1 - i0 - 1;

        if (before > after ? before > 6 : after > 6)
            goto fail;
        if (i0 >= 1 && i0 <= n1 - 2) {
            if (i0 <= n1 - i0 - 1) {
                memcpy(bc, w + i0 + 1,
                    (size_t)(n1 - i0 - 1));
                memset(bc + n1 - i0 - 1, ' ',
                    (size_t)(6 - (n1 - i0 - 1)));
            } else {
                memcpy(bc, w, (size_t)i0);
                memset(bc + i0, ' ', (size_t)(6 - i0));
            }
        }
    }
    nbc = jtty_trim_len(bc, 6);
    if (nbc > 6)
        goto fail;
    if (!jtty_isletter(bc[0]) && !jtty_isletter(bc[1]))
        goto fail;
    if (bc[0] == 'Q' && memcmp(bc, "QU1RK", 5) != 0)
        goto fail;
    i1 = 0;
    if (jtty_isdigit(bc[1]))
        i1 = 2;
    if (jtty_isdigit(bc[2]))
        i1 = 3;
    if (i1 == 0)
        goto fail;
    if (i1 == nbc)
        goto fail;
    n = 0;
    for (i = i1; i < nbc; i++) {
        if (!jtty_isletter(bc[i]))
            goto fail;
        n++;
    }
    if (n >= 1 && n <= 3)
        return;
fail:
    *cok = 0;
}

static int jtty_section_index(const char *section)
{
    char padded[4];
    int n = (int)strlen(section);
    int i;

    if (n > 3)
        n = 3;
    memcpy(padded, section, (size_t)n);
    memset(padded + n, ' ', (size_t)(3 - n));
    for (i = 0; i < JTTY_NSEC; i++) {
        if (memcmp(jtty_sections[i], padded, 3) == 0)
            return i + 1;
    }
    return -1;
}

static int jtty_source_index(char c)
{
    const char *p = strchr(jtty_alphabet, c);

    if (p == NULL)
        return -1;
    return (int)(p - jtty_alphabet);
}

static int jtty_valid_number(int kind, int value)
{
    int ok = kind >= 0 && kind <= 7 && value >= 0 &&
        value <= 131071;

    if (!ok)
        return 0;
    if (kind == JTTY_NUM_CQ_ZONE)
        ok = value >= 1 && value <= 40;
    if (kind == JTTY_NUM_ITU_ZONE)
        ok = value >= 1 && value <= 90;
    if (kind == JTTY_NUM_LICENSE_YEAR)
        ok = value <= 9999;
    return ok;
}

static int jtty_valid_role(int role)
{
    return role == JTTY_ROLE_FIELD_ONLY ||
        role == JTTY_ROLE_FULL;
}

static int jtty_standard_call(wsjtx_jttycode_t *c,
    const char *call_text)
{
    char work[14];
    char unpacked[14];
    char base[7];
    int ok, success, n28, i;

    memset(work, ' ', 13);
    work[13] = '\0';
    for (i = 0; i < 13 && call_text[i] != '\0'; i++)
        work[i] = call_text[i];
    jtty_chkcall(work, base, &ok);
    if (!ok)
        return 0;
    for (i = 0; i < 13; i++) {
        if (work[i] == '/')
            return 0;
    }
    if (work[0] == 'Q')
        return 0;
    for (i = 0; i < 13 && work[i] != ' '; i++) {
        if (!jtty_isletter(work[i]) &&
            !jtty_isdigit(work[i]))
            return 0;
    }
    n28 = wsjtx_jt77code_pack28(c->jt77, work);
    success = wsjtx_jt77code_unpack28(c->jt77, n28,
        unpacked);
    unpacked[13] = '\0';
    return success &&
        jtty_trim_len(unpacked, 13) ==
            jtty_trim_len(work, 13) &&
        memcmp(unpacked, work,
            (size_t)jtty_trim_len(work, 13)) == 0;
}

static int jtty_pack_base36(const char *token,
    uint64_t *value)
{
    int n = (int)strlen(token);
    int i;

    *value = 0;
    if (n != 2 && n != 3)
        return 0;
    for (i = 0; i < n; i++) {
        int digit;

        if (jtty_isdigit(token[i]))
            digit = token[i] - '0';
        else if (jtty_isletter(token[i]))
            digit = token[i] - 'A' + 10;
        else
            return 0;
        *value = 36 * *value + (uint64_t)digit;
    }
    if (n == 3 && *value < 1296)
        return 0;
    return 1;
}

static void jtty_unpack_base36(uint64_t value, int n,
    char *token)
{
    int i;

    for (i = n - 1; i >= 0; i--) {
        int digit = (int)(value % 36);

        value /= 36;
        token[i] = digit < 10 ? (char)('0' + digit) :
            (char)('A' + digit - 10);
    }
    token[n] = '\0';
}

static int jtty_grid4_to_index(const char *grid, int *index)
{
    int a, b, d, e;

    *index = 0;
    if (strlen(grid) != 4)
        return 0;
    a = grid[0] - 'A';
    b = grid[1] - 'A';
    d = grid[2] - '0';
    e = grid[3] - '0';
    if (a < 0 || a >= 18 || b < 0 || b >= 18 || d < 0 ||
        d >= 10 || e < 0 || e >= 10)
        return 0;
    *index = ((a * 18 + b) * 10 + d) * 10 + e;
    return 1;
}

static void jtty_index_to_grid4(int index, char *grid)
{
    int work = index;
    int a, b, d, e;

    e = work % 10;
    work /= 10;
    d = work % 10;
    work /= 10;
    b = work % 18;
    a = work / 18;
    grid[0] = (char)('A' + a);
    grid[1] = (char)('A' + b);
    grid[2] = (char)('0' + d);
    grid[3] = (char)('0' + e);
    grid[4] = '\0';
}

static void jtty_copy(char *dst, const char *src, size_t n)
{
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static void jtty_write_bits(char *frame, uint64_t n32)
{
    int i;

    for (i = 0; i < 32; i++)
        frame[i] = (n32 >> (31 - i)) & 1 ? '1' : '0';
}

static uint64_t jtty_read_bits(const char *frame, int n)
{
    uint64_t v = 0;
    int i;

    for (i = 0; i < n; i++)
        v = 2 * v + (uint64_t)(frame[i] - '0');
    return v;
}

static uint64_t jtty_ibits(uint64_t v, int pos, int len)
{
    if (len >= 64)
        return v >> pos;
    return (v >> pos) & ((UINT64_C(1) << len) - 1);
}

wsjtx_jttycode_t *wsjtx_jttycode_alloc(void)
{
    wsjtx_jttycode_t *c;

    c = calloc(1, sizeof(*c));
    if (c == NULL)
        return NULL;
    c->jt77 = wsjtx_jt77code_alloc();
    if (c->jt77 == NULL) {
        free(c);
        return NULL;
    }
    return c;
}

void wsjtx_jttycode_free(wsjtx_jttycode_t *c)
{
    if (c == NULL)
        return;
    wsjtx_jt77code_free(c->jt77);
    free(c);
}

int wsjtx_jttycode_pack_atom(wsjtx_jttycode_t *c,
    const wsjtx_jttyatom_t *atom, int eom,
    char frame[WSJTX_JTTY_FRAME_BITS + 1])
{
    uint64_t n32 = 0;
    uint64_t body;

    memset(frame, ' ', WSJTX_JTTY_FRAME_BITS);
    frame[WSJTX_JTTY_FRAME_BITS] = '\0';
    switch (atom->kind) {
    case WSJTX_JTTY_ATOM_CALL: {
        char call13[14];
        char roundtrip[14];
        int i2, n2, n28, i, success;

        if (atom->subtype < 0 || atom->subtype > 5)
            return 0;
        if (!jtty_standard_call(c, atom->text))
            return 0;
        memset(call13, ' ', 13);
        call13[13] = '\0';
        for (i = 0; atom->text[i] != '\0' && i < 13; i++)
            call13[i] = atom->text[i];
        n28 = wsjtx_jt77code_pack28(c->jt77, call13);
        success = wsjtx_jt77code_unpack28(c->jt77, n28,
            roundtrip);
        roundtrip[13] = '\0';
        if (!success ||
            jtty_trim_len(roundtrip, 13) !=
                jtty_trim_len(call13, 13) ||
            memcmp(roundtrip, call13,
                (size_t)jtty_trim_len(call13, 13)) != 0)
            return 0;
        if (atom->subtype <= 3) {
            i2 = 0;
            n2 = atom->subtype;
        } else {
            i2 = 1;
            n2 = atom->subtype - 4;
        }
        n32 = ((uint64_t)(uint32_t)n28 << 4) +
            (uint64_t)(4 * n2 + i2);
        break;
    }
    case WSJTX_JTTY_ATOM_EXCH_NUM:
        if (!jtty_valid_role(atom->role) ||
            !jtty_valid_number(atom->subtype, atom->value))
            return 0;
        body = ((uint64_t)atom->role << 26) +
            ((uint64_t)atom->subtype << 22) +
            ((uint64_t)atom->value << 5);
        n32 = 4 * (8 * body + 0) + 2;
        break;
    case WSJTX_JTTY_ATOM_EXCH_LOC: {
        uint64_t token_value;
        int n = (int)strlen(atom->text);

        if (!jtty_valid_role(atom->role) ||
            atom->subtype < 0 || atom->subtype > 4)
            return 0;
        if (n != 2 && n != 3)
            return 0;
        if (!jtty_pack_base36(atom->text, &token_value))
            return 0;
        body = ((uint64_t)atom->role << 26) +
            ((uint64_t)atom->subtype << 22) +
            ((uint64_t)(n - 2) << 21) + (token_value << 5);
        n32 = 4 * (8 * body + 1) + 2;
        break;
    }
    case WSJTX_JTTY_ATOM_EXCH_PAIR: {
        uint64_t pair_data;

        if (atom->subtype == JTTY_PAIR_ZONE_LOC3) {
            uint64_t token_value;
            int n = (int)strlen(atom->text);

            if (atom->value < 1 || atom->value > 40)
                return 0;
            if (n != 2 && n != 3)
                return 0;
            if (!jtty_pack_base36(atom->text, &token_value))
                return 0;
            pair_data = ((uint64_t)atom->value << 17) +
                ((uint64_t)(n - 2) << 16) + token_value;
        } else if (atom->subtype == JTTY_PAIR_CLASS_SECTION) {
            int class_index;

            if (atom->value < 1 || atom->value > 32)
                return 0;
            if (atom->value2 < 1 ||
                atom->value2 > JTTY_NSEC ||
                strlen(atom->text) != 1)
                return 0;
            class_index = atom->text[0] - 'A';
            if (class_index < 0 || class_index > 5)
                return 0;
            pair_data = ((uint64_t)atom->value << 17) +
                ((uint64_t)class_index << 14) +
                ((uint64_t)atom->value2 << 7);
        } else {
            return 0;
        }
        body = ((uint64_t)atom->subtype << 24) +
            (pair_data << 1);
        n32 = 4 * (8 * body + 2) + 2;
        break;
    }
    case WSJTX_JTTY_ATOM_EXCH_NUM_TIME:
        if (!jtty_valid_role(atom->role) || atom->value < 0 ||
            atom->value > 16383)
            return 0;
        if (atom->value2 < 0 || atom->value2 > 1439)
            return 0;
        body = ((uint64_t)atom->role << 26) +
            ((uint64_t)atom->value << 12) +
            ((uint64_t)atom->value2 << 1);
        n32 = 4 * (8 * body + 3) + 2;
        break;
    case WSJTX_JTTY_ATOM_CONTROL:
        if (atom->subtype < 0 || atom->subtype > 17)
            return 0;
        body = ((uint64_t)JTTY_MISC_CONTROL << 23) +
            ((uint64_t)atom->subtype << 16);
        n32 = 4 * (8 * body + 4) + 2;
        break;
    case WSJTX_JTTY_ATOM_GRID4: {
        int grid_index;

        if (!jtty_valid_role(atom->role))
            return 0;
        if (!jtty_grid4_to_index(atom->text, &grid_index))
            return 0;
        body = ((uint64_t)JTTY_MISC_GRID4 << 23) +
            ((uint64_t)atom->role << 22) +
            ((uint64_t)grid_index << 7);
        n32 = 4 * (8 * body + 4) + 2;
        break;
    }
    case WSJTX_JTTY_ATOM_TEXT5: {
        char text5[6];
        uint64_t top30 = 0;
        int i, n;

        n = (int)strlen(atom->text);
        if (n > 5)
            n = 5;
        memcpy(text5, atom->text, (size_t)n);
        memset(text5 + n, ' ', (size_t)(5 - n));
        for (i = 0; i < 5; i++) {
            int idx = jtty_source_index(text5[i]);

            if (idx < 0)
                return 0;
            top30 = 64 * top30 + (uint64_t)idx;
        }
        n32 = 4 * top30 + 3;
        break;
    }
    default:
        return 0;
    }
    jtty_write_bits(frame, n32);
    frame[32] = '0';
    frame[33] = eom ? '1' : '0';
    return 1;
}

int wsjtx_jttycode_unpack_atom(wsjtx_jttycode_t *c,
    const char *frame, wsjtx_jttyatom_t *atom, int *eom)
{
    uint64_t top30, body;
    int i2, i;

    atom->kind = -1;
    atom->subtype = 0;
    atom->role = JTTY_ROLE_FIELD_ONLY;
    atom->value = 0;
    atom->value2 = 0;
    atom->text[0] = '\0';
    *eom = 0;
    for (i = 0; i < WSJTX_JTTY_FRAME_BITS; i++) {
        if (frame[i] != '0' && frame[i] != '1')
            return 0;
    }
    if (frame[32] != '0')
        return 0;
    for (i = 0; i < 32; i++) {
        if (frame[i] != '0')
            break;
    }
    if (i == 32)
        return 0;
    top30 = jtty_read_bits(frame, 30);
    i2 = (int)jtty_read_bits(frame + 30, 2);
    if (i2 == 0 || i2 == 1) {
        char call_text[14];
        int n28 = (int)jtty_read_bits(frame, 28);
        int n2 = (int)jtty_read_bits(frame + 28, 2);
        int success;

        if (i2 == 1 && n2 > 1)
            return 0;
        success = wsjtx_jt77code_unpack28(c->jt77, n28,
            call_text);
        call_text[13] = '\0';
        if (!success || !jtty_standard_call(c, call_text))
            return 0;
        atom->kind = WSJTX_JTTY_ATOM_CALL;
        atom->subtype = i2 == 0 ? n2 : n2 + 4;
        {
            int n = jtty_trim_len(call_text, 13);

            memcpy(atom->text, call_text, (size_t)n);
            atom->text[n] = '\0';
        }
    } else if (i2 == 2) {
        int family = (int)(top30 & 7);

        body = top30 >> 3;
        switch (family) {
        case 0:
            atom->kind = WSJTX_JTTY_ATOM_EXCH_NUM;
            atom->role = (int)jtty_ibits(body, 26, 1);
            atom->subtype = (int)jtty_ibits(body, 22, 4);
            atom->value = (int)jtty_ibits(body, 5, 17);
            if (jtty_ibits(body, 0, 5) != 0 ||
                !jtty_valid_number(atom->subtype,
                    atom->value))
                return 0;
            break;
        case 1: {
            uint64_t token_value;
            int n;

            atom->kind = WSJTX_JTTY_ATOM_EXCH_LOC;
            atom->role = (int)jtty_ibits(body, 26, 1);
            atom->subtype = (int)jtty_ibits(body, 22, 4);
            n = (int)jtty_ibits(body, 21, 1) + 2;
            token_value = jtty_ibits(body, 5, 16);
            if (jtty_ibits(body, 0, 5) != 0 ||
                atom->subtype > 4)
                return 0;
            if ((n == 2 && token_value >= 1296) ||
                (n == 3 && (token_value >= 46656 ||
                    token_value < 1296)))
                return 0;
            jtty_unpack_base36(token_value, n, atom->text);
            break;
        }
        case 2: {
            uint64_t pair_data = jtty_ibits(body, 1, 23);

            atom->kind = WSJTX_JTTY_ATOM_EXCH_PAIR;
            atom->subtype = (int)jtty_ibits(body, 24, 3);
            if (jtty_ibits(body, 0, 1) != 0)
                return 0;
            if (atom->subtype == JTTY_PAIR_ZONE_LOC3) {
                uint64_t token_value;
                int n;

                atom->value =
                    (int)jtty_ibits(pair_data, 17, 6);
                n = (int)jtty_ibits(pair_data, 16, 1) + 2;
                token_value = jtty_ibits(pair_data, 0, 16);
                if (atom->value < 1 || atom->value > 40)
                    return 0;
                if ((n == 2 && token_value >= 1296) ||
                    (n == 3 && (token_value >= 46656 ||
                        token_value < 1296)))
                    return 0;
                jtty_unpack_base36(token_value, n,
                    atom->text);
            } else if (atom->subtype ==
                JTTY_PAIR_CLASS_SECTION) {
                int class_index;

                atom->value =
                    (int)jtty_ibits(pair_data, 17, 6);
                class_index =
                    (int)jtty_ibits(pair_data, 14, 3);
                atom->value2 =
                    (int)jtty_ibits(pair_data, 7, 7);
                if (atom->value < 1 || atom->value > 32 ||
                    class_index > 5)
                    return 0;
                if (atom->value2 < 1 ||
                    atom->value2 > JTTY_NSEC ||
                    jtty_ibits(pair_data, 0, 7) != 0)
                    return 0;
                atom->text[0] = (char)('A' + class_index);
                atom->text[1] = '\0';
            } else {
                return 0;
            }
            break;
        }
        case 3:
            atom->kind = WSJTX_JTTY_ATOM_EXCH_NUM_TIME;
            atom->role = (int)jtty_ibits(body, 26, 1);
            atom->value = (int)jtty_ibits(body, 12, 14);
            atom->value2 = (int)jtty_ibits(body, 1, 11);
            if (jtty_ibits(body, 0, 1) != 0 ||
                atom->value2 > 1439)
                return 0;
            break;
        case 4: {
            int sub = (int)jtty_ibits(body, 23, 4);
            uint64_t data = jtty_ibits(body, 0, 23);

            if (sub == JTTY_MISC_CONTROL) {
                atom->kind = WSJTX_JTTY_ATOM_CONTROL;
                atom->subtype = (int)jtty_ibits(data, 16, 7);
                if (jtty_ibits(data, 0, 16) != 0 ||
                    atom->subtype > 17)
                    return 0;
            } else if (sub == JTTY_MISC_GRID4) {
                int grid_index;

                atom->kind = WSJTX_JTTY_ATOM_GRID4;
                atom->role = (int)jtty_ibits(data, 22, 1);
                grid_index = (int)jtty_ibits(data, 7, 15);
                if (jtty_ibits(data, 0, 7) != 0 ||
                    grid_index >= 32400)
                    return 0;
                jtty_index_to_grid4(grid_index, atom->text);
            } else {
                return 0;
            }
            break;
        }
        default:
            return 0;
        }
    } else {
        for (i = 0; i < 5; i++)
            atom->text[i] =
                jtty_alphabet[(top30 >> (6 * (4 - i))) & 63];
        atom->text[5] = '\0';
        atom->kind = WSJTX_JTTY_ATOM_TEXT5;
    }
    *eom = frame[33] == '1';
    return 1;
}

static void jtty_render_number(int kind, int value,
    char *text, size_t n)
{
    if (kind == JTTY_NUM_SERIAL) {
        if (value < 1000)
            snprintf(text, n, "%03d", value);
        else
            snprintf(text, n, "%d", value);
    } else if (kind == JTTY_NUM_CQ_ZONE ||
        kind == JTTY_NUM_ITU_ZONE || kind == JTTY_NUM_CHECK) {
        if (value < 100)
            snprintf(text, n, "%02d", value);
        else
            snprintf(text, n, "%d", value);
    } else if (kind == JTTY_NUM_LICENSE_YEAR) {
        snprintf(text, n, "%04d", value);
    } else {
        snprintf(text, n, "%d", value);
    }
}

int wsjtx_jttycode_render_atom(wsjtx_jttycode_t *c,
    const wsjtx_jttyatom_t *atom,
    char text[WSJTX_JTTY_MSG_LEN + 1])
{
    (void)c;
    text[0] = '\0';
    switch (atom->kind) {
    case WSJTX_JTTY_ATOM_CALL:
        switch (atom->subtype) {
        case WSJTX_JTTY_CALL_CQ:
            snprintf(text, WSJTX_JTTY_MSG_LEN + 1, "CQ %s CQ", atom->text);
            break;
        case WSJTX_JTTY_CALL_CALL:
            snprintf(text, WSJTX_JTTY_MSG_LEN + 1, "%s", atom->text);
            break;
        case WSJTX_JTTY_CALL_TU_CQ:
            snprintf(text, WSJTX_JTTY_MSG_LEN + 1, "TU %s CQ", atom->text);
            break;
        case WSJTX_JTTY_CALL_CALL_TU:
            snprintf(text, WSJTX_JTTY_MSG_LEN + 1, "%s TU", atom->text);
            break;
        case WSJTX_JTTY_CALL_CALL_AGN:
            snprintf(text, WSJTX_JTTY_MSG_LEN + 1, "%s AGN?", atom->text);
            break;
        case WSJTX_JTTY_CALL_TU_NOW:
            snprintf(text, WSJTX_JTTY_MSG_LEN + 1, "TU NOW %s", atom->text);
            break;
        default:
            return 0;
        }
        break;
    case WSJTX_JTTY_ATOM_EXCH_NUM: {
        char first[17];

        if (!jtty_valid_role(atom->role) ||
            !jtty_valid_number(atom->subtype, atom->value))
            return 0;
        jtty_render_number(atom->subtype, atom->value,
            first, sizeof(first));
        if (atom->role == JTTY_ROLE_FULL)
            snprintf(text, WSJTX_JTTY_MSG_LEN + 1, "599 %s", first);
        else
            snprintf(text, WSJTX_JTTY_MSG_LEN + 1, "%s", first);
        break;
    }
    case WSJTX_JTTY_ATOM_EXCH_LOC:
        if (atom->subtype < 0 || atom->subtype > 4)
            return 0;
        if (atom->role == JTTY_ROLE_FULL)
            snprintf(text, WSJTX_JTTY_MSG_LEN + 1, "599 %s", atom->text);
        else
            snprintf(text, WSJTX_JTTY_MSG_LEN + 1, "%s", atom->text);
        break;
    case WSJTX_JTTY_ATOM_EXCH_PAIR:
        if (atom->subtype == JTTY_PAIR_ZONE_LOC3) {
            char first[17];

            snprintf(first, 17, "%02d", atom->value);
            snprintf(text, WSJTX_JTTY_MSG_LEN + 1, "599 %s %s", first, atom->text);
        } else if (atom->subtype == JTTY_PAIR_CLASS_SECTION) {
            char first[17];
            char section[4];

            if (atom->value2 < 1 ||
                atom->value2 > JTTY_NSEC)
                return 0;
            memcpy(section,
                jtty_sections[atom->value2 - 1], 3);
            section[3] = '\0';
            {
                int n = 3;

                while (n > 0 && section[n - 1] == ' ')
                    n--;
                section[n] = '\0';
            }
            snprintf(first, 17, "%d%c", atom->value,
                atom->text[0]);
            snprintf(text, WSJTX_JTTY_MSG_LEN + 1, "%s %s", first, section);
        } else {
            return 0;
        }
        break;
    case WSJTX_JTTY_ATOM_EXCH_NUM_TIME: {
        char first[17];
        char second[17];

        if (!jtty_valid_role(atom->role) ||
            atom->value < 0 || atom->value > 16383 ||
            atom->value2 < 0 || atom->value2 > 1439)
            return 0;
        jtty_render_number(JTTY_NUM_SERIAL, atom->value,
            first, sizeof(first));
        snprintf(second, 17, "%02d%02d", atom->value2 / 60,
            atom->value2 % 60);
        if (atom->role == JTTY_ROLE_FULL)
            snprintf(text, WSJTX_JTTY_MSG_LEN + 1, "599 %s %s", first, second);
        else
            snprintf(text, WSJTX_JTTY_MSG_LEN + 1, "%s %s", first, second);
        break;
    }
    case WSJTX_JTTY_ATOM_CONTROL:
        if (atom->subtype < 0 || atom->subtype > 17)
            return 0;
        snprintf(text, WSJTX_JTTY_MSG_LEN + 1, "%s", jtty_control_text[atom->subtype]);
        break;
    case WSJTX_JTTY_ATOM_GRID4: {
        char grid[5];

        memcpy(grid, atom->text, 4);
        grid[4] = '\0';
        if (atom->role == JTTY_ROLE_FULL)
            snprintf(text, WSJTX_JTTY_MSG_LEN + 1, "599 %s", grid);
        else
            snprintf(text, WSJTX_JTTY_MSG_LEN + 1, "%s", grid);
        break;
    }
    case WSJTX_JTTY_ATOM_TEXT5: {
        int n = (int)strlen(atom->text);

        if (n > 5)
            n = 5;
        memcpy(text, atom->text, (size_t)n);
        memset(text + n, ' ', (size_t)(5 - n));
        text[5] = '\0';
        break;
    }
    default:
        return 0;
    }
    return 1;
}

static void jtty_normalize(const char *raw, char *normalized)
{
    int last_space = 1;
    int j = 0;
    int i;

    for (i = 0; i < WSJTX_JTTY_MSG_LEN; i++) {
        char c = raw[i];

        if (c == '\0')
            break;
        if (c == '~')
            c = ' ';
        if (c >= 'a' && c <= 'z')
            c = (char)(c - 32);
        if (jtty_source_index(c) < 0)
            c = '#';
        if (c == ' ') {
            if (last_space)
                continue;
            normalized[j++] = ' ';
            last_space = 1;
        } else {
            normalized[j++] = c;
            last_space = 0;
        }
    }
    while (j > 0 && normalized[j - 1] == ' ')
        j--;
    normalized[j] = '\0';
}

static int jtty_decimal_value(const char *text, int *value)
{
    int n = (int)strlen(text);
    int j;

    *value = 0;
    if (n < 1 || n > 6)
        return 0;
    for (j = 0; j < n; j++) {
        if (!jtty_isdigit(text[j]))
            return 0;
        *value = 10 * *value + text[j] - '0';
    }
    return *value <= 131071;
}

static int jtty_normalize_serials(wsjtx_jttycode_t *c,
    char *msg)
{
    char result[161];
    char rendered[81];
    int first = 1;
    int length = (int)strlen(msg);

    (void)c;
    result[0] = '\0';
    while (first <= length) {
        char *sp;
        int last, next;

        sp = strchr(msg + first - 1, ' ');
        if (sp == NULL)
            last = length;
        else
            last = first + (int)(sp - (msg + first - 1)) - 1;
        memcpy(rendered, msg + first - 1,
            (size_t)(last - first + 1));
        rendered[last - first + 1] = '\0';
        next = last + 2;
        if (strcmp(rendered, "599") == 0 && next <= length) {
            char *sp2;
            int last_field, value, numeric;

            sp2 = strchr(msg + next - 1, ' ');
            if (sp2 == NULL)
                last_field = length;
            else
                last_field = next +
                    (int)(sp2 - (msg + next - 1)) - 1;
            {
                char field[81];

                memcpy(field, msg + next - 1,
                    (size_t)(last_field - next + 1));
                field[last_field - next + 1] = '\0';
                numeric = jtty_decimal_value(field, &value);
            }
            if (numeric) {
                wsjtx_jttyatom_t atom;

                atom.kind = WSJTX_JTTY_ATOM_EXCH_NUM;
                atom.subtype = JTTY_NUM_SERIAL;
                atom.role = JTTY_ROLE_FULL;
                atom.value = value;
                atom.value2 = 0;
                atom.text[0] = '\0';
                if (!wsjtx_jttycode_render_atom(c, &atom,
                        rendered))
                    return 0;
                next = last_field + 2;
            }
        }
        if (first == 1) {
            if (strlen(rendered) >= sizeof(result))
                return 0;
            jtty_copy(result, rendered, strlen(rendered));
        } else {
            size_t have = strlen(result);
            size_t need = strlen(rendered);

            if (have + 1 + need >= sizeof(result))
                return 0;
            result[have] = ' ';
            jtty_copy(result + have + 1, rendered, need);
        }
        if ((int)strlen(result) > WSJTX_JTTY_MSG_LEN)
            return 0;
        first = next;
    }
    jtty_copy(msg, result, strlen(result));
    return 1;
}

typedef struct {
    wsjtx_jttycode_t *c;
    char msg[WSJTX_JTTY_MSG_LEN + 1];
    int n;
    int profile;
    wsjtx_jttyatom_t choice[80];
    int dp[81];
    int successor[80];
} jtty_dp_t;

static void jtty_consider(jtty_dp_t *dp, int ipos,
    const wsjtx_jttyatom_t *atom, int next)
{
    int cost = 1 + dp->dp[next];
    int rank, best_rank, key, best_key;

    if (cost > WSJTX_JTTY_MAX_FRAMES || cost > dp->dp[ipos])
        return;
    rank = atom->kind == WSJTX_JTTY_ATOM_TEXT5 ? 1 : 0;
    best_rank = dp->choice[ipos - 1].kind ==
            WSJTX_JTTY_ATOM_TEXT5 ?
        1 :
        0;
    key = 100 * atom->kind + 2 * atom->subtype + atom->role;
    best_key = 100 * dp->choice[ipos - 1].kind +
        2 * dp->choice[ipos - 1].subtype +
        dp->choice[ipos - 1].role;
    if (cost == dp->dp[ipos]) {
        if (rank > best_rank)
            return;
        if (rank == best_rank) {
            if (next < dp->successor[ipos - 1])
                return;
            if (next == dp->successor[ipos - 1] &&
                key >= best_key)
                return;
        }
    }
    dp->dp[ipos] = cost;
    dp->successor[ipos - 1] = next;
    dp->choice[ipos - 1] = *atom;
}

static void jtty_offer(jtty_dp_t *dp, int ipos,
    const wsjtx_jttyatom_t *atom)
{
    wsjtx_jttyatom_t decoded;
    char frame[WSJTX_JTTY_FRAME_BITS + 1];
    char rendered[WSJTX_JTTY_MSG_LEN + 1];
    int length, last, next, eom;

    if (!wsjtx_jttycode_pack_atom(dp->c, atom, 0, frame))
        return;
    if (!wsjtx_jttycode_unpack_atom(dp->c, frame, &decoded,
            &eom))
        return;
    if (!wsjtx_jttycode_render_atom(dp->c, &decoded,
            rendered))
        return;
    length = (int)strlen(rendered);
    while (length > 0 && rendered[length - 1] == ' ')
        length--;
    if (length == 0)
        return;
    last = ipos + length - 1;
    if (last > dp->n)
        return;
    if (memcmp(dp->msg + ipos - 1, rendered,
            (size_t)length) != 0)
        return;
    next = dp->n + 1;
    if (last < dp->n) {
        if (dp->msg[last] != ' ')
            return;
        next = last + 2;
    }
    jtty_consider(dp, ipos, atom, next);
}

static void jtty_try_compact(jtty_dp_t *dp, int ipos)
{
    char words[3][WSJTX_JTTY_MSG_LEN + 1];
    int first, last, nwords, j;

    memset(words, 0, sizeof(words));
    first = ipos;
    nwords = 0;
    for (j = 0; j < 3; j++) {
        char *sp;

        if (first > dp->n)
            break;
        sp = strchr(dp->msg + first - 1, ' ');
        if (sp == NULL || sp - dp->msg >= dp->n)
            last = dp->n;
        else
            last = first + (int)(sp - (dp->msg + first - 1)) -
                1;
        nwords = j + 1;
        memcpy(words[j], dp->msg + first - 1,
            (size_t)(last - first + 1));
        first = last + 2;
    }
    for (j = 0; j < nwords; j++) {
        int action;

        if ((int)strlen(words[j]) > WSJTX_JTTY_TEXT_LEN)
            continue;
        for (action = WSJTX_JTTY_CALL_CQ;
            action <= WSJTX_JTTY_CALL_TU_NOW; action++) {
            wsjtx_jttyatom_t atom;

            atom.kind = WSJTX_JTTY_ATOM_CALL;
            atom.subtype = action;
            atom.role = JTTY_ROLE_FIELD_ONLY;
            atom.value = 0;
            atom.value2 = 0;
            jtty_copy(atom.text, words[j], strlen(words[j]));
            jtty_offer(dp, ipos, &atom);
        }
    }
    for (j = 0; j < 18; j++) {
        wsjtx_jttyatom_t atom;

        atom.kind = WSJTX_JTTY_ATOM_CONTROL;
        atom.subtype = j;
        atom.role = JTTY_ROLE_FIELD_ONLY;
        atom.value = 0;
        atom.value2 = 0;
        atom.text[0] = '\0';
        jtty_offer(dp, ipos, &atom);
    }
    {
        int role;

        for (role = JTTY_ROLE_FIELD_ONLY;
            role <= JTTY_ROLE_FULL; role++) {
            int field = 1;
            int length, value;

            if (role == JTTY_ROLE_FULL) {
                if (strcmp(words[0], "599") != 0 ||
                    nwords < 2)
                    continue;
                field = 2;
            }
            length = (int)strlen(words[field - 1]);
            if (jtty_decimal_value(words[field - 1], &value)) {
                wsjtx_jttyatom_t atom;

                atom.kind = WSJTX_JTTY_ATOM_EXCH_NUM;
                atom.subtype = JTTY_NUM_GENERIC;
                atom.role = role;
                atom.value = value;
                atom.value2 = 0;
                atom.text[0] = '\0';
                jtty_offer(dp, ipos, &atom);
                if (role == JTTY_ROLE_FULL &&
                    dp->profile == WSJTX_JTTY_EXCHANGE_RTTY) {
                    atom.subtype = JTTY_NUM_SERIAL;
                    jtty_offer(dp, ipos, &atom);
                }
            }
            if (length == 4) {
                wsjtx_jttyatom_t atom;

                atom.kind = WSJTX_JTTY_ATOM_GRID4;
                atom.subtype = 0;
                atom.role = role;
                atom.value = 0;
                atom.value2 = 0;
                jtty_copy(atom.text, words[field - 1],
                    strlen(words[field - 1]));
                jtty_offer(dp, ipos, &atom);
            }
            if (role != JTTY_ROLE_FULL || length < 2 ||
                length > 3)
                continue;
            if (strchr("ABCDEFGHIJKLMNOPQRSTUVWXYZ",
                    words[field - 1][0]) == NULL &&
                strchr("ABCDEFGHIJKLMNOPQRSTUVWXYZ",
                    words[field - 1][1]) == NULL &&
                (length < 3 ||
                    strchr("ABCDEFGHIJKLMNOPQRSTUVWXYZ",
                        words[field - 1][2]) == NULL))
                continue;
            {
                wsjtx_jttyatom_t atom;

                atom.kind = WSJTX_JTTY_ATOM_EXCH_LOC;
                atom.subtype = JTTY_LOC_QTH;
                atom.role = role;
                atom.value = 0;
                atom.value2 = 0;
                jtty_copy(atom.text, words[field - 1],
                    strlen(words[field - 1]));
                jtty_offer(dp, ipos, &atom);
                if (dp->profile == WSJTX_JTTY_EXCHANGE_RTTY) {
                    atom.subtype = JTTY_LOC_STATE_PROVINCE;
                    jtty_offer(dp, ipos, &atom);
                }
            }
        }
    }
    {
        int length = (int)strlen(words[0]);
        int value, numeric, section_index;

        if (nwords < 2 || length < 2 || length > 3)
            return;
        {
            char num[WSJTX_JTTY_MSG_LEN + 1];

            memcpy(num, words[0], (size_t)(length - 1));
            num[length - 1] = '\0';
            numeric = jtty_decimal_value(num, &value);
        }
        if (!numeric)
            return;
        section_index = jtty_section_index(words[1]);
        {
            wsjtx_jttyatom_t atom;

            atom.kind = WSJTX_JTTY_ATOM_EXCH_PAIR;
            atom.subtype = JTTY_PAIR_CLASS_SECTION;
            atom.role = JTTY_ROLE_FIELD_ONLY;
            atom.value = value;
            atom.value2 = section_index;
            atom.text[0] = words[0][length - 1];
            atom.text[1] = '\0';
            jtty_offer(dp, ipos, &atom);
        }
    }
}

int wsjtx_jttycode_pack(wsjtx_jttycode_t *c, char *msg,
    int profile, int is_final,
    char frames[WSJTX_JTTY_MAX_FRAMES]
        [WSJTX_JTTY_FRAME_BITS + 1],
    int starts[WSJTX_JTTY_MAX_FRAMES])
{
    jtty_dp_t dp;
    wsjtx_jttyatom_t atoms[WSJTX_JTTY_MAX_FRAMES];
    int ipos, inext, i, natoms;

    dp.c = c;
    jtty_normalize(msg, dp.msg);
    jtty_copy(msg, dp.msg, strlen(dp.msg));
    for (i = 0; i < WSJTX_JTTY_MAX_FRAMES; i++) {
        memset(frames[i], ' ', WSJTX_JTTY_FRAME_BITS);
        frames[i][WSJTX_JTTY_FRAME_BITS] = '\0';
        starts[i] = 0;
    }
    if (profile < WSJTX_JTTY_EXCHANGE_UNKNOWN ||
        profile > WSJTX_JTTY_EXCHANGE_RTTY)
        return -1;
    dp.profile = profile;
    if (profile == WSJTX_JTTY_EXCHANGE_RTTY) {
        if (!jtty_normalize_serials(c, dp.msg))
            return -1;
    }
    jtty_copy(msg, dp.msg, strlen(dp.msg));
    dp.n = (int)strlen(dp.msg);
    if (dp.n <= 0)
        return 0;
    for (i = 0; i < 81; i++)
        dp.dp[i] = 999;
    for (i = 0; i < 80; i++) {
        dp.successor[i] = 0;
        dp.choice[i].kind = -1;
        dp.choice[i].subtype = 0;
        dp.choice[i].role = JTTY_ROLE_FIELD_ONLY;
        dp.choice[i].value = 0;
        dp.choice[i].value2 = 0;
        dp.choice[i].text[0] = '\0';
    }
    dp.dp[dp.n + 1] = 0;
    for (ipos = dp.n; ipos >= 1; ipos--) {
        wsjtx_jttyatom_t text5;
        int m;

        inext = dp.n + 1 < ipos + 5 ? dp.n + 1 : ipos + 5;
        text5.kind = WSJTX_JTTY_ATOM_TEXT5;
        text5.subtype = 0;
        text5.role = JTTY_ROLE_FIELD_ONLY;
        text5.value = 0;
        text5.value2 = 0;
        m = inext - ipos;
        memcpy(text5.text, dp.msg + ipos - 1, (size_t)m);
        text5.text[m] = '\0';
        jtty_consider(&dp, ipos, &text5, inext);
        if (ipos > 1) {
            if (dp.msg[ipos - 2] != ' ')
                continue;
        }
        jtty_try_compact(&dp, ipos);
    }
    if (dp.dp[1] > WSJTX_JTTY_MAX_FRAMES)
        return -1;
    ipos = 1;
    natoms = 0;
    while (ipos <= dp.n) {
        atoms[natoms] = dp.choice[ipos - 1];
        starts[natoms] = ipos;
        natoms++;
        ipos = dp.successor[ipos - 1];
    }
    for (i = 0; i < natoms; i++) {
        int eom = (i == natoms - 1) && is_final;

        if (!wsjtx_jttycode_pack_atom(c, &atoms[i], eom,
                frames[i])) {
            for (i = 0; i < WSJTX_JTTY_MAX_FRAMES; i++) {
                memset(frames[i], ' ',
                    WSJTX_JTTY_FRAME_BITS);
                frames[i][WSJTX_JTTY_FRAME_BITS] = '\0';
            }
            return -1;
        }
    }
    return natoms;
}

int wsjtx_jttycode_unpack(wsjtx_jttycode_t *c,
    const char frames[WSJTX_JTTY_MAX_FRAMES]
        [WSJTX_JTTY_FRAME_BITS + 1],
    int nframes, char *msg, int *trailing_sep,
    int *is_last_frame, int *source_valid)
{
    wsjtx_jttyatom_t atom;
    char rendered[WSJTX_JTTY_MSG_LEN + 1];
    int all_valid, last_frame_sep, last_frame_flag;
    int k = 1;
    int iframe, n;

    memset(msg, ' ', WSJTX_JTTY_MSG_LEN);
    msg[WSJTX_JTTY_MSG_LEN] = '\0';
    last_frame_sep = 0;
    last_frame_flag = 0;
    all_valid = nframes >= 1 &&
        nframes <= WSJTX_JTTY_MAX_FRAMES;
    n = nframes < 0 ? 0 : nframes;
    if (n > WSJTX_JTTY_MAX_FRAMES)
        n = WSJTX_JTTY_MAX_FRAMES;
    for (iframe = 0; iframe < n; iframe++) {
        int frame_eom;

        last_frame_sep = 0;
        last_frame_flag = 0;
        if (!wsjtx_jttycode_unpack_atom(c, frames[iframe],
                &atom, &frame_eom)) {
            all_valid = 0;
            continue;
        }
        if (!wsjtx_jttycode_render_atom(c, &atom, rendered)) {
            all_valid = 0;
            continue;
        }
        last_frame_flag = frame_eom;
        if (atom.kind == WSJTX_JTTY_ATOM_TEXT5) {
            uint64_t n30;
            int j;

            n30 = jtty_read_bits(frames[iframe], 30);
            for (j = 0; j < 5; j++) {
                char ch = jtty_alphabet[(n30 >>
                        (6 * (4 - j))) & 63];

                if (ch == ' ')
                    ch = '~';
                if (k <= WSJTX_JTTY_MSG_LEN)
                    msg[k - 1] = ch;
                k++;
            }
        } else {
            int m = (int)strlen(rendered);
            int j;

            while (m > 0 && rendered[m - 1] == ' ')
                m--;
            for (j = 0; j < m; j++) {
                if (k <= WSJTX_JTTY_MSG_LEN)
                    msg[k - 1] = rendered[j];
                k++;
            }
            k++;
            last_frame_sep = 1;
        }
    }
    {
        int m = k - 1;

        if (m > WSJTX_JTTY_MSG_LEN)
            m = WSJTX_JTTY_MSG_LEN;
        while (m > 0 && msg[m - 1] == ' ')
            m--;
        msg[m] = '\0';
    }
    *trailing_sep = last_frame_sep;
    *is_last_frame = last_frame_flag && all_valid;
    *source_valid = all_valid;
    return all_valid;
}
