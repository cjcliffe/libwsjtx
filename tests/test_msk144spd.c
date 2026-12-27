/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/jt77code.h>
#include <wsjtx/msk144code.h>
#include <wsjtx/msk144spd.h>
#include <wsjtx/msk144sync.h>
#include "synth.h"
#include "msk144spd_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

/* Tolerances for the short-ping frequency and time. */
#define FT_ABS 1e-2f
#define FT_REL 1e-5f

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
static wsjtx_complex_f cbig[WSJTX_MSK144SYNC_NBLOCK];

static void render_fixture(int fixture, const int *itone,
    const int *itone40a, const int *itone40b)
{
    switch (fixture) {
    case 0:
        wsjtx_synth_msk40(itone40a, 8, 1500.0f, 10.0f, 0.0f,
            7u, pcm);
        break;
    case 1:
        wsjtx_synth_msk40(itone40a, 8, 1500.0f, -3.0f, 0.0f,
            11u, pcm);
        break;
    case 2:
        wsjtx_synth_msk40(itone40b, 8, 1500.0f, 10.0f, 0.0f,
            7u, pcm);
        break;
    case 3:
        wsjtx_synth_msk40(itone40a, 8, 1600.0f, 10.0f, 0.0f,
            7u, pcm);
        break;
    case 4:
        wsjtx_synth_msk144(itone, 8, 1500.0f, 10.0f, 0.0f, 7u,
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
    wsjtx_msk144spd_t *spd = wsjtx_msk144spd_alloc();
    char msgsent[38];
    char msgreceived[38];
    char c77[77];
    char pmsg[38];
    int itone[144], itone40a[144], itone40b[144], itype;
    int lastfx = -1;
    size_t v, n;

    wsjtx_msk144code_genmsk(mc, code, "KA1ABC WB9XYZ EN37", 0,
        msgsent, itone, &itype);
    wsjtx_msk144code_genmsk(mc, code, "<KA1ABC WB9XYZ> R-03",
        0, msgsent, itone40a, &itype);
    wsjtx_msk144code_genmsk(mc, code, "<KA1ABC WB9XYZ> +10 ",
        0, msgsent, itone40b, &itype);
    n = sizeof(mskspd_cases) / sizeof(mskspd_cases[0]);
    for (v = 0; v < n; v++) {
        const struct mskspd_case *c = &mskspd_cases[v];
        int nhasharray[WSJTX_JT77_MAXRECENT][WSJTX_JT77_MAXRECENT];
        int nsuccess, navg, i, ok;
        float fret, tret;
        char label[64];

        wsjtx_jt77code_free(code);
        code = wsjtx_jt77code_alloc();
        if (c->fixture != lastfx) {
            render_fixture(c->fixture, itone, itone40a,
                itone40b);
            lastfx = c->fixture;
        }
        if (c->prime != 0) {
            int i3 = -1, n3 = -1;

            memset(pmsg, ' ', 37);
            memcpy(pmsg, "KA1ABC WB9XYZ EN37", 18);
            pmsg[37] = '\0';
            wsjtx_jt77code_pack77(code, pmsg, &i3, &n3, c77);
            wsjtx_jt77code_unpack77(code, c77, 1, msgsent);
        }
        wsjtx_msk144spd_update_hashes(spd, code, nhasharray);
        for (i = 0; i < WSJTX_MSK144SYNC_NBLOCK; i++)
            dd[i] = (float)pcm[c->pos - 1 + i];
        wsjtx_msk144sync_analytic(s, dd,
            WSJTX_MSK144SYNC_NBLOCK, cc);
        for (i = 0; i < WSJTX_MSK144SYNC_NBLOCK; i++)
            cbig[i] = cc[i];
        wsjtx_msk144spd_decode(spd, code, cbig,
            WSJTX_MSK144SYNC_NBLOCK, c->ntol, c->mycall,
            c->hiscall, c->bswl, nhasharray, &nsuccess,
            msgreceived, c->fc, &fret, &tret, &navg);
        snprintf(label, sizeof(label), "v%d nsuccess", (int)v);
        check(label, nsuccess == c->nsuccess);
        snprintf(label, sizeof(label), "v%d msg", (int)v);
        check(label, memcmp(msgreceived, c->msg, 37) == 0 &&
            msgreceived[37] == '\0');
        if (c->nsuccess != 0) {
            worst_abs = 0.0f;
            worst_rel = 0.0f;
            ok = closetol(fret, (float)c->fret, FT_ABS,
                FT_REL);
            ok = closetol(tret, (float)c->tret, FT_ABS,
                FT_REL) && ok;
            report((int)v, "ft", ok);
            snprintf(label, sizeof(label), "v%d navg", (int)v);
            check(label, navg == c->navg);
        }
    }
    wsjtx_msk144spd_free(spd);
    wsjtx_msk144sync_free(s);
    wsjtx_msk144code_free(mc);
    wsjtx_jt77code_free(code);
    if (fails == 0)
        printf("all ok\n");
    return fails != 0;
}
