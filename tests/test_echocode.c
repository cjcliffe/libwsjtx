/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/echocode.h>
#include "echocode_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

int main(void)
{
    size_t v, n;
    char label[64];

    n = sizeof(echocode_cases) / sizeof(echocode_cases[0]);
    for (v = 0; v < n; v++) {
        const struct echocode_case *c = &echocode_cases[v];
        wsjtx_echoparam_t p, q;
        int16_t id2[WSJTX_ECHO_NPARAMS];
        int itone[WSJTX_ECHO_NTONES];
        int i, ok;

        wsjtx_echocode_gen(c->call, itone);
        snprintf(label, sizeof(label), "v%d tones", (int)v);
        ok = 1;
        for (i = 0; i < WSJTX_ECHO_NTONES; i++)
            ok = ok && itone[i] == c->itone[i];
        check(label, ok);
        p.ndop = c->ndop;
        p.ndopaudio = c->ndopaudio;
        p.nfrit = c->nfrit;
        p.f1 = c->f1;
        p.fspread = c->fspread;
        p.ndf = c->ndf;
        for (i = 0; i < WSJTX_ECHO_NTONES; i++)
            p.itone[i] = c->itone[i];
        if (c->badidx >= 0)
            p.itone[c->badidx - 1] = c->badval;
        wsjtx_echocode_save(&p, id2);
        memset(&q, 0, sizeof(q));
        for (i = 0; i < WSJTX_ECHO_NTONES; i++)
            q.itone[i] = -5;
        wsjtx_echocode_restore(&q, id2);
        snprintf(label, sizeof(label), "v%d params", (int)v);
        check(label, q.ndop == c->ndop &&
            q.ndopaudio == c->ndopaudio &&
            q.nfrit == c->nfrit && q.f1 == c->f1 &&
            q.fspread == c->fspread && q.ndf == c->ndf);
        snprintf(label, sizeof(label), "v%d restore", (int)v);
        ok = 1;
        for (i = 0; i < WSJTX_ECHO_NTONES; i++)
            ok = ok && q.itone[i] == c->itoneb[i];
        check(label, ok);
    }
    if (fails == 0)
        printf("all ok\n");
    return fails != 0;
}
