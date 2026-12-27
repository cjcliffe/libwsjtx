/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/jt77code.h>
#include <wsjtx/msk144code.h>
#include <wsjtx/msk144demod.h>
#include <wsjtx/msk144sync.h>
#include "synth.h"
#include "msk144demod_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

/* Stage tolerances across the phase estimate, matched
 * filter, and decoder stages. */
#define SB_ABS 1e-2f
#define SB_REL 1e-2f

static float worst_abs;
static float worst_rel;
static float worst_got;
static float worst_want;

static int closetol(float got, float want, float abstol,
    float reltol)
{
    float d = fabsf(got - want);

    if (d > worst_abs) {
        worst_abs = d;
        worst_got = got;
        worst_want = want;
    }
    if (fabsf(want) > 1e-30f && d / fabsf(want) > worst_rel)
        worst_rel = d / fabsf(want);
    return d <= abstol + reltol * fabsf(want);
}

static void report(int v, const char *what, int ok)
{
    char label[64];

    snprintf(label, sizeof(label), "v%d %s", v, what);
    if (!ok) {
        printf("WORST %s: abs %.3g rel %.3g got %.9g want %.9g\n",
            label, worst_abs, worst_rel, worst_got, worst_want);
    }
    check(label, ok);
}

static int16_t pcm[WSJTX_SYNTH_MSK144N];
static float dd[WSJTX_MSK144SYNC_NBLOCK];
static wsjtx_complex_f cc[WSJTX_MSK144SYNC_NFFT];
static wsjtx_complex_f cdat[8 * WSJTX_MSK144SYNC_NSPM];
static wsjtx_complex_f cav[WSJTX_MSK144SYNC_NSPM];
static wsjtx_complex_f ct[WSJTX_MSK144SYNC_NSPM];

static void render_fixture(int fixture, const int *itone)
{
    switch (fixture) {
    case 0:
        wsjtx_synth_msk144(itone, 8, 1500.0f, 10.0f, 0.0f, 7u,
            pcm);
        break;
    case 1:
        wsjtx_synth_msk144(itone, 8, 1500.0f, -3.0f, 0.0f, 11u,
            pcm);
        break;
    case 2:
        wsjtx_synth_msk144(itone, 8, 1600.0f, 10.0f, 0.0f, 7u,
            pcm);
        break;
    default:
        wsjtx_synth_noisen(13u, pcm, WSJTX_SYNTH_MSK144N);
        break;
    }
}

int main(void)
{
    wsjtx_jt77code_t *code = wsjtx_jt77code_alloc();
    wsjtx_msk144code_t *mc = wsjtx_msk144code_alloc();
    wsjtx_msk144sync_t *s = wsjtx_msk144sync_alloc();
    wsjtx_msk144demod_t *d = wsjtx_msk144demod_alloc();
    char msgsent[38];
    char msgreceived[38];
    int itone[144], itype;
    int lastfx = -1;
    size_t v, n;

    wsjtx_msk144code_genmsk(mc, code, "KA1ABC WB9XYZ EN37", 0,
        msgsent, itone, &itype);
    n = sizeof(mskdemod_cases) / sizeof(mskdemod_cases[0]);
    for (v = 0; v < n; v++) {
        const struct mskdemod_case *c = &mskdemod_cases[v];
        int navmask[8];
        int npklocs[2];
        int nsuccess, ndecsuccess, ic0, i, ok;
        float fest, xmax, softbits[144];
        char label[64];

        if (c->fixture != lastfx) {
            render_fixture(c->fixture, itone);
            lastfx = c->fixture;
        }
        for (i = 0; i < WSJTX_MSK144SYNC_NBLOCK; i++)
            dd[i] = (float)pcm[c->pos - 1 + i];
        wsjtx_msk144sync_analytic(s, dd,
            WSJTX_MSK144SYNC_NBLOCK, cc);
        for (i = 0; i < c->nframes; i++)
            navmask[i] = (c->mask[i] == '1') ? 1 : 0;
        for (i = 0; i < c->nframes * WSJTX_MSK144SYNC_NSPM;
            i++) {
            cdat[i] = cc[i];
        }
        wsjtx_msk144sync_search(s, cdat, c->nframes, c->ntol,
            c->delf, navmask, 2, c->fc, &fest, npklocs,
            &nsuccess, &xmax, cav);
        if (nsuccess == 0) {
            snprintf(label, sizeof(label), "v%d sync", (int)v);
            check(label, 0);
            continue;
        }
        ic0 = npklocs[c->ipk - 1];
        if (c->is == 2)
            ic0 = (ic0 - 1 > 1) ? ic0 - 1 : 1;
        if (c->is == 3)
            ic0 = (ic0 + 1 < 864) ? ic0 + 1 : 864;
        for (i = 0; i < WSJTX_MSK144SYNC_NSPM; i++)
            ct[i] = cav[(i + ic0 - 1) % 864];
        wsjtx_msk144demod_demod(d, code, ct, softbits,
            msgreceived, &ndecsuccess);
        worst_abs = 0.0f;
        worst_rel = 0.0f;
        ok = 1;
        for (i = 0; i < 144; i++) {
            ok = closetol(softbits[i], (float)c->soft[i],
                SB_ABS, SB_REL) && ok;
        }
        report((int)v, "softbits", ok);
        snprintf(label, sizeof(label), "v%d msg", (int)v);
        check(label, memcmp(msgreceived, c->msg, 37) == 0 &&
            msgreceived[37] == '\0');
        snprintf(label, sizeof(label), "v%d nsuccess", (int)v);
        check(label, ndecsuccess == c->nsuccess);
    }
    wsjtx_msk144demod_free(d);
    wsjtx_msk144sync_free(s);
    wsjtx_msk144code_free(mc);
    wsjtx_jt77code_free(code);
    if (fails == 0)
        printf("all ok\n");
    return fails != 0;
}
