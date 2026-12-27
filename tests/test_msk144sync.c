/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/jt77code.h>
#include <wsjtx/msk144code.h>
#include <wsjtx/msk144sync.h>
#include "synth.h"
#include "msk144sync_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

/* Stage tolerances across the analytic and search stages. */
#define AN_ABS 1e-3f
#define AN_REL 1e-3f
#define SY_ABS 1e-2f
#define SY_REL 1e-3f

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
    char msgsent[38];
    int itone[144], itype;
    int lastfx = -1;
    size_t v, n;

    wsjtx_msk144code_genmsk(mc, code, "KA1ABC WB9XYZ EN37", 0,
        msgsent, itone, &itype);
    n = sizeof(msksync_cases) / sizeof(msksync_cases[0]);
    for (v = 0; v < n; v++) {
        const struct msksync_case *c = &msksync_cases[v];
        int navmask[8];
        int npklocs[2];
        int nsuccess, i, ok;
        float fest, xmax, sumre, sumim;

        if (c->fixture != lastfx) {
            render_fixture(c->fixture, itone);
            lastfx = c->fixture;
        }
        for (i = 0; i < WSJTX_MSK144SYNC_NBLOCK; i++)
            dd[i] = (float)pcm[c->pos - 1 + i];
        wsjtx_msk144sync_analytic(s, dd,
            WSJTX_MSK144SYNC_NBLOCK, cc);
        sumre = 0.0f;
        sumim = 0.0f;
        for (i = 0; i < WSJTX_MSK144SYNC_NBLOCK; i++) {
            sumre += cc[i].re;
            sumim += cc[i].im;
        }
        worst_abs = 0.0f;
        worst_rel = 0.0f;
        ok = closetol(sumre, (float)c->ansum[0], AN_ABS,
            AN_REL);
        ok = closetol(sumim, (float)c->ansum[1], AN_ABS,
            AN_REL) && ok;
        for (i = 0; i < 16; i += 2) {
            ok = closetol(cc[i / 2].re, (float)c->anhd[i],
                AN_ABS, AN_REL) && ok;
            ok = closetol(cc[i / 2].im, (float)c->anhd[i + 1],
                AN_ABS, AN_REL) && ok;
        }
        for (i = 0; i < 16; i += 2) {
            ok = closetol(cc[7160 + i / 2].re,
                (float)c->antl[i], AN_ABS, AN_REL) && ok;
            ok = closetol(cc[7160 + i / 2].im,
                (float)c->antl[i + 1], AN_ABS, AN_REL) && ok;
        }
        report((int)v, "analytic", ok);
        for (i = 0; i < c->nframes; i++)
            navmask[i] = (c->mask[i] == '1') ? 1 : 0;
        for (i = 0; i < c->nframes * WSJTX_MSK144SYNC_NSPM;
            i++) {
            cdat[i] = cc[i];
        }
        wsjtx_msk144sync_search(s, cdat, c->nframes, c->ntol,
            c->delf, navmask, 2, c->fc, &fest, npklocs,
            &nsuccess, &xmax, cav);
        worst_abs = 0.0f;
        worst_rel = 0.0f;
        ok = (fest == (float)c->fest);
        if (!ok) {
            worst_abs = fabsf(fest - (float)c->fest);
            worst_got = fest;
            worst_want = (float)c->fest;
        }
        report((int)v, "fest", ok);
        {
            char label[64];

            snprintf(label, sizeof(label), "v%d gate", (int)v);
            check(label, nsuccess == c->nsuccess);
            snprintf(label, sizeof(label), "v%d peaks", (int)v);
            if (c->nsuccess != 0) {
                check(label, npklocs[0] == c->pk[0] &&
                    npklocs[1] == c->pk[1]);
            }
        }
        worst_abs = 0.0f;
        worst_rel = 0.0f;
        ok = closetol(xmax, (float)c->xmax, SY_ABS, SY_REL);
        report((int)v, "xmax", ok);
        if (c->nsuccess != 0) {
            sumre = 0.0f;
            sumim = 0.0f;
            for (i = 0; i < WSJTX_MSK144SYNC_NSPM; i++) {
                sumre += cav[i].re;
                sumim += cav[i].im;
            }
            worst_abs = 0.0f;
            worst_rel = 0.0f;
            ok = closetol(sumre, (float)c->csum[0], SY_ABS,
                SY_REL);
            ok = closetol(sumim, (float)c->csum[1], SY_ABS,
                SY_REL) && ok;
            for (i = 0; i < 16; i += 2) {
                ok = closetol(cav[i / 2].re,
                    (float)c->cavhd[i], SY_ABS, SY_REL) && ok;
                ok = closetol(cav[i / 2].im,
                    (float)c->cavhd[i + 1], SY_ABS,
                    SY_REL) && ok;
            }
            report((int)v, "cavg", ok);
        }
    }
    wsjtx_msk144sync_free(s);
    wsjtx_msk144code_free(mc);
    wsjtx_jt77code_free(code);
    if (fails == 0)
        printf("all ok\n");
    return fails != 0;
}
