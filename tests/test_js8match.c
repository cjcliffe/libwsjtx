/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/js8frame.h>
#include <wsjtx/js8match.h>
#include "js8match_vectors.inc"

static int fails = 0;

static void check_span(const char *tag, int i, const char *cap,
    const uint16_t *in, wsjtx_js8m_span_t got,
    const uint16_t *want, int nwant)
{
    int k;

    if (got.n != nwant) {
        printf("FAIL %s-%d-%s got n=%d want n=%d\n", tag,
            i, cap, got.n, nwant);
        fails++;
        return;
    }
    if (nwant == 0) {
        if (got.at != -1) {
            printf("FAIL %s-%d-%s empty at=%d\n", tag, i,
                cap, got.at);
            fails++;
        }
        return;
    }
    for (k = 0; k < nwant; k++) {
        if (in[got.at + k] != want[k])
            break;
    }
    if (k != nwant) {
        printf("FAIL %s-%d-%s content\n", tag, i, cap);
        fails++;
    }
}

static void check_str_span(const char *tag, int i,
    const uint16_t *in, wsjtx_js8m_span_t got,
    const char *want)
{
    size_t k, n = strlen(want);

    if (got.n != (int)n) {
        printf("FAIL %s-%d got n=%d want n=%d (%s)\n",
            tag, i, got.n, (int)n, want);
        fails++;
        return;
    }
    for (k = 0; k < n; k++) {
        if (in[got.at + (int)k] !=
            (uint16_t)(unsigned char)want[k])
            break;
    }
    if (k != n) {
        printf("FAIL %s-%d content want %s\n", tag, i,
            want);
        fails++;
    }
}

int main(void)
{
    int i;

    for (i = 0; i < js8m_directed_n; i++) {
        wsjtx_js8m_directed_t m;
        int hit = wsjtx_js8m_match_directed(
            js8m_directed_vec[i].vin,
            (size_t)js8m_directed_vec[i].nin, &m);

        if (hit != js8m_directed_vec[i].matched) {
            printf("FAIL directed-%d hit got %d want %d\n",
                i, hit, js8m_directed_vec[i].matched);
            fails++;
            continue;
        }
        if (!hit)
            continue;
        if (m.len != js8m_directed_vec[i].mlen) {
            printf("FAIL directed-%d len got %d want %d\n",
                i, m.len, js8m_directed_vec[i].mlen);
            fails++;
        }
        check_span("directed", i, "call",
            js8m_directed_vec[i].vin, m.call,
            js8m_directed_vec[i].call,
            js8m_directed_vec[i].ncall);
        check_span("directed", i, "cmd",
            js8m_directed_vec[i].vin, m.cmd,
            js8m_directed_vec[i].cmd,
            js8m_directed_vec[i].ncmd);
        check_span("directed", i, "num",
            js8m_directed_vec[i].vin, m.num,
            js8m_directed_vec[i].num,
            js8m_directed_vec[i].nnum);
    }
    for (i = 0; i < js8m_heartbeat_n; i++) {
        wsjtx_js8m_heartbeat_t m;
        int hit = wsjtx_js8m_match_heartbeat(
            js8m_heartbeat_vec[i].vin,
            (size_t)js8m_heartbeat_vec[i].nin, &m);

        if (hit != js8m_heartbeat_vec[i].matched) {
            printf("FAIL heartbeat-%d hit got %d want %d\n",
                i, hit, js8m_heartbeat_vec[i].matched);
            fails++;
            continue;
        }
        if (!hit)
            continue;
        if (m.len != js8m_heartbeat_vec[i].mlen) {
            printf("FAIL heartbeat-%d len got %d want %d\n",
                i, m.len, js8m_heartbeat_vec[i].mlen);
            fails++;
        }
        check_span("heartbeat", i, "call",
            js8m_heartbeat_vec[i].vin, m.call,
            js8m_heartbeat_vec[i].call,
            js8m_heartbeat_vec[i].ncall);
        check_span("heartbeat", i, "type",
            js8m_heartbeat_vec[i].vin, m.type,
            js8m_heartbeat_vec[i].type,
            js8m_heartbeat_vec[i].ntype);
        check_span("heartbeat", i, "grid",
            js8m_heartbeat_vec[i].vin, m.grid,
            js8m_heartbeat_vec[i].grid,
            js8m_heartbeat_vec[i].ngrid);
    }
    for (i = 0; i < js8m_compound_n; i++) {
        wsjtx_js8m_compound_t m;
        int hit = wsjtx_js8m_match_compound(
            js8m_compound_vec[i].vin,
            (size_t)js8m_compound_vec[i].nin, &m);

        if (hit != js8m_compound_vec[i].matched) {
            printf("FAIL compound-%d hit got %d want %d\n",
                i, hit, js8m_compound_vec[i].matched);
            fails++;
            continue;
        }
        if (!hit)
            continue;
        if (m.len != js8m_compound_vec[i].mlen) {
            printf("FAIL compound-%d len got %d want %d\n",
                i, m.len, js8m_compound_vec[i].mlen);
            fails++;
        }
        check_span("compound", i, "call",
            js8m_compound_vec[i].vin, m.call,
            js8m_compound_vec[i].call,
            js8m_compound_vec[i].ncall);
        check_span("compound", i, "grid",
            js8m_compound_vec[i].vin, m.grid,
            js8m_compound_vec[i].grid,
            js8m_compound_vec[i].ngrid);
        check_span("compound", i, "cmd",
            js8m_compound_vec[i].vin, m.cmd,
            js8m_compound_vec[i].cmd,
            js8m_compound_vec[i].ncmd);
        check_span("compound", i, "num",
            js8m_compound_vec[i].vin, m.num,
            js8m_compound_vec[i].num,
            js8m_compound_vec[i].nnum);
        check_span("compound", i, "extra",
            js8m_compound_vec[i].vin, m.extra,
            js8m_compound_vec[i].extra,
            js8m_compound_vec[i].nextra);
    }
    for (i = 0; i < js8m_valid_n; i++) {
        char ascii[25];
        int k, compound = 9, valid;
        int iscomp, allowed;

        for (k = 0; k < js8m_valid_vec[i].nin && k < 24;
            k++) {
            if (js8m_valid_vec[i].vin[k] >= 0x80)
                break;
            ascii[k] =
                (char)js8m_valid_vec[i].vin[k];
        }
        if (k != js8m_valid_vec[i].nin) {
            ascii[0] = '?';
            ascii[1] = 0;
        } else {
            ascii[k] = 0;
        }
        valid = wsjtx_js8m_is_valid_call(
            js8m_valid_vec[i].vin,
            (size_t)js8m_valid_vec[i].nin, &compound);
        iscomp = wsjtx_js8m_is_compound_call(
            js8m_valid_vec[i].vin,
            (size_t)js8m_valid_vec[i].nin);
        allowed = wsjtx_js8m_is_group_allowed(ascii);
        if (valid != js8m_valid_vec[i].valid ||
            compound != js8m_valid_vec[i].compound ||
            iscomp != js8m_valid_vec[i].iscomp ||
            allowed != js8m_valid_vec[i].allowed) {
            printf("FAIL valid-%d got %d/%d/%d/%d"
                " want %d/%d/%d/%d\n", i, valid,
                compound, iscomp, allowed,
                js8m_valid_vec[i].valid,
                js8m_valid_vec[i].compound,
                js8m_valid_vec[i].iscomp,
                js8m_valid_vec[i].allowed);
            fails++;
        }
    }
    for (i = 0; i < js8m_parse_n; i++) {
        wsjtx_js8m_span_t calls[8], grids[8];
        int k, nc = wsjtx_js8m_parse_calls(
            js8m_parse_vec[i].vin,
            (size_t)js8m_parse_vec[i].nin, calls, 8);
        int ng = wsjtx_js8m_parse_grids(
            js8m_parse_vec[i].vin,
            (size_t)js8m_parse_vec[i].nin, grids, 8);

        if (nc != js8m_parse_vec[i].ncall) {
            printf("FAIL parse-%d calls got %d want %d\n",
                i, nc, js8m_parse_vec[i].ncall);
            fails++;
        } else {
            for (k = 0; k < nc && k < 8; k++) {
                check_str_span("parsecall", i,
                    js8m_parse_vec[i].vin, calls[k],
                    js8m_parse_vec[i].calls[k]);
            }
        }
        if (ng != js8m_parse_vec[i].ngrid) {
            printf("FAIL parse-%d grids got %d want %d\n",
                i, ng, js8m_parse_vec[i].ngrid);
            fails++;
        } else {
            for (k = 0; k < ng && k < 8; k++) {
                check_str_span("parsegrid", i,
                    js8m_parse_vec[i].vin, grids[k],
                    js8m_parse_vec[i].grids[k]);
            }
        }
    }
    for (i = 0; i < js8m_basecall_n; i++) {
        int got = wsjtx_js8f_is_basecall(
            js8m_basecall_vec[i].vin,
            (size_t)js8m_basecall_vec[i].nin);

        if (got != js8m_basecall_vec[i].member) {
            printf("FAIL basecall-%d got %d want %d\n", i,
                got, js8m_basecall_vec[i].member);
            fails++;
        }
    }
    {
        int u, shown = 0;

        for (u = 0; u < 65536; u++) {
            int ws = (js8m_ws_vec[u / 8] >>
                (unsigned)(u % 8)) & 1;
            int wd = (js8m_word_vec[u / 8] >>
                (unsigned)(u % 8)) & 1;

            if (wsjtx_js8m_is_ws_unit((uint16_t)u) != ws ||
                wsjtx_js8m_is_word_unit((uint16_t)u) !=
                wd) {
                if (shown < 8) {
                    printf("FAIL class-%04x\n", u);
                }
                shown++;
                fails++;
            }
        }
        if (shown > 8)
            printf("FAIL class: %d total\n", shown);
    }
    {
        static const uint16_t q[] = { 'K', '1', 'A', 'B',
            'C', ' ', 'W', '1', 'A', 'W' };
        wsjtx_js8m_span_t one[1];

        if (wsjtx_js8m_parse_calls(q, 10, one, 0) != 2 ||
            wsjtx_js8m_parse_calls(q, 10, one, 1) != 2 ||
            one[0].at != 0 || one[0].n != 5 ||
            wsjtx_js8m_parse_grids(q, 10, one, 0) != 0) {
            printf("FAIL guard-trunc\n");
            fails++;
        }
    }

    if (fails == 0)
        printf("js8match: all ok\n");
    return fails != 0;
}
