/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/jttycode.h>
#include <wsjtx/jttyfec.h>
#include <wsjtx/jttyrx.h>
#include <wsjtx/jttyslot.h>
#include "jttyrx_vectors.inc"
#include "synth.h"

/* Callback float tolerances. f1 follows the slot
 * headroom; start/latest stay under a microsecond. */
#define RX_F1_TOL 1e-3f
#define RX_TS_TOL 1e-6

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

static int close_absf(float a, float b, float tol)
{
    float d = a - b;

    if (d < 0.0f)
        d = -d;
    return d <= tol;
}

static int close_absd(double a, double b, double tol)
{
    double d = a - b;

    if (d < 0.0)
        d = -d;
    return d <= tol;
}

static int16_t *mix;
static int mix_cap;

static void mix_reset(int n)
{
    if (n > mix_cap) {
        free(mix);
        mix = malloc((size_t)n * sizeof(int16_t));
        mix_cap = n;
    }
    memset(mix, 0, (size_t)n * sizeof(*mix));
}

static void mix_noise(unsigned seed, int total)
{
    wsjtx_synth_noisen(seed, mix, total);
}

static void mix_add(const int *tones, int nsym, int nsps,
    float f0, float snr, float xdt, unsigned seed,
    int total)
{
    int16_t *tmp = malloc((size_t)total * sizeof(int16_t));
    int n;

    wsjtx_synth_jtty(tones, nsym, nsps, f0, snr, xdt, seed,
        tmp, total);
    for (n = 0; n < total; n++) {
        int v = (int)mix[n] + (int)tmp[n];

        if (v > 32767)
            v = 32767;
        else if (v < -32768)
            v = -32768;
        mix[n] = (int16_t)v;
    }
    free(tmp);
}

static int render_msg(wsjtx_jttycode_t *code, const char *msg,
    int first, int nf, int *tones)
{
    char mbuf[82];
    char frames[16][35];
    int starts[16];
    int got;
    int f;
    int i;

    memcpy(mbuf, msg, strlen(msg) + 1);
    got = wsjtx_jttycode_pack(code, mbuf, 0, 1, frames,
        starts);
    if (got < first + nf)
        return -1;
    for (f = 0; f < nf; f++) {
        int payload[34];

        for (i = 0; i < 34; i++)
            payload[i] = frames[first + f][i] - '0';
        wsjtx_jttyfec_frame(payload, tones + f * 59);
    }
    return 0;
}

static char take_text[32 * 80];
static int64_t take_ids[32];
static float take_freqs[32];
static double take_starts[32];
static double take_latest[32];
static int take_terms[32];
static int take_snrs[32];

static void check_upd(const char *tag, int got,
    const jttyrx_upd_t *want, int nwant)
{
    char label[96];
    int i;

    snprintf(label, sizeof(label), "%s count", tag);
    if (got != nwant) {
        printf("  %s: got %d want %d\n", tag, got, nwant);
        check(label, 0);
        return;
    }
    check(label, 1);
    for (i = 0; i < got; i++) {
        const jttyrx_upd_t *u = &want[i];
        char exp[80];

        snprintf(label, sizeof(label), "%s u%d id", tag, i);
        check(label, take_ids[i] == u->id);
        snprintf(label, sizeof(label), "%s u%d f1", tag, i);
        if (!close_absf(take_freqs[i], u->f1, RX_F1_TOL)) {
            printf("  %s u%d: f1 got %.9g want %.9g\n",
                tag, i, take_freqs[i], u->f1);
            check(label, 0);
        } else {
            check(label, 1);
        }
        snprintf(label, sizeof(label), "%s u%d start", tag,
            i);
        if (!close_absd(take_starts[i], u->start,
            RX_TS_TOL)) {
            printf("  %s u%d: start got %.17g want %.17g\n",
                tag, i, take_starts[i], u->start);
            check(label, 0);
        } else {
            check(label, 1);
        }
        snprintf(label, sizeof(label), "%s u%d latest", tag,
            i);
        if (!close_absd(take_latest[i], u->latest,
            RX_TS_TOL)) {
            printf("  %s u%d: latest got %.17g want %.17g\n",
                tag, i, take_latest[i], u->latest);
            check(label, 0);
        } else {
            check(label, 1);
        }
        snprintf(label, sizeof(label), "%s u%d meta", tag,
            i);
        check(label, take_snrs[i] == u->snr &&
            take_terms[i] == u->term);
        memset(exp, ' ', sizeof(exp));
        memcpy(exp, u->text, strlen(u->text));
        snprintf(label, sizeof(label), "%s u%d text", tag,
            i);
        if (memcmp(take_text + i * 80, exp, 80) != 0) {
            printf("  %s u%d: text mismatch want |%s|\n",
                tag, i, u->text);
            check(label, 0);
        } else {
            check(label, 1);
        }
        snprintf(label, sizeof(label), "%s u%d len", tag,
            i);
        {
            int len = 80;

            while (len > 0 &&
                take_text[i * 80 + len - 1] == ' ')
                len--;
            check(label, len == u->len);
        }
    }
}

/* Drive one feed script: block-sized process calls
 * from base with take after each, then optional
 * final and end takes. retain drops audio below
 * next_required between calls. */
static void run_case(const char *tag, int nsps, int total,
    int block, int max_steps, int64_t base, int retain,
    const jttyrx_feed_t *feeds, int nfeeds,
    int has_final, int final_rc, int64_t final_next,
    const jttyrx_take_t *ftake, const jttyrx_take_t *etake,
    int end_reason)
{
    wsjtx_jttyrx_t *r = wsjtx_jttyrx_alloc();
    char label[96];
    int64_t avail;
    int64_t first;
    int i;

    if (r == NULL) {
        check(tag, 0);
        return;
    }
    wsjtx_jttyrx_begin(r, base, base, nsps);
    avail = base;
    first = base;
    i = 0;
    while (avail < base + total) {
        int64_t stop = avail + block - 1;
        int count;
        int rc;
        int got;

        if (stop > base + total - 1)
            stop = base + total - 1;
        count = (int)(stop - first + 1);
        rc = wsjtx_jttyrx_process(r, mix + first - base,
            count, first, stop, max_steps, 200, 2800,
            1500.0f, 100.0f);
        snprintf(label, sizeof(label), "%s feed%d rc", tag,
            i);
        check(label, i < nfeeds && rc == feeds[i].rc);
        snprintf(label, sizeof(label), "%s feed%d next",
            tag, i);
        check(label, i < nfeeds &&
            wsjtx_jttyrx_next_search(r) == feeds[i].next);
        snprintf(label, sizeof(label), "%s feed%d req", tag,
            i);
        check(label, i < nfeeds &&
            wsjtx_jttyrx_next_required(r) == feeds[i].req);
        got = wsjtx_jttyrx_take(r, 32, take_text, take_ids,
            take_freqs, take_starts, take_latest,
            take_terms, take_snrs);
        snprintf(label, sizeof(label), "%s feed%d", tag, i);
        if (i < nfeeds)
            check_upd(label, got, feeds[i].upd,
                feeds[i].nupd);
        if (retain)
            first = wsjtx_jttyrx_next_required(r);
        avail = stop + 1;
        i++;
    }
    snprintf(label, sizeof(label), "%s nfeeds", tag);
    check(label, i == nfeeds);
    if (has_final) {
        int rc;
        int got;

        rc = wsjtx_jttyrx_process_final(r, mix, total, base,
            base + total - 1, 1000, 200, 2800, 1500.0f,
            100.0f);
        snprintf(label, sizeof(label), "%s final rc", tag);
        check(label, rc == final_rc);
        snprintf(label, sizeof(label), "%s final next", tag);
        check(label,
            wsjtx_jttyrx_next_search(r) == final_next);
        got = wsjtx_jttyrx_take(r, 32, take_text, take_ids,
            take_freqs, take_starts, take_latest,
            take_terms, take_snrs);
        snprintf(label, sizeof(label), "%s final", tag);
        check_upd(label, got, ftake->upd, ftake->nupd);
    }
    wsjtx_jttyrx_end(r, end_reason);
    {
        int got = wsjtx_jttyrx_take(r, 32, take_text,
            take_ids, take_freqs, take_starts, take_latest,
            take_terms, take_snrs);

        snprintf(label, sizeof(label), "%s end", tag);
        check_upd(label, got, etake->upd, etake->nupd);
    }
    wsjtx_jttyrx_free(r);
}

#define NFEEDS(t) \
    (sizeof(jttyrx_feeds_##t) / sizeof(jttyrx_feeds_##t[0]))

int main(void)
{
    wsjtx_jttycode_t *code = wsjtx_jttycode_alloc();
    int tones[16 * 59];
    char label[96];

    if (code == NULL) {
        printf("FAIL alloc\n");
        return 1;
    }
    /* single320: direct render, whole feed, no final. */
    if (render_msg(code, "CQ K1ABC CQ", 0, 1, tones) != 0) {
        check("single320 render", 0);
    } else {
        mix_reset(47200);
        wsjtx_synth_jtty(tones, 59, 320, 1500.0f, 10.0f,
            0.1f, 7u, mix, 47200);
        run_case("single320", 320, 47200, 47200, 1000, 1,
            0, jttyrx_feeds_single320,
            (int)NFEEDS(single320), 0, 0, 0,
            &jttyrx_final_single320, &jttyrx_end_single320,
            3);
    }
    /* stream1s/trickle/retain share one mix. */
    mix_reset(16 * 12000);
    mix_noise(11u, 16 * 12000);
    if (render_msg(code, "CQ K1ABC CQ", 0, 1, tones) != 0) {
        check("stream render cq", 0);
    } else {
        mix_add(tones, 59, 384, 1500.0f, 10.0f, 1.0f, 11u,
            16 * 12000);
    }
    if (render_msg(code, "WB9XYZ 599 123", 0, 2, tones) !=
        0) {
        check("stream render exch", 0);
    } else {
        mix_add(tones, 118, 384, 1500.0f, 10.0f, 8.0f, 77u,
            16 * 12000);
    }
    run_case("stream1s", 384, 16 * 12000, 12000, 1000, 1, 0,
        jttyrx_feeds_stream1s, (int)NFEEDS(stream1s),
        jttyrx_has_final_stream1s, jttyrx_final_rc_stream1s,
        jttyrx_final_next_stream1s, &jttyrx_final_stream1s,
        &jttyrx_end_stream1s, 3);
    run_case("trickle", 384, 16 * 12000, 2400, 2, 1, 0,
        jttyrx_feeds_trickle, (int)NFEEDS(trickle),
        jttyrx_has_final_trickle, jttyrx_final_rc_trickle,
        jttyrx_final_next_trickle, &jttyrx_final_trickle,
        &jttyrx_end_trickle, 3);
    run_case("retain", 384, 16 * 12000, 12000, 1000, 1, 1,
        jttyrx_feeds_retain, (int)NFEEDS(retain),
        jttyrx_has_final_retain, jttyrx_final_rc_retain,
        jttyrx_final_next_retain, &jttyrx_final_retain,
        &jttyrx_end_retain, 3);
    /* ragchew: seven frames at 2s. */
    mix_reset(20 * 12000);
    mix_noise(21u, 20 * 12000);
    if (render_msg(code, "HELLO WORLD THIS IS A RAGCHEW TEST",
        0, 7, tones) != 0) {
        check("ragchew render", 0);
    } else {
        mix_add(tones, 7 * 59, 384, 1500.0f, 10.0f, 2.0f,
            21u, 20 * 12000);
    }
    run_case("ragchew", 384, 20 * 12000, 12000, 1000, 1, 0,
        jttyrx_feeds_ragchew, (int)NFEEDS(ragchew),
        jttyrx_has_final_ragchew, jttyrx_final_rc_ragchew,
        jttyrx_final_next_ragchew, &jttyrx_final_ragchew,
        &jttyrx_end_ragchew, 3);
    /* frag: first frame only, expires. */
    mix_reset(20 * 12000);
    mix_noise(61u, 20 * 12000);
    if (render_msg(code, "WB9XYZ 599 123", 0, 1, tones) !=
        0) {
        check("frag render", 0);
    } else {
        mix_add(tones, 59, 384, 1500.0f, 10.0f, 1.0f, 61u,
            20 * 12000);
    }
    run_case("frag", 384, 20 * 12000, 12000, 1000, 1, 0,
        jttyrx_feeds_frag, (int)NFEEDS(frag),
        jttyrx_has_final_frag, jttyrx_final_rc_frag,
        jttyrx_final_next_frag, &jttyrx_final_frag,
        &jttyrx_end_frag, 3);
    /* tailcut/tailcut2 share one mix, end 3 vs 2. */
    mix_reset(14 * 12000);
    mix_noise(31u, 14 * 12000);
    if (render_msg(code, "WB9XYZ 599 123", 0, 2, tones) !=
        0) {
        check("tailcut render", 0);
    } else {
        mix_add(tones, 118, 384, 1500.0f, 10.0f, 12.0f,
            31u, 14 * 12000);
    }
    run_case("tailcut", 384, 14 * 12000, 12000, 1000, 1, 0,
        jttyrx_feeds_tailcut, (int)NFEEDS(tailcut),
        jttyrx_has_final_tailcut, jttyrx_final_rc_tailcut,
        jttyrx_final_next_tailcut, &jttyrx_final_tailcut,
        &jttyrx_end_tailcut, 3);
    run_case("tailcut2", 384, 14 * 12000, 12000, 1000, 1, 0,
        jttyrx_feeds_tailcut2, (int)NFEEDS(tailcut2),
        jttyrx_has_final_tailcut2,
        jttyrx_final_rc_tailcut2,
        jttyrx_final_next_tailcut2, &jttyrx_final_tailcut2,
        &jttyrx_end_tailcut2, 2);
    /* gridoff: absolute stream at 50001. */
    mix_reset(16 * 12000);
    mix_noise(41u, 16 * 12000);
    if (render_msg(code, "CQ K1ABC CQ", 0, 1, tones) != 0) {
        check("gridoff render cq", 0);
    } else {
        mix_add(tones, 59, 384, 1500.0f, 10.0f, 1.0f, 41u,
            16 * 12000);
    }
    if (render_msg(code, "WB9XYZ 599 123", 0, 2, tones) !=
        0) {
        check("gridoff render exch", 0);
    } else {
        mix_add(tones, 118, 384, 1500.0f, 10.0f, 8.0f, 43u,
            16 * 12000);
    }
    run_case("gridoff", 384, 16 * 12000, 12000, 1000, 50001,
        0, jttyrx_feeds_gridoff, (int)NFEEDS(gridoff),
        jttyrx_has_final_gridoff, jttyrx_final_rc_gridoff,
        jttyrx_final_next_gridoff, &jttyrx_final_gridoff,
        &jttyrx_end_gridoff, 3);
    /* dualctx: two contexts over one mix. */
    mix_reset(16 * 12000);
    mix_noise(51u, 16 * 12000);
    if (render_msg(code, "CQ K1ABC CQ", 0, 1, tones) != 0) {
        check("dual render cq", 0);
    } else {
        mix_add(tones, 59, 384, 1500.0f, 10.0f, 1.0f, 51u,
            16 * 12000);
    }
    if (render_msg(code, "599 123", 0, 1, tones) != 0) {
        check("dual render rep", 0);
    } else {
        mix_add(tones, 59, 384, 2100.0f, 10.0f, 8.0f, 53u,
            16 * 12000);
    }
    {
        wsjtx_jttyrx_t *r1 = wsjtx_jttyrx_alloc();
        wsjtx_jttyrx_t *r2 = wsjtx_jttyrx_alloc();
        int64_t avail = 1;
        int total = 16 * 12000;
        int i = 0;
        int n1 = (int)NFEEDS(dualctx1);
        int n2 = (int)NFEEDS(dualctx2);

        if (r1 == NULL || r2 == NULL) {
            check("dual alloc", 0);
        } else {
            wsjtx_jttyrx_begin(r1, 1, 1, 384);
            wsjtx_jttyrx_begin(r2, 1, 1, 384);
            while (avail <= total) {
                int64_t stop = avail + 24000 - 1;
                int count;
                int rc1;
                int rc2;
                int g1;
                int g2;

                if (stop > total)
                    stop = total;
                count = (int)stop;
                rc1 = wsjtx_jttyrx_process(r1, mix, count,
                    1, stop, 1000, 200, 2800, 1500.0f,
                    100.0f);
                rc2 = wsjtx_jttyrx_process(r2, mix, count,
                    1, stop, 1000, 200, 2800, 1500.0f,
                    100.0f);
                snprintf(label, sizeof(label),
                    "dualctx feed%d rc", i);
                check(label, i < n1 && i < n2 &&
                    rc1 == jttyrx_feeds_dualctx1[i].rc &&
                    rc2 == jttyrx_feeds_dualctx2[i].rc);
                snprintf(label, sizeof(label),
                    "dualctx feed%d cursors", i);
                check(label, i < n1 && i < n2 &&
                    wsjtx_jttyrx_next_search(r1) ==
                    jttyrx_feeds_dualctx1[i].next &&
                    wsjtx_jttyrx_next_required(r1) ==
                    jttyrx_feeds_dualctx1[i].req &&
                    wsjtx_jttyrx_next_search(r2) ==
                    jttyrx_feeds_dualctx2[i].next &&
                    wsjtx_jttyrx_next_required(r2) ==
                    jttyrx_feeds_dualctx2[i].req);
                g1 = wsjtx_jttyrx_take(r1, 32, take_text,
                    take_ids, take_freqs, take_starts,
                    take_latest, take_terms, take_snrs);
                snprintf(label, sizeof(label),
                    "dualctx1 feed%d", i);
                if (i < n1)
                    check_upd(label, g1,
                        jttyrx_feeds_dualctx1[i].upd,
                        jttyrx_feeds_dualctx1[i].nupd);
                g2 = wsjtx_jttyrx_take(r2, 32, take_text,
                    take_ids, take_freqs, take_starts,
                    take_latest, take_terms, take_snrs);
                snprintf(label, sizeof(label),
                    "dualctx2 feed%d", i);
                if (i < n2)
                    check_upd(label, g2,
                        jttyrx_feeds_dualctx2[i].upd,
                        jttyrx_feeds_dualctx2[i].nupd);
                avail = stop + 1;
                i++;
            }
            check("dualctx nfeeds", i == n1 && i == n2);
            wsjtx_jttyrx_end(r1, 3);
            wsjtx_jttyrx_end(r2, 3);
            {
                int g1 = wsjtx_jttyrx_take(r1, 32, take_text,
                    take_ids, take_freqs, take_starts,
                    take_latest, take_terms, take_snrs);
                int g2 = wsjtx_jttyrx_take(r2, 32, take_text,
                    take_ids, take_freqs, take_starts,
                    take_latest, take_terms, take_snrs);

                check_upd("dualctx1 end", g1,
                    jttyrx_end_dualctx1.upd,
                    jttyrx_end_dualctx1.nupd);
                check_upd("dualctx2 end", g2,
                    jttyrx_end_dualctx2.upd,
                    jttyrx_end_dualctx2.nupd);
            }
            wsjtx_jttyrx_free(r1);
            wsjtx_jttyrx_free(r2);
        }
    }
    /* Contract checks without oracle vectors. */
    {
        wsjtx_jttyrx_t *r = wsjtx_jttyrx_alloc();
        int16_t one[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };

        check("null process",
            wsjtx_jttyrx_process(NULL, one, 8, 1, 8, 1,
                200, 2800, 1500.0f, 100.0f) == -1);
        check("null take",
            wsjtx_jttyrx_take(NULL, 32, take_text, take_ids,
                take_freqs, take_starts, take_latest,
                take_terms, take_snrs) == 0);
        check("null next",
            wsjtx_jttyrx_next_search(NULL) == -1 &&
            wsjtx_jttyrx_next_required(NULL) == -1);
        if (r != NULL) {
            check("process before begin",
                wsjtx_jttyrx_process(r, one, 8, 1, 8, 1,
                    200, 2800, 1500.0f, 100.0f) == -1);
            check("take before begin",
                wsjtx_jttyrx_take(r, 32, take_text, take_ids,
                    take_freqs, take_starts, take_latest,
                    take_terms, take_snrs) == 0);
            wsjtx_jttyrx_begin(r, 1, 1, 999);
            check("bad nsps stays stopped",
                wsjtx_jttyrx_process(r, one, 8, 1, 8, 1,
                    200, 2800, 1500.0f, 100.0f) == -1);
            wsjtx_jttyrx_begin(r, 1, 1, 384);
            check("fresh cursors",
                wsjtx_jttyrx_next_search(r) == 1 &&
                wsjtx_jttyrx_next_required(r) == 1);
            check("empty steps",
                wsjtx_jttyrx_process(r, one, 8, 1, 8, 0,
                    200, 2800, 1500.0f, 100.0f) == 0);
            check("short feed",
                wsjtx_jttyrx_process(r, one, 8, 1, 8, 1000,
                    200, 2800, 1500.0f, 100.0f) == 0);
            check("first past required",
                wsjtx_jttyrx_process(r, one, 8, 100, 107, 1,
                    200, 2800, 1500.0f, 100.0f) == -2);
            check("null take arrays",
                wsjtx_jttyrx_take(r, 32, NULL, take_ids,
                    take_freqs, take_starts, take_latest,
                    take_terms, take_snrs) == 0);
            wsjtx_jttyrx_end(r, 3);
            check("process after end",
                wsjtx_jttyrx_process(r, one, 8, 1, 8, 1,
                    200, 2800, 1500.0f, 100.0f) == -1);
            wsjtx_jttyrx_free(r);
        } else {
            check("contract alloc", 0);
        }
    }
    /* Merged take: run stream1s without takes, then
     * drain in two partial takes. */
    {
        wsjtx_jttyrx_t *r = wsjtx_jttyrx_alloc();

        if (r == NULL) {
            check("merge alloc", 0);
        } else {
            int64_t avail = 1;
            int total = 16 * 12000;
            int g1;
            int g2;

            mix_reset(16 * 12000);
            mix_noise(11u, 16 * 12000);
            if (render_msg(code, "CQ K1ABC CQ", 0, 1,
                tones) == 0)
                mix_add(tones, 59, 384, 1500.0f, 10.0f,
                    1.0f, 11u, 16 * 12000);
            if (render_msg(code, "WB9XYZ 599 123", 0, 2,
                tones) == 0)
                mix_add(tones, 118, 384, 1500.0f, 10.0f,
                    8.0f, 77u, 16 * 12000);
            wsjtx_jttyrx_begin(r, 1, 1, 384);
            while (avail <= total) {
                int64_t stop = avail + 12000 - 1;
                int count;

                if (stop > total)
                    stop = total;
                count = (int)stop;
                wsjtx_jttyrx_process(r, mix, count, 1, stop,
                    1000, 200, 2800, 1500.0f, 100.0f);
                avail = stop + 1;
            }
            g1 = wsjtx_jttyrx_take(r, 1, take_text, take_ids,
                take_freqs, take_starts, take_latest,
                take_terms, take_snrs);
            check("merge take one", g1 == 1 &&
                take_ids[0] == 1 && take_terms[0] == 1);
            g2 = wsjtx_jttyrx_take(r, 32, take_text,
                take_ids, take_freqs, take_starts,
                take_latest, take_terms, take_snrs);
            check("merge take rest", g2 == 1 &&
                take_ids[0] == 2 && take_terms[0] == 1);
            wsjtx_jttyrx_end(r, 3);
            wsjtx_jttyrx_free(r);
        }
    }
    /* Retro-window shortfall returns -2. */
    {
        wsjtx_jttyrx_t *r = wsjtx_jttyrx_alloc();

        if (r == NULL) {
            check("retro alloc", 0);
        } else {
            int rc;

            mix_reset(16 * 12000);
            mix_noise(11u, 16 * 12000);
            if (render_msg(code, "CQ K1ABC CQ", 0, 1,
                tones) == 0)
                mix_add(tones, 59, 384, 1500.0f, 10.0f,
                    1.0f, 11u, 16 * 12000);
            if (render_msg(code, "WB9XYZ 599 123", 0, 2,
                tones) == 0)
                mix_add(tones, 118, 384, 1500.0f, 10.0f,
                    8.0f, 77u, 16 * 12000);
            wsjtx_jttyrx_begin(r, 1, 1, 384);
            wsjtx_jttyrx_process(r, mix, 60000, 1, 60000, 3,
                200, 2800, 1500.0f, 100.0f);
            check("retro ready",
                wsjtx_jttyrx_next_search(r) == 11329);
            /* Retro still queued: a short buffer misses
             * its window while first stays covered. */
            rc = wsjtx_jttyrx_process(r, mix, 20000, 1,
                20000, 1000, 200, 2800, 1500.0f, 100.0f);
            check("retro shortfall", rc == -2);
            rc = wsjtx_jttyrx_process(r, mix, 60000, 1,
                60000, 1000, 200, 2800, 1500.0f, 100.0f);
            check("retro resumes", rc > 0);
            wsjtx_jttyrx_free(r);
        }
    }
    /* Double begin flushes actives as ended. */
    {
        wsjtx_jttyrx_t *r = wsjtx_jttyrx_alloc();

        if (r == NULL) {
            check("rebegin alloc", 0);
        } else {
            int got;

            mix_reset(20 * 12000);
            mix_noise(61u, 20 * 12000);
            if (render_msg(code, "WB9XYZ 599 123", 0, 1,
                tones) == 0)
                mix_add(tones, 59, 384, 1500.0f, 10.0f,
                    1.0f, 61u, 20 * 12000);
            wsjtx_jttyrx_begin(r, 1, 1, 384);
            wsjtx_jttyrx_process(r, mix, 48000, 1, 48000,
                1000, 200, 2800, 1500.0f, 100.0f);
            wsjtx_jttyrx_begin(r, 1, 1, 384);
            got = wsjtx_jttyrx_take(r, 32, take_text,
                take_ids, take_freqs, take_starts,
                take_latest, take_terms, take_snrs);
            check("rebegin flush", got == 1 &&
                take_terms[0] ==
                    WSJTX_JTTYSLOT_RECEPTION_ENDED);
            wsjtx_jttyrx_free(r);
        }
    }
    /* Final twice: the window searches once. */
    {
        wsjtx_jttyrx_t *r = wsjtx_jttyrx_alloc();

        if (r == NULL) {
            check("refinal alloc", 0);
        } else {
            int total = 16 * 12000;
            int rc1;
            int rc2;
            int got;

            mix_reset(total);
            mix_noise(11u, total);
            if (render_msg(code, "CQ K1ABC CQ", 0, 1,
                tones) == 0)
                mix_add(tones, 59, 384, 1500.0f, 10.0f,
                    1.0f, 11u, total);
            if (render_msg(code, "WB9XYZ 599 123", 0, 2,
                tones) == 0)
                mix_add(tones, 118, 384, 1500.0f, 10.0f,
                    8.0f, 77u, total);
            wsjtx_jttyrx_begin(r, 1, 1, 384);
            wsjtx_jttyrx_process(r, mix, total, 1, total,
                1000, 200, 2800, 1500.0f, 100.0f);
            rc1 = wsjtx_jttyrx_process_final(r, mix, total,
                1, total, 1000, 200, 2800, 1500.0f,
                100.0f);
            got = wsjtx_jttyrx_take(r, 32, take_text,
                take_ids, take_freqs, take_starts,
                take_latest, take_terms, take_snrs);
            (void)got;
            rc2 = wsjtx_jttyrx_process_final(r, mix, total,
                1, total, 1000, 200, 2800, 1500.0f,
                100.0f);
            check("refinal once", rc1 == 1 && rc2 == 0);
            wsjtx_jttyrx_end(r, 3);
            wsjtx_jttyrx_free(r);
        }
    }
    free(mix);
    wsjtx_jttycode_free(code);
    if (fails != 0)
        return 1;
    printf("jttyrx: all ok\n");
    return 0;
}
