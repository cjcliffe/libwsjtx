// Copyright (c) Charles J. Cliffe
// SPDX-License-Identifier: GPL-2.0+
#include "wsjtx/js8framer.h"
#include "wsjtx/js8frame.h"
#include "wsjtx/js8match.h"
#include "wsjtx/js8msg.h"

#include <stdlib.h>
#include <string.h>

static int starts_lit(const uint16_t *line, size_t n,
    const char *lit)
{
    size_t k = strlen(lit);

    if (k > n)
        return 0;
    for (k = 0; lit[k] != 0; k++) {
        if (line[k] != (uint16_t)(unsigned char)lit[k])
            return 0;
    }
    return 1;
}

static int starts_units(const uint16_t *line, size_t n,
    const uint16_t *pre, size_t np)
{
    size_t k;

    if (np > n)
        return 0;
    for (k = 0; k < np; k++) {
        if (line[k] != pre[k])
            return 0;
    }
    return 1;
}

static int contains_units(const uint16_t *hay, size_t n,
    const uint16_t *ndl, size_t m)
{
    size_t i, k;

    if (m == 0)
        return 1;
    if (m > n)
        return 0;
    for (i = 0; i + m <= n; i++) {
        for (k = 0; k < m; k++) {
            if (hay[i + k] != ndl[k])
                break;
        }
        if (k == m)
            return 1;
    }
    return 0;
}

/* CQ and heartbeat prefixes are ASCII; copy the ASCII
 * head so the byte matchers see QString semantics. */
static int starts_cq_hb(const uint16_t *line, size_t n,
    int want_cq)
{
    char head[11];
    size_t k = 0;

    while (k < n && k < 10 && line[k] < 0x80) {
        head[k] = (char)line[k];
        k++;
    }
    head[k] = 0;
    if (want_cq)
        return wsjtx_js8f_starts_with_cq(head);
    return wsjtx_js8f_starts_with_hb(head);
}

/* Encode units as UTF-8. Unpaired surrogates map to ?.
 * Returns bytes written, -1 past cap. */
static int utf8_encode(const uint16_t *in, size_t n,
    char *out, size_t cap)
{
    size_t i = 0, o = 0;

    while (i < n) {
        unsigned u = in[i];

        if (u >= 0xD800 && u <= 0xDBFF && i + 1 < n &&
            in[i + 1] >= 0xDC00 && in[i + 1] <= 0xDFFF) {
            unsigned lo = in[i + 1];
            unsigned c = 0x10000 + ((u - 0xD800) << 10) +
                (lo - 0xDC00);

            if (o + 4 > cap)
                return -1;
            out[o] = (char)(0xF0 | (c >> 18));
            out[o + 1] = (char)(0x80 | ((c >> 12) & 0x3F));
            out[o + 2] = (char)(0x80 | ((c >> 6) & 0x3F));
            out[o + 3] = (char)(0x80 | (c & 0x3F));
            o += 4;
            i += 2;
        } else if (u >= 0xD800 && u <= 0xDFFF) {
            if (o + 1 > cap)
                return -1;
            out[o++] = '?';
            i++;
        } else if (u < 0x80) {
            if (o + 1 > cap)
                return -1;
            out[o++] = (char)u;
            i++;
        } else if (u < 0x800) {
            if (o + 2 > cap)
                return -1;
            out[o] = (char)(0xC0 | (u >> 6));
            out[o + 1] = (char)(0x80 | (u & 0x3F));
            o += 2;
            i++;
        } else {
            if (o + 3 > cap)
                return -1;
            out[o] = (char)(0xE0 | (u >> 12));
            out[o + 1] = (char)(0x80 | ((u >> 6) & 0x3F));
            out[o + 2] = (char)(0x80 | (u & 0x3F));
            o += 3;
            i++;
        }
    }
    return (int)o;
}

static void copy_field(char *dst, const char *src,
    size_t cap)
{
    size_t k = 0;

    while (k + 1 < cap && src[k] != 0) {
        dst[k] = src[k];
        k++;
    }
    dst[k] = 0;
}

int wsjtx_js8fr_build(const uint16_t *mycall, size_t nmycall,
    const uint16_t *mygrid, size_t nmygrid,
    const uint16_t *sel, size_t nsel,
    const uint16_t *text, size_t ntext,
    int force_identify, int force_data, int submode,
    char frames[][13], int *itypes, size_t cap,
    wsjtx_js8fr_info_t *info)
{
    size_t extra, workcap, n, pos;
    uint16_t *work;
    int total = 0;
    int has_directed = 0, has_data = 0;
    int force_id = force_identify;
    int mycall_compound;
    wsjtx_js8m_span_t span;

    mycall_compound =
        wsjtx_js8m_is_compound_call(mycall, nmycall);
    extra = nsel + 1;
    if (nmycall + 2 > extra)
        extra = nmycall + 2;
    /* The select and identify prepends are mutually
     * exclusive; the checksum append needs 7 more. */
    workcap = ntext + extra + 7;
    work = (uint16_t *)malloc(
        (workcap ? workcap : 1) * sizeof(*work));
    if (!work)
        return -1;
    if (ntext)
        memcpy(work, text, ntext * sizeof(*work));
    n = ntext;
    pos = 0;
    if (force_data) {
        force_id = 0;
        has_data = 1;
    }
    if (starts_units(work + pos, n - pos, mycall, nmycall) &&
        n - pos > nmycall &&
        (work[pos + nmycall] == ':' ||
        work[pos + nmycall] == ' ')) {
        int r;

        pos += nmycall + 1;
        r = wsjtx_js8f_lstrip(work + pos, n - pos,
            work + pos, workcap - pos);
        if (r < 0) {
            free(work);
            return -1;
        }
        n = pos + (size_t)r;
    }
    if (nsel > 0 && !starts_units(work + pos, n - pos, sel,
        nsel) && (n == pos || work[pos] != '`') &&
        !force_data) {
        int base = starts_lit(work + pos, n - pos,
            "@ALLCALL") ||
            starts_cq_hb(work + pos, n - pos, 1) ||
            starts_cq_hb(work + pos, n - pos, 0);
        int found = wsjtx_js8m_parse_calls(work + pos,
            n - pos, &span, 1);
        int standard = found > 0 && span.at == 0 &&
            span.n > 3;

        if (!base && !standard) {
            size_t sp = (n > pos && work[pos] == ' ') ? 0 : 1;

            memmove(work + pos + nsel + sp, work + pos,
                (n - pos) * sizeof(*work));
            if (nsel)
                memcpy(work + pos, sel,
                    nsel * sizeof(*work));
            if (sp)
                work[pos + nsel] = ' ';
            n += nsel + sp;
        }
    }
    while (n > pos) {
        char frame[13] = { 0 };
        char bcn[13] = { 0 };
        char cmp[13] = { 0 };
        char dir[13] = { 0 };
        char dat[13] = { 0 };
        char to[16] = { 0 };
        char cmd[20] = { 0 };
        char num[8] = { 0 };
        int to_compound = 0;
        int l = 0, o = 0, nn = 0, m = 0;
        int use_bcn = 0, use_cmp = 0;
        int use_dir = 0, use_dat = 0;
        int likely, fast = 0;

        wsjtx_js8msg_pack_heartbeat(work + pos, n - pos,
            mycall, nmycall, bcn, &l);
        wsjtx_js8msg_pack_compound(work + pos, n - pos,
            cmp, &o);
        wsjtx_js8msg_pack_directed(work + pos, n - pos,
            mycall, nmycall, dir, to, &to_compound, cmd,
            num, &nn);
        likely = total == 0 && nsel == 0 && to[0] == 0 &&
            l == 0 && o == 0;
        if (force_id && likely &&
            !contains_units(work + pos, n - pos, mycall,
            nmycall)) {
            memmove(work + pos + nmycall + 2, work + pos,
                (n - pos) * sizeof(*work));
            if (nmycall)
                memcpy(work + pos, mycall,
                    nmycall * sizeof(*work));
            work[pos + nmycall] = ':';
            work[pos + nmycall + 1] = ' ';
            n += nmycall + 2;
        }
        if (submode == WSJTX_JS8FR_NORMAL) {
            wsjtx_js8msg_pack_data(work + pos, n - pos,
                dat, &m);
        } else {
            wsjtx_js8msg_pack_fast(work + pos, n - pos,
                dat, &m);
            fast = 1;
        }
        if (!has_directed && !has_data && l > 0) {
            use_bcn = 1;
            memcpy(frame, bcn, sizeof(frame));
        } else if (!has_directed && !has_data && o > 0) {
            use_cmp = 1;
            memcpy(frame, cmp, sizeof(frame));
        } else if (!has_directed && !has_data && nn > 0) {
            use_dir = 1;
            has_directed = 1;
            memcpy(frame, dir, sizeof(frame));
        } else if (m > 0) {
            use_dat = 1;
            has_data = 1;
            memcpy(frame, dat, sizeof(frame));
        }
        if (use_bcn) {
            if ((size_t)total < cap) {
                memcpy(frames[total], frame, 13);
                itypes[total] = WSJTX_JS8FR_TX_CALL;
            }
            total++;
            pos += (size_t)l;
        }
        if (use_cmp) {
            if ((size_t)total < cap) {
                memcpy(frames[total], frame, 13);
                itypes[total] = WSJTX_JS8FR_TX_CALL;
            }
            total++;
            pos += (size_t)o;
        }
        if (use_dir) {
            if (mycall_compound || to_compound) {
                size_t need = 1 + nmycall + 1 + nmygrid +
                    1 + strlen(to) + strlen(cmd) +
                    strlen(num) + 1;
                uint16_t *msg =
                    (uint16_t *)malloc(need * sizeof(*msg));
                size_t k, q;
                char de[13] = { 0 };
                char dc[13] = { 0 };
                int dummy = 0;

                if (!msg) {
                    free(work);
                    return -1;
                }
                msg[0] = '`';
                q = 1;
                for (k = 0; k < nmycall; k++)
                    msg[q++] = mycall[k];
                msg[q++] = ' ';
                for (k = 0; k < nmygrid; k++)
                    msg[q++] = mygrid[k];
                wsjtx_js8msg_pack_compound(msg, q, de,
                    &dummy);
                if (de[0] != 0) {
                    if ((size_t)total < cap) {
                        memcpy(frames[total], de, 13);
                        itypes[total] = WSJTX_JS8FR_TX_CALL;
                    }
                    total++;
                }
                msg[0] = '`';
                q = 1;
                for (k = 0; to[k] != 0; k++)
                    msg[q++] = (uint16_t)
                        (unsigned char)to[k];
                for (k = 0; cmd[k] != 0; k++)
                    msg[q++] = (uint16_t)
                        (unsigned char)cmd[k];
                for (k = 0; num[k] != 0; k++)
                    msg[q++] = (uint16_t)
                        (unsigned char)num[k];
                wsjtx_js8msg_pack_compound(msg, q, dc,
                    &dummy);
                if (dc[0] != 0) {
                    if ((size_t)total < cap) {
                        memcpy(frames[total], dc, 13);
                        itypes[total] = WSJTX_JS8FR_TX_CALL;
                    }
                    total++;
                }
                free(msg);
            } else {
                if ((size_t)total < cap) {
                    memcpy(frames[total], frame, 13);
                    itypes[total] = WSJTX_JS8FR_TX_CALL;
                }
                total++;
            }
            pos += (size_t)nn;
            if (wsjtx_js8f_is_cmd_buffered(cmd) && n > pos) {
                int r = wsjtx_js8f_lstrip(work + pos,
                    n - pos, work + pos, workcap - pos);
                int size;

                if (r < 0) {
                    free(work);
                    return -1;
                }
                n = pos + (size_t)r;
                size = wsjtx_js8f_cmd_checksum_size(cmd);
                if (size == 32 || size == 16) {
                    size_t blen = (n - pos) * 3 + 1;
                    char *bytes =
                        (char *)malloc(blen);
                    char sum[7] = { 0 };
                    size_t slen, t;

                    if (!bytes) {
                        free(work);
                        return -1;
                    }
                    {
                        int nb = utf8_encode(work + pos,
                            n - pos, bytes, blen);

                        if (nb < 0) {
                            free(bytes);
                            free(work);
                            return -1;
                        }
                        bytes[nb] = 0;
                    }
                    if (size == 32)
                        wsjtx_js8f_crc32(bytes, sum,
                            sizeof(sum));
                    else
                        wsjtx_js8f_crc16(bytes, sum,
                            sizeof(sum));
                    free(bytes);
                    slen = strlen(sum);
                    if (n + 1 + slen > workcap) {
                        free(work);
                        return -1;
                    }
                    work[n++] = ' ';
                    for (t = 0; t < slen; t++)
                        work[n++] = (uint16_t)
                            (unsigned char)sum[t];
                }
            }
            if (info) {
                copy_field(info->to, to, sizeof(info->to));
                copy_field(info->cmd, cmd,
                    sizeof(info->cmd));
                copy_field(info->num, num,
                    sizeof(info->num));
            }
        }
        if (use_dat) {
            if ((size_t)total < cap) {
                memcpy(frames[total], frame, 13);
                itypes[total] = fast ? WSJTX_JS8FR_TX_DATA :
                    WSJTX_JS8FR_TX_CALL;
            }
            total++;
            pos += (size_t)m;
        }
        /* The oracle loops forever when no pack fits;
         * stop and keep the frames built so far. */
        if (!use_bcn && !use_cmp && !use_dir && !use_dat)
            break;
    }
    free(work);
    if (total > 0 && cap > 0)
        itypes[0] |= WSJTX_JS8FR_TX_FIRST;
    if (total > 0 && (size_t)total <= cap)
        itypes[total - 1] |= WSJTX_JS8FR_TX_LAST;
    return (size_t)total > cap ? -1 : total;
}
