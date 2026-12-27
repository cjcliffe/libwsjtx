/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/echoslot.h>
#include "echoslot_vectors.inc"
#include "synth.h"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

static int close_rel(double a, double b, double rel)
{
    double d = a - b;
    double m = b < 0.0 ? -b : b;

    if (d < 0.0)
        d = -d;
    if (m == 0.0)
        return d == 0.0;
    return d <= rel * m;
}

static int close_absf(float a, float b, float tol)
{
    float d = a - b;

    if (d < 0.0f)
        d = -d;
    return d <= tol;
}

static int16_t cap[WSJTX_ECHOSLOT_N];
static float blue[WSJTX_ECHOSLOT_NZ];
static float red[WSJTX_ECHOSLOT_NZ];

static void render_cap(int which)
{
    static const int k1jt[6] = { 21, 2, 20, 30, 0, 0 };
    static const int zeros[6] = { 0, 0, 0, 0, 0, 0 };
    static int16_t pcm[WSJTX_SYNTH_ECHON];

    if (which == 0)
        wsjtx_synth_echo(k1jt, 1500.0f, 0.0f, 10.0f, 10,
            4.0f, 7u, pcm);
    else if (which == 1)
        wsjtx_synth_echo(k1jt, 1500.0f, 0.0f, -15.0f, 10,
            4.0f, 7u, pcm);
    else
        wsjtx_synth_echo(zeros, 1500.0f, 0.0f, -30.0f, 10,
            4.0f, 7u, pcm);
    memcpy(cap, pcm, sizeof(pcm));
    memset(cap + WSJTX_SYNTH_ECHON, 0,
        (WSJTX_ECHOSLOT_N - WSJTX_SYNTH_ECHON) *
        sizeof(int16_t));
}

static size_t row = 0;

static void check_row(wsjtx_echoslot_t *slot,
    const wsjtx_echoreq_t *req, const char *name)
{
    const struct echoslot_row *c = &echoslot_rows[row];
    wsjtx_echores_t res;
    char label[64];
    int i, ok;

    res.nqual = 99;
    memcpy(res.rxcall, "ZZZZZZ", 6);
    res.rxcall[6] = '\0';
    wsjtx_echoslot_run(slot, cap, req, &res, blue, red);
    snprintf(label, sizeof(label), "%s nqual", name);
    check(label, res.nqual == c->nqual);
    snprintf(label, sizeof(label), "%s scores", name);
    check(label, close_rel(res.xlevel, c->xlevel, 1e-5) &&
        close_rel(res.snrdb, c->snrdb, 1e-4) &&
        close_rel(res.db_err, c->db_err, 1e-5) &&
        close_rel(res.dfreq, c->dfreq, 1e-4) &&
        close_rel(res.width, c->width, 1e-6));
    snprintf(label, sizeof(label), "%s rx", name);
    check(label, memcmp(res.rxcall, c->rxcall, 6) == 0);
    snprintf(label, sizeof(label), "%s bpks", name);
    {
        float bpeak = blue[0];
        float rpeak = red[0];
        double bmean = 0.0;
        double rmean = 0.0;

        for (i = 0; i < WSJTX_ECHOSLOT_NZ; i++) {
            if (blue[i] > bpeak)
                bpeak = blue[i];
            if (red[i] > rpeak)
                rpeak = red[i];
            bmean += (double)blue[i];
            rmean += (double)red[i];
        }
        check(label, close_rel(bpeak, c->bpeak, 1e-4) &&
            close_rel(bmean / 4096.0, c->bmean, 1e-4) &&
            close_rel(rpeak, c->rpeak, 1e-4) &&
            close_rel(rmean / 4096.0, c->rmean, 1e-4));
    }
    snprintf(label, sizeof(label), "%s bsl", name);
    ok = 1;
    for (i = 0; i < 64; i++)
        ok = ok && close_absf(blue[i * 64], c->bsl[i],
            1e-3f);
    check(label, ok);
    snprintf(label, sizeof(label), "%s rsl", name);
    ok = 1;
    for (i = 0; i < 64; i++)
        ok = ok && close_absf(red[i * 64], c->rsl[i],
            1e-3f);
    check(label, ok);
    row++;
}

static void base_req(wsjtx_echoreq_t *req)
{
    memset(req, 0, sizeof(*req));
    req->f1 = 1500.0f;
    req->width = 4.0f;
    req->fspread_self = 4.0f;
    req->fspread_dx = 4.0f;
    memcpy(req->txcall, "K1JT  ", 6);
    req->txcall[6] = '\0';
}

int main(void)
{
    wsjtx_echoslot_t *slot;
    wsjtx_echoreq_t req;
    char name[32];
    int k;

    slot = wsjtx_echoslot_alloc();
    if (slot == NULL) {
        printf("FAIL alloc\n");
        return 1;
    }
    base_req(&req);
    req.navg = 1;
    req.clear = 1;
    render_cap(0);
    for (k = 0; k < WSJTX_ECHOSLOT_NZ; k++) {
        blue[k] = 999.0f;
        red[k] = 999.0f;
    }
    check_row(slot, &req, "astr");
    wsjtx_echoslot_free(slot);
    slot = wsjtx_echoslot_alloc();
    base_req(&req);
    req.navg = 5;
    for (k = 0; k < 5; k++) {
        req.clear = k == 0 ? 1 : 0;
        render_cap(1);
        snprintf(name, sizeof(name), "bweak%d", k);
        check_row(slot, &req, name);
    }
    wsjtx_echoslot_free(slot);
    slot = wsjtx_echoslot_alloc();
    base_req(&req);
    req.navg = 3;
    for (k = 0; k < 3; k++) {
        req.clear = k == 0 ? 1 : 0;
        render_cap(2);
        snprintf(name, sizeof(name), "cnoise%d", k);
        check_row(slot, &req, name);
    }
    wsjtx_echoslot_free(slot);
    slot = wsjtx_echoslot_alloc();
    base_req(&req);
    for (k = 0; k < 5; k++) {
        req.navg = k < 3 ? 5 : 2;
        req.clear = k == 0 ? 1 : 0;
        render_cap(1);
        snprintf(name, sizeof(name), "ddepth%d", k);
        check_row(slot, &req, name);
    }
    wsjtx_echoslot_free(slot);
    slot = wsjtx_echoslot_alloc();
    base_req(&req);
    req.navg = 1;
    req.clear = 1;
    req.width = 40.0f;
    req.diskdata = 1;
    render_cap(0);
    check_row(slot, &req, "edisk");
    wsjtx_echoslot_free(slot);
    slot = wsjtx_echoslot_alloc();
    base_req(&req);
    req.navg = 1;
    req.clear = 1;
    req.echocall = 1;
    memcpy(req.txcall, "W9XYZ ", 6);
    render_cap(0);
    check_row(slot, &req, "freal");
    check("freal tones", memcmp((uint8_t *)cap + 24,
        "\x21\x0a\x22\x23\x24\x00", 6) == 0);
    wsjtx_echoslot_free(slot);
    slot = wsjtx_echoslot_alloc();
    base_req(&req);
    req.navg = 1;
    req.clear = 1;
    req.ndop = -2000;
    render_cap(0);
    for (k = 0; k < WSJTX_ECHOSLOT_NZ; k++) {
        blue[k] = 999.0f;
        red[k] = 999.0f;
    }
    check_row(slot, &req, "gabort");
    wsjtx_echoslot_free(slot);
    slot = wsjtx_echoslot_alloc();
    base_req(&req);
    req.navg = 1;
    req.clear = 1;
    req.nauto = 1;
    req.fspread_self = 50.0f;
    render_cap(0);
    check_row(slot, &req, "hauto");
    wsjtx_echoslot_free(slot);
    slot = wsjtx_echoslot_alloc();
    base_req(&req);
    req.navg = 3;
    for (k = 0; k < 4; k++) {
        req.clear = (k == 0 || k == 2) ? 1 : 0;
        render_cap(1);
        snprintf(name, sizeof(name), "iclear%d", k);
        check_row(slot, &req, name);
    }
    wsjtx_echoslot_free(slot);
    check("row count",
        row == sizeof(echoslot_rows) /
            sizeof(echoslot_rows[0]));
    if (fails == 0)
        printf("all ok\n");
    return fails != 0;
}
