// Copyright (c) Charles J. Cliffe
// SPDX-License-Identifier: GPL-2.0+
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/js8msg.h>
#include <wsjtx/js8frame.h>
#include <wsjtx/js8match.h>
#include <wsjtx/js8text.h>

#define NBASEGRID 32400u
#define NUSERGRID 32410u
#define NMAXGRID 32767u

const char *wsjtx_js8msg_frame_type_str(int type)
{
    static const char *names[] = {
        "FrameHeartbeat",
        "FrameCompound",
        "FrameCompoundDirected",
        "FrameDirected",
        "FrameData",
        "FrameUnknown",
        "FrameDataCompressed",
    };

    if (type < 0 || type > 6)
        return "FrameUnknown";
    return names[type];
}

/* Uppercase fold with the ten non-ASCII BMP units whose
 * uppercase lands in ASCII, measured across the BMP. */
static int fold_call_unit(uint16_t u, char *out)
{
    if (u < 0x80) {
        char c = (char)u;

        if (c >= 'a' && c <= 'z')
            c = (char)(c - 'a' + 'A');
        out[0] = c;
        return 1;
    }
    switch (u) {
    case 0x00DF:
        out[0] = 'S';
        out[1] = 'S';
        return 2;
    case 0x0131:
        out[0] = 'I';
        return 1;
    case 0x017F:
        out[0] = 'S';
        return 1;
    case 0xFB00:
        out[0] = 'F';
        out[1] = 'F';
        return 2;
    case 0xFB01:
        out[0] = 'F';
        out[1] = 'I';
        return 2;
    case 0xFB02:
        out[0] = 'F';
        out[1] = 'L';
        return 2;
    case 0xFB03:
        out[0] = 'F';
        out[1] = 'F';
        out[2] = 'I';
        return 3;
    case 0xFB04:
        out[0] = 'F';
        out[1] = 'F';
        out[2] = 'L';
        return 3;
    case 0xFB05:
    case 0xFB06:
        out[0] = 'S';
        out[1] = 'T';
        return 2;
    default:
        return 0;
    }
}

static char *fold_call(const uint16_t *in, size_t n)
{
    /* FB03/FB04 expand one unit to three bytes. Remaining
     * non-ASCII folds to a pattern-breaking byte since
     * packCallsign matches the raw uppercased string. */
    char *out = (char *)malloc(3 * n + 1);
    size_t a = 0, b = n, i, o = 0;

    if (!out)
        return NULL;
    while (a < b && wsjtx_js8f_isspace_unit(in[a]))
        a++;
    while (b > a && wsjtx_js8f_isspace_unit(in[b - 1]))
        b--;
    for (i = a; i < b; i++) {
        char tmp[3];
        int k, m = fold_call_unit(in[i], tmp);

        if (m == 0) {
            out[o++] = '?';
        } else {
            for (k = 0; k < m; k++)
                out[o++] = tmp[k];
        }
    }
    out[o] = 0;
    return out;
}

static int in_an50_set(unsigned u)
{
    return (u >= 'A' && u <= 'Z') ||
        (u >= '0' && u <= '9') || u == '/' ||
        u == ' ' || u == '@';
}

static char *fold_an50(const uint16_t *in, size_t n)
{
    char *out = (char *)malloc(n + 1);
    size_t i, o = 0;

    if (!out)
        return NULL;
    for (i = 0; i < n; i++) {
        if (in[i] < 0x80 && in_an50_set(in[i]))
            out[o++] = (char)in[i];
    }
    out[o] = 0;
    return out;
}

/* Captures hold ASCII; other units map through the low byte
 * where downstream filters treat them like any miss. */
static void span_bytes(const uint16_t *in,
    wsjtx_js8m_span_t sp, char *out, size_t cap)
{
    int k, n = 0;

    if (cap == 0)
        return;
    if (sp.at >= 0 && sp.n > 0)
        n = sp.n;
    if ((size_t)n + 1 > cap)
        n = (int)cap - 1;
    for (k = 0; k < n; k++)
        out[k] = (char)(in[sp.at + k] & 0xFF);
    out[n] = 0;
}

static void trim_span(const uint16_t *in,
    wsjtx_js8m_span_t sp, int *at, int *n)
{
    int a, b;

    if (sp.at < 0) {
        *at = 0;
        *n = 0;
        return;
    }
    a = sp.at;
    b = sp.at + sp.n;
    while (a < b && wsjtx_js8f_isspace_unit(in[a]))
        a++;
    while (b > a && wsjtx_js8f_isspace_unit(in[b - 1]))
        b--;
    *at = a;
    *n = b - a;
}

static int has_space(const char *s)
{
    size_t i;

    for (i = 0; s[i] != 0; i++) {
        if (s[i] == ' ')
            return 1;
    }
    return 0;
}

/* bitsToInt over a whole container keeps the low 64 bits. */
static uint64_t bits_last64(const uint8_t *bits,
    size_t total)
{
    size_t start = total > 64 ? total - 64 : 0;

    return wsjtx_js8t_bits_to_int_at(bits, total, start,
        total - start);
}

int wsjtx_js8msg_pack_frame(const char *call, int type,
    unsigned num, unsigned bits3, char *frame)
{
    uint8_t flag = (uint8_t)type;
    uint16_t n = (uint16_t)num;
    uint64_t packed;
    uint16_t packed_11;
    uint8_t packed_8;
    uint8_t bits[72];
    int nf, nc, nn;

    if (flag == WSJTX_JS8MSG_FRAME_DATA ||
        flag == WSJTX_JS8MSG_FRAME_DIRECTED) {
        frame[0] = 0;
        return 0;
    }
    packed = wsjtx_js8f_pack_an50(call);
    if (!packed) {
        frame[0] = 0;
        return 0;
    }
    packed_11 = (uint16_t)((n & 0xFFE0u) >> 5);
    packed_8 = (uint8_t)(((n & 0x1Fu) << 3) |
        (uint8_t)bits3);
    nf = wsjtx_js8t_int_to_bits(flag, 3, bits, sizeof(bits));
    nc = wsjtx_js8t_int_to_bits(packed, 50, bits + nf,
        sizeof(bits) - (size_t)nf);
    nn = wsjtx_js8t_int_to_bits(packed_11, 11,
        bits + nf + nc, sizeof(bits) - (size_t)(nf + nc));
    wsjtx_js8f_pack72(bits_last64(bits,
        (size_t)(nf + nc + nn)), packed_8, frame, 13);
    return 1;
}

int wsjtx_js8msg_unpack_frame(const char *frame,
    wsjtx_js8msg_frame_t *out)
{
    uint8_t rem = 0;
    uint64_t v;
    uint8_t bits[64];
    unsigned flag;
    uint64_t call;

    memset(out, 0, sizeof(*out));
    if (strlen(frame) < 12 || has_space(frame))
        return 0;
    v = wsjtx_js8f_unpack72(frame, &rem);
    wsjtx_js8t_int_to_bits(v, 64, bits, sizeof(bits));
    flag = (unsigned)wsjtx_js8t_bits_to_int_at(bits, 64,
        0, 3);
    if (flag == WSJTX_JS8MSG_FRAME_DATA ||
        flag == WSJTX_JS8MSG_FRAME_DIRECTED)
        return 0;
    call = wsjtx_js8t_bits_to_int_at(bits, 64, 3, 50);
    out->num = (unsigned)(wsjtx_js8t_bits_to_int_at(bits,
        64, 53, 11) << 5) | (unsigned)(rem >> 3);
    out->bits3 = (unsigned)(rem & 7);
    out->type = (int)flag;
    out->nparts = 2;
    wsjtx_js8f_unpack_an50(call, out->call,
        sizeof(out->call));
    return 1;
}

static unsigned cq_rev(const char *s)
{
    static const struct {
        const char *s;
        unsigned v;
    } tab[] = {
        { "CQ CQ CQ", 0 }, { "CQ DX", 1 },
        { "CQ QRP", 2 }, { "CQ CONTEST", 3 },
        { "CQ FIELD", 4 }, { "CQ FD", 5 },
        { "CQ CQ", 6 }, { "CQ", 7 },
    };
    size_t k;

    for (k = 0; k < sizeof(tab) / sizeof(tab[0]); k++) {
        if (strcmp(s, tab[k].s) == 0)
            return tab[k].v;
    }
    return 0;
}

int wsjtx_js8msg_pack_heartbeat(const uint16_t *text,
    size_t ntext, const uint16_t *mycall, size_t nmycall,
    char *frame, int *n)
{
    wsjtx_js8m_heartbeat_t m;
    char type[16];
    char grid[8];
    unsigned extra, cq;
    int is_alt, ok;
    char *folded;

    frame[0] = 0;
    if (!wsjtx_js8m_match_heartbeat(text, ntext, &m)) {
        *n = 0;
        return 0;
    }
    if (nmycall == 0) {
        *n = 0;
        return 0;
    }
    span_bytes(text, m.type, type, sizeof(type));
    is_alt = wsjtx_js8f_starts_with_cq(type);
    /* The capture only holds valid grids, so the extra
     * grid check always passes. */
    if (m.grid.n > 0 && m.grid.at >= 0) {
        span_bytes(text, m.grid, grid, sizeof(grid));
        extra = wsjtx_js8f_pack_grid(grid);
    } else {
        extra = NMAXGRID;
    }
    cq = is_alt ? cq_rev(type) : 0;
    if (is_alt)
        extra |= 0x8000u;
    folded = fold_an50(mycall, nmycall);
    if (!folded) {
        *n = 0;
        return 0;
    }
    ok = wsjtx_js8msg_pack_frame(folded,
        WSJTX_JS8MSG_FRAME_HEARTBEAT, extra, cq, frame);
    free(folded);
    if (!ok) {
        *n = 0;
        return 0;
    }
    *n = m.len;
    return 1;
}

int wsjtx_js8msg_unpack_heartbeat(const char *frame,
    wsjtx_js8msg_hb_t *out)
{
    wsjtx_js8msg_frame_t fr;

    memset(out, 0, sizeof(*out));
    if (!wsjtx_js8msg_unpack_frame(frame, &fr) ||
        fr.type != WSJTX_JS8MSG_FRAME_HEARTBEAT)
        return 0;
    memcpy(out->call, fr.call, sizeof(out->call));
    out->type = fr.type;
    out->bits3 = fr.bits3;
    out->nparts = 3;
    wsjtx_js8f_unpack_grid((uint16_t)(fr.num & 0x7FFFu),
        out->grid, sizeof(out->grid));
    out->is_alt = (fr.num & 0x8000u) != 0;
    return 1;
}

int wsjtx_js8msg_pack_compound(const uint16_t *text,
    size_t ntext, char *frame, int *n)
{
    wsjtx_js8m_compound_t m;
    char *folded;
    int type = WSJTX_JS8MSG_FRAME_COMPOUND;
    unsigned extra = NMAXGRID;
    int ok;

    frame[0] = 0;
    if (!wsjtx_js8m_match_compound(text, ntext, &m) ||
        m.call.n == 0 || m.call.at < 0) {
        *n = 0;
        return 0;
    }
    if (m.cmd.n > 0 && m.cmd.at >= 0) {
        char *cmd = (char *)malloc((size_t)m.cmd.n + 1);

        if (!cmd) {
            *n = 0;
            return 0;
        }
        span_bytes(text, m.cmd, cmd, (size_t)m.cmd.n + 1);
        if (wsjtx_js8f_is_cmd_allowed(cmd)) {
            int at, nn, dummy = 0, found = 0, k;
            char *num;
            int id;

            trim_span(text, m.num, &at, &nn);
            num = (char *)malloc((size_t)nn + 1);
            if (!num) {
                free(cmd);
                *n = 0;
                return 0;
            }
            for (k = 0; k < nn; k++)
                num[k] = (char)(text[at + k] & 0xFF);
            num[nn] = 0;
            id = wsjtx_js8f_cmd_id(cmd, &found);
            extra = NUSERGRID + wsjtx_js8f_pack_cmd(
                (uint8_t)id,
                wsjtx_js8f_pack_num(num, &dummy),
                &dummy);
            free(num);
            type = WSJTX_JS8MSG_FRAME_COMPOUND_DIRECTED;
        }
        free(cmd);
    } else if (m.grid.n > 0 && m.grid.at >= 0) {
        char *grid = (char *)malloc((size_t)m.grid.n + 1);

        if (!grid) {
            *n = 0;
            return 0;
        }
        span_bytes(text, m.grid, grid, sizeof(grid));
        extra = wsjtx_js8f_pack_grid(grid);
        free(grid);
    }
    folded = fold_an50(text + m.call.at, (size_t)m.call.n);
    if (!folded) {
        *n = 0;
        return 0;
    }
    ok = wsjtx_js8msg_pack_frame(folded, type, extra, 0,
        frame);
    free(folded);
    *n = m.len;
    return ok;
}

int wsjtx_js8msg_unpack_compound(const char *frame,
    wsjtx_js8msg_cp_t *out)
{
    wsjtx_js8msg_frame_t fr;
    char grid[8];

    memset(out, 0, sizeof(*out));
    if (!wsjtx_js8msg_unpack_frame(frame, &fr) ||
        (fr.type != WSJTX_JS8MSG_FRAME_COMPOUND &&
        fr.type != WSJTX_JS8MSG_FRAME_COMPOUND_DIRECTED))
        return 0;
    memcpy(out->call, fr.call, sizeof(out->call));
    out->type = fr.type;
    out->bits3 = fr.bits3;
    out->nparts = 2;
    if (fr.num >= NMAXGRID)
        return 1;
    if (fr.num <= NBASEGRID) {
        wsjtx_js8f_unpack_grid((uint16_t)fr.num, grid,
            sizeof(grid));
        snprintf(out->extra, sizeof(out->extra), " %s",
            grid);
        out->nparts = 3;
        return 1;
    }
    if (fr.num >= NUSERGRID) {
        uint8_t n2 = 0;
        const char *s;
        uint8_t id = wsjtx_js8f_unpack_cmd(
            (uint8_t)(fr.num - NUSERGRID), &n2);

        s = wsjtx_js8f_cmd_str(id);
        snprintf(out->extra, sizeof(out->extra), "%s", s);
        out->nparts = 3;
        if (wsjtx_js8f_is_snr_cmd(s)) {
            wsjtx_js8f_format_snr((int)n2 - 31, out->snr,
                sizeof(out->snr));
            out->nparts = 4;
        }
    }
    return 1;
}

static int units_equal(const uint16_t *a, size_t na,
    const uint16_t *b, size_t nb)
{
    size_t k;

    if (na != nb)
        return 0;
    for (k = 0; k < na; k++) {
        if (a[k] != b[k])
            return 0;
    }
    return 1;
}

static char *trimmed_bytes(const uint16_t *in,
    wsjtx_js8m_span_t sp)
{
    int at, nn, k;
    char *out;

    trim_span(in, sp, &at, &nn);
    out = (char *)malloc((size_t)nn + 1);
    if (!out)
        return NULL;
    for (k = 0; k < nn; k++)
        out[k] = (char)(in[at + k] & 0xFF);
    out[nn] = 0;
    return out;
}

int wsjtx_js8msg_pack_directed(const uint16_t *text,
    size_t ntext, const uint16_t *mycall, size_t nmycall,
    char *frame, char *to, int *to_compound, char *cmd,
    char *num, int *n)
{
    wsjtx_js8m_directed_t m;
    char *to_bytes, *cmd_bytes, *num_bytes, *cmd_trim;
    char *from_str, *to_str;
    int compound, num_ok = 0, portable_from = 0;
    int portable_to = 0, found = 0, cmd_id = 0;
    int from_folded = 0;
    uint32_t packed_from, packed_to;
    uint8_t inum, packed_extra;
    uint8_t bits[72];
    int nf, nr, nt, nc;
    char cmd_out[32];

    frame[0] = 0;
    if (!wsjtx_js8m_match_directed(text, ntext, &m)) {
        *n = 0;
        return 0;
    }
    if (m.call.n == 0 || m.call.at < 0 ||
        m.cmd.n == 0 || m.cmd.at < 0) {
        *n = 0;
        return 0;
    }
    to_bytes = (char *)malloc((size_t)m.call.n + 1);
    cmd_bytes = (char *)malloc((size_t)m.cmd.n + 1);
    num_bytes = (char *)malloc((size_t)m.num.n + 1);
    if (!to_bytes || !cmd_bytes || !num_bytes) {
        free(to_bytes);
        free(cmd_bytes);
        free(num_bytes);
        *n = 0;
        return 0;
    }
    span_bytes(text, m.call, to_bytes,
        (size_t)m.call.n + 1);
    span_bytes(text, m.cmd, cmd_bytes,
        (size_t)m.cmd.n + 1);
    span_bytes(text, m.num, num_bytes,
        (size_t)m.num.n + 1);
    if (units_equal(text + m.call.at, (size_t)m.call.n,
        mycall, nmycall) ||
        !wsjtx_js8m_is_valid_call(text + m.call.at,
        (size_t)m.call.n, &compound)) {
        free(to_bytes);
        free(cmd_bytes);
        free(num_bytes);
        *n = 0;
        return 0;
    }
    /* Valid calls fit the pattern bounds. */
    if (m.call.n > 15 || m.cmd.n > 31 || m.num.n > 7) {
        free(to_bytes);
        free(cmd_bytes);
        free(num_bytes);
        *n = 0;
        return 0;
    }
    snprintf(to, 16, "%s", to_bytes);
    *to_compound = compound;
    cmd_trim = trimmed_bytes(text, m.cmd);
    if (!cmd_trim) {
        free(to_bytes);
        free(cmd_bytes);
        free(num_bytes);
        *n = 0;
        return 0;
    }
    if (!wsjtx_js8f_is_cmd_allowed(cmd_bytes) &&
        !wsjtx_js8f_is_cmd_allowed(cmd_trim)) {
        free(to_bytes);
        free(cmd_bytes);
        free(num_bytes);
        free(cmd_trim);
        *n = 0;
        return 0;
    }
    if (compound) {
        to_str = (char *)"<....>";
    } else {
        to_str = fold_call(text + m.call.at,
            (size_t)m.call.n);
        if (!to_str) {
            free(to_bytes);
            free(cmd_bytes);
            free(num_bytes);
            free(cmd_trim);
            *n = 0;
            return 0;
        }
    }
    {
        char *num_trim = trimmed_bytes(text, m.num);

        if (!num_trim) {
            free(to_bytes);
            free(cmd_bytes);
            free(num_bytes);
            free(cmd_trim);
            if (!compound)
                free(to_str);
            *n = 0;
            return 0;
        }
        inum = wsjtx_js8f_pack_num(num_trim, &num_ok);
        free(num_trim);
    }
    if (num_ok)
        snprintf(num, 8, "%s", num_bytes);
    if (wsjtx_js8m_is_compound_call(mycall, nmycall)) {
        from_str = (char *)"<....>";
    } else {
        from_str = fold_call(mycall, nmycall);
        if (!from_str) {
            free(to_bytes);
            free(cmd_bytes);
            free(num_bytes);
            free(cmd_trim);
            if (!compound)
                free(to_str);
            *n = 0;
            return 0;
        }
        from_folded = 1;
    }
    packed_from = wsjtx_js8f_pack_call(from_str,
        &portable_from);
    packed_to = wsjtx_js8f_pack_call(to_str, &portable_to);
    if (packed_from == 0 || packed_to == 0) {
        free(to_bytes);
        free(cmd_bytes);
        free(num_bytes);
        free(cmd_trim);
        if (!compound)
            free(to_str);
        if (from_folded)
            free(from_str);
        *n = 0;
        return 0;
    }
    cmd_out[0] = 0;
    found = 0;
    cmd_id = wsjtx_js8f_cmd_id(cmd_bytes, &found);
    if (found)
        snprintf(cmd_out, sizeof(cmd_out), "%s", cmd_bytes);
    found = 0;
    {
        int id2 = wsjtx_js8f_cmd_id(cmd_trim, &found);

        if (found) {
            snprintf(cmd_out, sizeof(cmd_out), "%s",
                cmd_trim);
            cmd_id = id2;
        }
    }
    free(cmd_trim);
    packed_extra = (uint8_t)(((unsigned)portable_from << 7) +
        ((unsigned)portable_to << 6) + inum);
    nf = wsjtx_js8t_int_to_bits(WSJTX_JS8MSG_FRAME_DIRECTED,
        3, bits, sizeof(bits));
    nr = wsjtx_js8t_int_to_bits(packed_from, 28,
        bits + nf, sizeof(bits) - (size_t)nf);
    nt = wsjtx_js8t_int_to_bits(packed_to, 28,
        bits + nf + nr, sizeof(bits) - (size_t)(nf + nr));
    nc = wsjtx_js8t_int_to_bits(
        (uint64_t)((uint8_t)cmd_id % 32), 5,
        bits + nf + nr + nt,
        sizeof(bits) - (size_t)(nf + nr + nt));
    wsjtx_js8f_pack72(bits_last64(bits,
        (size_t)(nf + nr + nt + nc)), packed_extra, frame,
        13);
    {
        /* Table keys fit; longer inputs cannot be found. */
        size_t L = strlen(cmd_out);

        if (L >= 20)
            L = 19;
        memcpy(cmd, cmd_out, L);
        cmd[L] = 0;
    }
    *n = m.len;
    free(to_bytes);
    free(cmd_bytes);
    free(num_bytes);
    if (!compound)
        free(to_str);
    if (from_folded)
        free(from_str);
    return 1;
}

int wsjtx_js8msg_unpack_directed(const char *frame,
    wsjtx_js8msg_dr_t *out)
{
    uint8_t extra = 0;
    uint64_t v;
    uint8_t bits[64];
    unsigned flag;
    uint32_t from, to;
    unsigned cmd5;
    int portable_from, portable_to;
    const char *s;

    memset(out, 0, sizeof(*out));
    if (strlen(frame) < 12 || has_space(frame))
        return 0;
    v = wsjtx_js8f_unpack72(frame, &extra);
    wsjtx_js8t_int_to_bits(v, 64, bits, sizeof(bits));
    flag = (unsigned)wsjtx_js8t_bits_to_int_at(bits, 64,
        0, 3);
    if (flag != WSJTX_JS8MSG_FRAME_DIRECTED)
        return 0;
    from = (uint32_t)wsjtx_js8t_bits_to_int_at(bits, 64,
        3, 28);
    to = (uint32_t)wsjtx_js8t_bits_to_int_at(bits, 64, 31,
        28);
    cmd5 = (unsigned)wsjtx_js8t_bits_to_int_at(bits, 64,
        59, 5);
    portable_from = ((extra >> 7) & 1) == 1;
    portable_to = ((extra >> 6) & 1) == 1;
    extra = (uint8_t)(extra % 64);
    wsjtx_js8f_unpack_call(from, portable_from, out->from,
        sizeof(out->from));
    wsjtx_js8f_unpack_call(to, portable_to, out->to,
        sizeof(out->to));
    s = wsjtx_js8f_cmd_str((int)(cmd5 % 32));
    snprintf(out->cmd, sizeof(out->cmd), "%s", s);
    out->type = WSJTX_JS8MSG_FRAME_DIRECTED;
    out->nparts = 3;
    if (extra != 0) {
        if (wsjtx_js8f_is_snr_cmd(s)) {
            wsjtx_js8f_format_snr((int)extra - 31,
                out->num, sizeof(out->num));
        } else {
            snprintf(out->num, sizeof(out->num), "%d",
                (int)extra - 31);
        }
        out->has_num = 1;
        out->nparts = 4;
    }
    return 1;
}

static void pad_bits(uint8_t *bits, int len)
{
    int k, pad = 72 - len;

    for (k = 0; k < pad; k++)
        bits[len + k] = k == 0 ? 0 : 1;
}

static void finish_frame(uint8_t *bits, char *frame)
{
    uint64_t v = wsjtx_js8t_bits_to_int_at(bits, 72, 0,
        64);
    uint8_t rem = (uint8_t)wsjtx_js8t_bits_to_int_at(bits,
        72, 64, 8);

    wsjtx_js8f_pack72(v, rem, frame, 13);
}

static int pack_huff(const uint16_t *in, size_t n,
    char *frame, int *chars)
{
    wsjtx_js8t_huff_pair_t *pairs = NULL;
    uint8_t bits[72];
    int len = 2, i = 0, npairs = 0, k, j;
    size_t u;

    for (u = 0; u < n; u++) {
        if (!wsjtx_js8t_is_huff_input(in[u])) {
            *chars = 0;
            frame[0] = 0;
            return 0;
        }
    }
    if (n > 0) {
        pairs = (wsjtx_js8t_huff_pair_t *)malloc(n *
            sizeof(*pairs));
        if (!pairs) {
            *chars = 0;
            frame[0] = 0;
            return 0;
        }
        npairs = wsjtx_js8t_huff_encode(in, n, pairs,
            (int)n);
        if (npairs > (int)n)
            npairs = (int)n;
        if (npairs < 0)
            npairs = 0;
    }
    bits[0] = 1;
    bits[1] = 0;
    for (k = 0; k < npairs; k++) {
        if (pairs[k].nbits < 0 || pairs[k].nbits > 8 ||
            len + pairs[k].nbits >= 72)
            break;
        for (j = 0; j < pairs[k].nbits; j++)
            bits[len + j] = pairs[k].bits[j];
        len += pairs[k].nbits;
        i += pairs[k].chars;
    }
    free(pairs);
    pad_bits(bits, len);
    finish_frame(bits, frame);
    *chars = i;
    return 1;
}

static int pack_compressed(const uint16_t *in, size_t n,
    int prefix, char *frame, int *chars)
{
    wsjtx_js8t_jsc_pair_t *pairs = NULL;
    uint8_t bits[72];
    int len = 0, i = 0, npairs = 0, k, j;

    if (n > 0) {
        pairs = (wsjtx_js8t_jsc_pair_t *)malloc(n *
            sizeof(*pairs));
        if (!pairs) {
            *chars = 0;
            frame[0] = 0;
            return 0;
        }
        npairs = wsjtx_js8t_jsc_compress(in, n, pairs,
            (int)n);
        if (npairs > (int)n)
            npairs = (int)n;
        if (npairs < 0)
            npairs = 0;
    }
    if (prefix) {
        bits[0] = 1;
        bits[1] = 1;
        len = 2;
    }
    for (k = 0; k < npairs; k++) {
        if (pairs[k].nbits < 0 || pairs[k].nbits > 32 ||
            len + pairs[k].nbits >= 72)
            break;
        for (j = 0; j < pairs[k].nbits; j++)
            bits[len + j] = pairs[k].bits[j];
        len += pairs[k].nbits;
        i += pairs[k].chars;
    }
    free(pairs);
    pad_bits(bits, len);
    finish_frame(bits, frame);
    *chars = i;
    return 1;
}

int wsjtx_js8msg_pack_data(const uint16_t *text,
    size_t ntext, char *frame, int *n)
{
    char hf[13], cf[13];
    int hc = 0, cc = 0;

    pack_huff(text, ntext, hf, &hc);
    pack_compressed(text, ntext, 1, cf, &cc);
    if (hc > cc) {
        snprintf(frame, 13, "%s", hf);
        *n = hc;
    } else {
        snprintf(frame, 13, "%s", cf);
        *n = cc;
    }
    return 1;
}

int wsjtx_js8msg_pack_fast(const uint16_t *text,
    size_t ntext, char *frame, int *n)
{
    int cc = 0;

    pack_compressed(text, ntext, 0, frame, &cc);
    *n = cc;
    return 1;
}

static int last_zero(const uint8_t *bits, size_t n)
{
    size_t k;

    for (k = n; k > 0; k--) {
        if (bits[k - 1] == 0)
            return (int)(k - 1);
    }
    return -1;
}

static int frame_bits(const char *frame, uint8_t *bits)
{
    uint8_t rem = 0;
    uint64_t v;
    int nv, nr;

    if (strlen(frame) < 12 || has_space(frame))
        return 0;
    v = wsjtx_js8f_unpack72(frame, &rem);
    nv = wsjtx_js8t_int_to_bits(v, 64, bits, 72);
    if (nv != 64)
        return 0;
    nr = wsjtx_js8t_int_to_bits(rem, 8, bits + nv,
        72 - (size_t)nv);
    return nr == 8;
}

int wsjtx_js8msg_unpack_data(const char *frame,
    uint16_t *out, size_t cap)
{
    uint8_t bits[72];
    int n, len;

    if (!frame_bits(frame, bits))
        return 0;
    if (bits[0] == 0)
        return 0;
    n = last_zero(bits + 1, 71);
    if (n < 0)
        return 0;
    len = n == 0 ? 70 : n - 1;
    if (bits[1] != 0)
        return wsjtx_js8t_jsc_decompress(bits + 2,
            (size_t)len, out, cap);
    return wsjtx_js8t_huff_decode(bits + 2, (size_t)len,
        out, cap);
}

int wsjtx_js8msg_unpack_fast(const char *frame,
    uint16_t *out, size_t cap)
{
    uint8_t bits[72];
    int n;

    if (!frame_bits(frame, bits))
        return 0;
    n = last_zero(bits, 72);
    if (n < 0)
        return wsjtx_js8t_jsc_decompress(bits, 72, out,
            cap);
    return wsjtx_js8t_jsc_decompress(bits, (size_t)n, out,
        cap);
}

typedef struct {
    uint16_t *buf;
    size_t cap, n;
    int over;
} msgbuf_t;

static void msg_byte(msgbuf_t *m, char c)
{
    if (m->n + 1 > m->cap) {
        m->over = 1;
        return;
    }
    m->buf[m->n++] = (uint16_t)(uint8_t)c;
}

static void msg_bytes(msgbuf_t *m, const char *s)
{
    size_t k;

    for (k = 0; s[k] != 0; k++)
        msg_byte(m, s[k]);
}

int wsjtx_js8msg_decode(const char *frame, int bits,
    wsjtx_js8msg_decoded_t *out, uint16_t *message,
    size_t msg_cap)
{
    size_t flen = strlen(frame);
    size_t a = 0, b = flen, k;
    char *trimmed;
    uint16_t temp[512];
    msgbuf_t mb;
    int n;

    memset(out, 0, sizeof(*out));
    out->type = WSJTX_JS8MSG_FRAME_UNKNOWN;
    mb.buf = temp;
    mb.cap = sizeof(temp) / sizeof(temp[0]);
    mb.n = 0;
    mb.over = 0;
    while (a < b &&
        wsjtx_js8f_isspace_unit((uint16_t)(uint8_t)frame[a]))
        a++;
    while (b > a &&
        wsjtx_js8f_isspace_unit((uint16_t)(uint8_t)frame[b - 1]))
        b--;
    for (k = a; k < b; k++) {
        if (frame[k] == ' ')
            break;
    }
    if (b - a < 12 || k < b) {
        for (k = 0; k < flen; k++)
            msg_byte(&mb, frame[k]);
    } else {
        trimmed = (char *)malloc(b - a + 1);
        if (!trimmed)
            return -1;
        memcpy(trimmed, frame + a, b - a);
        trimmed[b - a] = 0;
        if ((bits & WSJTX_JS8MSG_TX_DATA) != 0) {
            n = wsjtx_js8msg_unpack_fast(trimmed, temp,
                mb.cap);
            if (n < 0) {
                free(trimmed);
                return -1;
            }
            if (n > 0) {
                mb.n = (size_t)n;
                out->type = WSJTX_JS8MSG_FRAME_DATA;
            } else {
                for (k = 0; k < flen; k++)
                    msg_byte(&mb, frame[k]);
            }
        } else {
            wsjtx_js8msg_hb_t hb;
            wsjtx_js8msg_cp_t cp;
            wsjtx_js8msg_dr_t dr;

            n = wsjtx_js8msg_unpack_data(trimmed, temp,
                mb.cap);
            if (n < 0) {
                free(trimmed);
                return -1;
            }
            if (n > 0) {
                mb.n = (size_t)n;
                out->type = WSJTX_JS8MSG_FRAME_DATA;
            } else if (wsjtx_js8msg_unpack_heartbeat(
                trimmed, &hb)) {
                const char *cq;

                snprintf(out->compound, sizeof(out->compound),
                    "%s", hb.call);
                snprintf(out->extra, sizeof(out->extra),
                    "%s", hb.grid);
                out->is_alt = hb.is_alt;
                out->is_heartbeat = 1;
                out->type = hb.type;
                msg_bytes(&mb, hb.call);
                msg_bytes(&mb, ": ");
                if (hb.is_alt) {
                    cq = wsjtx_js8f_cq_str((int)hb.bits3);
                    msg_bytes(&mb, "@ALLCALL ");
                    msg_bytes(&mb, cq);
                } else {
                    const char *sbits3 =
                        wsjtx_js8f_hb_str((int)hb.bits3);

                    msg_bytes(&mb, "@HB ");
                    msg_bytes(&mb, strcmp(sbits3, "HB") == 0 ?
                        "HEARTBEAT" : sbits3);
                }
                msg_byte(&mb, ' ');
                msg_bytes(&mb, hb.grid);
                msg_byte(&mb, ' ');
            } else if (wsjtx_js8msg_unpack_compound(
                trimmed, &cp)) {
                char joined[24];

                if (cp.nparts > 3) {
                    snprintf(joined, sizeof(joined), "%s %s",
                        cp.extra, cp.snr);
                } else {
                    snprintf(joined, sizeof(joined), "%s",
                        cp.extra);
                }
                snprintf(out->compound, sizeof(out->compound),
                    "%s", cp.call);
                snprintf(out->extra, sizeof(out->extra),
                    "%s", joined);
                out->type = cp.type;
                if (cp.type == WSJTX_JS8MSG_FRAME_COMPOUND) {
                    msg_bytes(&mb, cp.call);
                    msg_bytes(&mb, ": ");
                } else {
                    msg_bytes(&mb, cp.call);
                    msg_bytes(&mb, joined);
                    msg_byte(&mb, ' ');
                    snprintf(out->directed[0],
                        sizeof(out->directed[0]), "<....>");
                    snprintf(out->directed[1],
                        sizeof(out->directed[1]), "%s",
                        cp.call);
                    snprintf(out->directed[2],
                        sizeof(out->directed[2]), "%s",
                        cp.extra);
                    out->ndirected = 3;
                    if (cp.nparts > 3) {
                        snprintf(out->directed[3],
                            sizeof(out->directed[3]), "%s",
                            cp.snr);
                        out->ndirected = 4;
                    }
                }
            } else if (wsjtx_js8msg_unpack_directed(
                trimmed, &dr)) {
                if (dr.nparts == 3 || dr.nparts == 4) {
                    msg_bytes(&mb, dr.from);
                    msg_bytes(&mb, ": ");
                    msg_bytes(&mb, dr.to);
                    msg_bytes(&mb, dr.cmd);
                    if (dr.nparts > 3) {
                        msg_byte(&mb, ' ');
                        msg_bytes(&mb, dr.num);
                    }
                    msg_byte(&mb, ' ');
                } else {
                    msg_bytes(&mb, dr.from);
                    msg_bytes(&mb, dr.to);
                    msg_bytes(&mb, dr.cmd);
                    msg_bytes(&mb, dr.num);
                }
                snprintf(out->directed[0],
                    sizeof(out->directed[0]), "%s", dr.from);
                snprintf(out->directed[1],
                    sizeof(out->directed[1]), "%s", dr.to);
                snprintf(out->directed[2],
                    sizeof(out->directed[2]), "%s", dr.cmd);
                out->ndirected = 3;
                if (dr.nparts > 3) {
                    snprintf(out->directed[3],
                        sizeof(out->directed[3]), "%s",
                        dr.num);
                    out->ndirected = 4;
                }
                out->type = dr.type;
            } else {
                for (k = 0; k < flen; k++)
                    msg_byte(&mb, frame[k]);
            }
        }
        free(trimmed);
    }
    if (mb.over || mb.n > msg_cap)
        return -1;
    memcpy(message, temp, mb.n * sizeof(*message));
    return (int)mb.n;
}
