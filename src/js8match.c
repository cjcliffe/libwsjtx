// Copyright (c) Charles J. Cliffe
// SPDX-License-Identifier: GPL-2.0+
#include <wsjtx/js8frame.h>
#include <wsjtx/js8match.h>

int wsjtx_js8m_is_ws_unit(uint16_t u)
{
    return (u >= 0x09 && u <= 0x0D) || u == 0x20;
}

int wsjtx_js8m_is_word_unit(uint16_t u)
{
    return (u >= '0' && u <= '9') ||
        (u >= 'A' && u <= 'Z') || u == '_' ||
        (u >= 'a' && u <= 'z');
}

static int is_ws(uint16_t u)
{
    return wsjtx_js8m_is_ws_unit(u);
}

static int is_boundary(const uint16_t *in, size_t n,
    size_t pos)
{
    int left = pos > 0 &&
        wsjtx_js8m_is_word_unit(in[pos - 1]);
    int right = pos < n &&
        wsjtx_js8m_is_word_unit(in[pos]);

    return left != right;
}

/* PCRE2 validates the whole subject in UTF mode, so any
 * unpaired surrogate fails the match outright. */
static int has_lone(const uint16_t *in, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++) {
        if (in[i] >= 0xD800 && in[i] <= 0xDBFF) {
            if (i + 1 >= n || in[i + 1] < 0xDC00 ||
                in[i + 1] > 0xDFFF)
                return 1;
            i++;
        } else if (in[i] >= 0xDC00 && in[i] <= 0xDFFF) {
            return 1;
        }
    }
    return 0;
}

static int is_digit(uint16_t u)
{
    return u >= '0' && u <= '9';
}

static int is_09az(uint16_t u)
{
    return is_digit(u) || (u >= 'A' && u <= 'Z');
}

static int is_az(uint16_t u)
{
    return u >= 'A' && u <= 'Z';
}

static int is_ax(uint16_t u)
{
    return u >= 'A' && u <= 'X';
}

static int is_ar(uint16_t u)
{
    return u >= 'A' && u <= 'R';
}

static int is_call_char(uint16_t u)
{
    return is_09az(u) || u == '/';
}

static int is_ext_first(uint16_t u)
{
    return is_call_char(u) || u == '@';
}

static size_t c_len(const char *s)
{
    size_t i = 0;

    while (s[i] != 0)
        i++;
    return i;
}

static int lit_at(const uint16_t *in, size_t n, size_t pos,
    const char *s)
{
    size_t i = 0;

    while (s[i] != 0) {
        if (pos + i >= n ||
            in[pos + i] !=
            (uint16_t)(unsigned char)s[i])
            return 0;
        i++;
    }
    return 1;
}

/* Command alternatives in pattern order. The suffixed words
 * need their literal mark; the bare words need a space or the
 * end after them. */
static const char *const cmd_marked[] = { "AGN?", "QSL?",
    "HW CPY?", "MSG TO:", "SNR?", "INFO?", "GRID?",
    "STATUS?", "QUERY MSGS?", "HEARING?" };
static const char *const cmd_bare[] = { "STATUS", "HEARING",
    "QUERY CALL", "QUERY MSGS", "QUERY", "CMD", "MSG",
    "NACK", "ACK", "73", "YES", "NO", "HEARTBEAT SNR",
    "SNR", "QSL", "RR", "SK", "FB", "INFO", "GRID",
    "DIT DIT" };

static int match_cmd_at(const uint16_t *in, size_t n,
    size_t pos, size_t *end)
{
    int i;

    for (i = 0; i < 10; i++) {
        if (lit_at(in, n, pos, cmd_marked[i])) {
            *end = pos + c_len(cmd_marked[i]);
            return 1;
        }
    }
    for (i = 0; i < 21; i++) {
        size_t e;

        if (!lit_at(in, n, pos, cmd_bare[i]))
            continue;
        e = pos + c_len(cmd_bare[i]);
        if (e < n && in[e] != 0x20)
            continue;
        *end = e;
        return 1;
    }
    if (pos < n && (in[pos] == '?' || in[pos] == '>' ||
        in[pos] == 0x20)) {
        *end = pos + 1;
        return 1;
    }
    return 0;
}

/* Optional command group: leading space first, then bare.
 * Returns pos when absent. */
static size_t match_cmd(const uint16_t *in, size_t n,
    size_t pos, size_t *start)
{
    size_t e;

    if (pos < n && is_ws(in[pos]) &&
        match_cmd_at(in, n, pos + 1, &e)) {
        *start = pos;
        return e;
    }
    if (match_cmd_at(in, n, pos, &e)) {
        *start = pos;
        return e;
    }
    return pos;
}

/* Optional number group with its SNR lookbehind. Returns pos
 * when absent. */
static size_t match_num(const uint16_t *in, size_t n,
    size_t pos)
{
    size_t p = pos;

    if (p < 3 || in[p - 3] != 'S' || in[p - 2] != 'N' ||
        in[p - 1] != 'R')
        return pos;
    if (p < n && is_ws(in[p]))
        p++;
    if (p < n && (in[p] == '+' || in[p] == '-'))
        p++;
    if (p + 1 < n && in[p] == '3' &&
        (in[p + 1] == '0' || in[p + 1] == '1'))
        return p + 2;
    if (p + 1 < n && in[p] >= '0' && in[p] <= '2' &&
        is_digit(in[p + 1]))
        return p + 2;
    if (p < n && is_digit(in[p]))
        return p + 1;
    return pos;
}

/* Optional compound grid group. Returns pos when absent. */
static size_t match_grid(const uint16_t *in, size_t n,
    size_t pos)
{
    size_t p = pos;

    if (p < n && is_ws(in[p]))
        p++;
    if (p + 4 > n || !is_ar(in[p]) || !is_ar(in[p + 1]) ||
        !is_digit(in[p + 2]) || !is_digit(in[p + 3]))
        return pos;
    return p + 4;
}

/* [@]?[A-Z0-9/]+ callsign head. */
static int match_call(const uint16_t *in, size_t n,
    size_t pos, size_t *end)
{
    size_t p = pos;

    if (p < n && in[p] == '@')
        p++;
    *end = p;
    while (*end < n && is_call_char(in[*end]))
        (*end)++;
    return *end != p;
}

static void no_span(wsjtx_js8m_span_t *s)
{
    s->at = -1;
    s->n = 0;
}

int wsjtx_js8m_match_directed(const uint16_t *in, size_t n,
    wsjtx_js8m_directed_t *out)
{
    size_t ce, cs, cend, ne;

    out->len = 0;
    no_span(&out->call);
    no_span(&out->cmd);
    no_span(&out->num);
    if (has_lone(in, n))
        return 0;
    if (!match_call(in, n, 0, &ce))
        return 0;
    out->call.at = 0;
    out->call.n = (int)ce;
    cend = match_cmd(in, n, ce, &cs);
    if (cend != ce) {
        out->cmd.at = (int)cs;
        out->cmd.n = (int)(cend - cs);
    }
    ne = match_num(in, n, cend);
    if (ne != cend) {
        out->num.at = (int)cend;
        out->num.n = (int)(ne - cend);
    }
    out->len = (int)ne;
    return 1;
}

static const char *const hb_types[] = { "CQ CQ CQ", "CQ DX",
    "CQ QRP", "CQ CONTEST", "CQ FIELD", "CQ FD", "CQ CQ",
    "CQ", "HB", "HEARTBEAT" };

int wsjtx_js8m_match_heartbeat(const uint16_t *in, size_t n,
    wsjtx_js8m_heartbeat_t *out)
{
    size_t p = 0, cp = 0, tp;
    int i, gtry, have_call = 0;

    out->len = 0;
    no_span(&out->call);
    no_span(&out->type);
    no_span(&out->grid);
    if (has_lone(in, n))
        return 0;
    while (p < n && is_ws(in[p]))
        p++;
    if (p < n && in[p] == '@') {
        static const char *const groups[] = { "ALLCALL",
            "HB" };

        for (i = 0; i < 2 && !have_call; i++) {
            size_t q, r;

            if (!lit_at(in, n, p + 1, groups[i]))
                continue;
            q = p + 1 + c_len(groups[i]);
            r = q;
            while (r < n && is_ws(in[r]))
                r++;
            if (r != q) {
                have_call = 1;
                cp = p;
                p = r;
            }
        }
    }
    tp = p;
    for (i = 0; i < 10; i++) {
        size_t te;

        if (!lit_at(in, n, tp, hb_types[i]))
            continue;
        te = tp + c_len(hb_types[i]);
        if (i == 9) {
            size_t q = te;

            while (q < n && is_ws(in[q]))
                q++;
            if (q != te && lit_at(in, n, q, "SNR"))
                continue;
        }
        for (gtry = 0; gtry < 2; gtry++) {
            size_t ge = te;
            int have_grid = 0;

            if (gtry == 0 && te < n && is_ws(in[te]) &&
                te + 5 <= n && is_ar(in[te + 1]) &&
                is_ar(in[te + 2]) &&
                is_digit(in[te + 3]) &&
                is_digit(in[te + 4])) {
                have_grid = 1;
                ge = te + 5;
            }
            if (!is_boundary(in, n, ge))
                continue;
            if (have_call) {
                out->call.at = (int)cp;
                out->call.n = (int)(tp - cp);
            }
            out->type.at = (int)tp;
            out->type.n = (int)(te - tp);
            if (have_grid) {
                out->grid.at = (int)(te + 1);
                out->grid.n = 4;
            }
            out->len = (int)ge;
            return 1;
        }
    }
    return 0;
}

int wsjtx_js8m_match_compound(const uint16_t *in, size_t n,
    wsjtx_js8m_compound_t *out)
{
    size_t p = 0, ce, ge, cs, cend, ne;

    out->len = 0;
    no_span(&out->call);
    no_span(&out->grid);
    no_span(&out->cmd);
    no_span(&out->num);
    no_span(&out->extra);
    if (has_lone(in, n))
        return 0;
    while (p < n && is_ws(in[p]))
        p++;
    if (p >= n || in[p] != '`')
        return 0;
    if (!match_call(in, n, p + 1, &ce))
        return 0;
    out->call.at = (int)(p + 1);
    out->call.n = (int)(ce - p - 1);
    ge = match_grid(in, n, ce);
    if (ge != ce) {
        out->grid.at = (int)ce;
        out->grid.n = (int)(ge - ce);
    }
    cend = match_cmd(in, n, ge, &cs);
    if (cend != ge) {
        out->cmd.at = (int)cs;
        out->cmd.n = (int)(cend - cs);
    }
    ne = match_num(in, n, cend);
    if (ne != cend) {
        out->num.at = (int)cend;
        out->num.n = (int)(ne - cend);
    }
    if (ne != ce) {
        out->extra.at = (int)ce;
        out->extra.n = (int)(ne - ce);
    }
    out->len = (int)ne;
    return 1;
}

/* Full-span base callsign check by optional enumeration. */
static int base_full(const uint16_t *in, size_t n)
{
    int o1, o2, o3, o4, po;

    for (o1 = 1; o1 >= 0; o1--)
    for (o2 = 1; o2 >= 0; o2--)
    for (o3 = 1; o3 >= 0; o3--)
    for (o4 = 1; o4 >= 0; o4--)
    for (po = 1; po >= 0; po--) {
        size_t p = 0;

        if ((size_t)o1 + 2 + (size_t)o2 + (size_t)o3 +
            (size_t)o4 + (size_t)(po ? 2 : 0) != n)
            continue;
        if (o1 && !is_09az(in[p++]))
            continue;
        if (!is_09az(in[p++]))
            continue;
        if (!is_digit(in[p++]))
            continue;
        if (o2 && !is_az(in[p++]))
            continue;
        if (o3 && !is_az(in[p++]))
            continue;
        if (o4 && !is_az(in[p++]))
            continue;
        if (po && (in[p] != '/' || in[p + 1] != 'P'))
            continue;
        return 1;
    }
    return 0;
}

/* One extended callsign layout; the trailing boundary is left
 * to the caller. */
static int ext_match(const uint16_t *in, size_t n, size_t p,
    int e2, int s1, int e3, int s2, int e4, size_t *end)
{
    int k;

    if (p >= n || !is_ext_first(in[p]))
        return 0;
    p++;
    for (k = 0; k < e2; k++) {
        if (p >= n || !is_call_char(in[p]))
            return 0;
        p++;
    }
    if (s1) {
        if (p >= n || in[p] != '/')
            return 0;
        p++;
    }
    for (k = 0; k < e3; k++) {
        if (p >= n || !is_call_char(in[p]))
            return 0;
        p++;
    }
    if (s2) {
        if (p >= n || in[p] != '/')
            return 0;
        p++;
    }
    for (k = 0; k < e4; k++) {
        if (p >= n || !is_call_char(in[p]))
            return 0;
        p++;
    }
    *end = p;
    return 1;
}

/* Greedy extended layouts in backtrack order. want of
 * (size_t)-1 takes the first boundary-terminated layout. */
static int ext_try(const uint16_t *in, size_t n, size_t p,
    size_t want, size_t *end)
{
    int e2, s1, e3, s2, e4;

    for (e2 = 2; e2 >= 0; e2--)
    for (s1 = 1; s1 >= 0; s1--)
    for (e3 = 3; e3 >= 0; e3--)
    for (s2 = 1; s2 >= 0; s2--)
    for (e4 = 3; e4 >= 0; e4--) {
        size_t e;

        if (!ext_match(in, n, p, e2, s1, e3, s2, e4, &e))
            continue;
        if (want != (size_t)-1 && e != want)
            continue;
        if (!is_boundary(in, n, e))
            continue;
        *end = e;
        return 1;
    }
    return 0;
}

static int compound_full(const uint16_t *in, size_t n)
{
    size_t e;
    int takes[2], nt = 0, ti;

    if (n > 0 && in[0] == '@')
        takes[nt++] = 1;
    takes[nt++] = 0;
    for (ti = 0; ti < nt; ti++) {
        if (ext_try(in, n, (size_t)takes[ti], n, &e))
            return 1;
    }
    if (is_boundary(in, n, 0) &&
        ext_try(in, n, 0, n, &e))
        return 1;
    return 0;
}

static int has_adjacent(const uint16_t *in, size_t n)
{
    size_t i;

    for (i = 0; i + 1 < n; i++) {
        if ((is_digit(in[i]) && is_az(in[i + 1])) ||
            (is_az(in[i]) && is_digit(in[i + 1])))
            return 1;
    }
    return 0;
}

static int valid_compound(const uint16_t *in, size_t n)
{
    size_t i, slashes = 0;

    for (i = 0; i < n; i++) {
        if (in[i] == '/')
            slashes++;
    }
    if (n - slashes > 9)
        return 0;
    for (i = 0; i < n; i++) {
        if (in[i] == '/')
            return !wsjtx_js8f_is_basecall(in, i);
    }
    if (n > 0 && in[0] == '@')
        return 1;
    if (n > 2 && has_adjacent(in, n))
        return 1;
    return 0;
}

int wsjtx_js8m_is_valid_call(const uint16_t *in, size_t n,
    int *is_compound)
{
    if (wsjtx_js8f_is_basecall(in, n)) {
        if (is_compound != 0)
            *is_compound = 0;
        return 1;
    }
    if (base_full(in, n)) {
        if (is_compound != 0)
            *is_compound = 0;
        return n > 2 && has_adjacent(in, n);
    }
    if (compound_full(in, n)) {
        int v = valid_compound(in, n);

        if (is_compound != 0)
            *is_compound = v;
        return v;
    }
    if (is_compound != 0)
        *is_compound = 0;
    return 0;
}

int wsjtx_js8m_is_compound_call(const uint16_t *in, size_t n)
{
    if (wsjtx_js8f_is_basecall(in, n) &&
        !(n > 0 && in[0] == '@'))
        return 0;
    if (base_full(in, n))
        return 0;
    if (!compound_full(in, n))
        return 0;
    return valid_compound(in, n);
}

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

int wsjtx_js8m_is_group_allowed(const char *s)
{
    return !str_eq(s, "@APRSIS") && !str_eq(s, "@JS8NET");
}

/* Compound candidate at one start in pattern preference
 * order. */
static int compound_at(const uint16_t *in, size_t n,
    size_t start, size_t *end)
{
    int takes[2], nt = 0, ti;

    if (start < n && in[start] == '@')
        takes[nt++] = 1;
    takes[nt++] = 0;
    for (ti = 0; ti < nt; ti++) {
        if (ext_try(in, n, start + (size_t)takes[ti],
            (size_t)-1, end))
            return 1;
    }
    if (is_boundary(in, n, start) &&
        ext_try(in, n, start, (size_t)-1, end))
        return 1;
    return 0;
}

/* One grid repetition with its inner tail, maximal. Returns
 * p when the head does not match. */
static size_t grid_rep(const uint16_t *in, size_t n,
    size_t p)
{
    if (p + 4 > n || !is_ax(in[p]) || !is_ax(in[p + 1]) ||
        !is_digit(in[p + 2]) || !is_digit(in[p + 3]))
        return p;
    p += 4;
    for (;;) {
        if (p + 2 > n || !is_ax(in[p]) || !is_ax(in[p + 1]))
            break;
        p += 2;
        if (p + 2 <= n && is_digit(in[p]) &&
            is_digit(in[p + 1]))
            p += 2;
    }
    return p;
}

/* Maximal grid run. Returns p when nothing matches. */
static size_t grid_run(const uint16_t *in, size_t n,
    size_t p)
{
    size_t q = grid_rep(in, n, p), r;

    if (q == p)
        return p;
    for (;;) {
        r = grid_rep(in, n, q);
        if (r == q)
            return q;
        q = r;
    }
}

static int grid_any(const uint16_t *in, size_t n)
{
    size_t pos = 0;

    while (pos < n) {
        if (grid_run(in, n, pos) != pos)
            return 1;
        pos++;
    }
    return 0;
}

int wsjtx_js8m_parse_calls(const uint16_t *in, size_t n,
    wsjtx_js8m_span_t *out, int max_items)
{
    size_t pos = 0;
    int total = 0;

    if (has_lone(in, n))
        return 0;
    while (pos < n) {
        size_t e;

        if (!compound_at(in, n, pos, &e)) {
            pos++;
            continue;
        }
        if (wsjtx_js8m_is_valid_call(in + pos, e - pos,
            NULL) && !grid_any(in + pos, e - pos)) {
            if (total < max_items) {
                out[total].at = (int)pos;
                out[total].n = (int)(e - pos);
            }
            total++;
        }
        pos = e;
    }
    return total;
}

static int is_rr73(const uint16_t *in, size_t pos, size_t e)
{
    return e - pos == 4 && in[pos] == 'R' &&
        in[pos + 1] == 'R' && in[pos + 2] == '7' &&
        in[pos + 3] == '3';
}

int wsjtx_js8m_parse_grids(const uint16_t *in, size_t n,
    wsjtx_js8m_span_t *out, int max_items)
{
    size_t pos = 0;
    int total = 0;

    if (has_lone(in, n))
        return 0;
    while (pos < n) {
        size_t e = grid_run(in, n, pos);

        if (e == pos) {
            pos++;
            continue;
        }
        if (!is_rr73(in, pos, e)) {
            if (total < max_items) {
                out[total].at = (int)pos;
                out[total].n = (int)(e - pos);
            }
            total++;
        }
        pos = e;
    }
    return total;
}
