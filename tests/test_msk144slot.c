/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/jt77code.h>
#include <wsjtx/msk144code.h>
#include <wsjtx/msk144slot.h>
#include "synth.h"
#include "msk144slot_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

static int16_t pcm1[WSJTX_SYNTH_MSK144N];
static int16_t pcm2[WSJTX_SYNTH_MSK144N];

static void render_fixture(int fixture, const int *itone,
    const int *itone40a, int16_t *pcm)
{
    int i;

    switch (fixture) {
    case 0:
        wsjtx_synth_msk144(itone, 8, 1500.0f, 10.0f, 0.0f, 7u,
            pcm);
        break;
    case 1:
        wsjtx_synth_msk40(itone40a, 8, 1500.0f, 10.0f, 0.0f,
            7u, pcm);
        break;
    case 2:
        wsjtx_synth_noisen(13u, pcm, WSJTX_SYNTH_MSK144N);
        break;
    case 3:
        for (i = 0; i < WSJTX_SYNTH_MSK144N; i++)
            pcm[i] = 0;
        break;
    case 4:
        wsjtx_synth_msk144(itone, 8, 1500.0f, -3.0f, 0.0f, 11u,
            pcm);
        break;
    case 5:
        wsjtx_synth_msk144(itone, 30, 1500.0f, 10.0f, 0.0f,
            7u, pcm);
        break;
    case 6:
        wsjtx_synth_msk40(itone40a, 30, 1500.0f, 10.0f, 0.0f,
            7u, pcm);
        break;
    default:
        wsjtx_synth_msk144(itone, 8, 1500.0f, -6.0f, 0.0f, 11u,
            pcm);
        break;
    }
}

int main(void)
{
    wsjtx_jt77code_t *code = wsjtx_jt77code_alloc();
    wsjtx_msk144code_t *mc = wsjtx_msk144code_alloc();
    wsjtx_msk144slot_t *slot = wsjtx_msk144slot_alloc();
    char msgsent[38];
    int itone[144], itone40a[144], itype;
    size_t v, n;

    wsjtx_msk144code_genmsk(mc, code, "KA1ABC WB9XYZ EN37", 0,
        msgsent, itone, &itype);
    wsjtx_msk144code_genmsk(mc, code, "<KA1ABC WB9XYZ> R-03",
        0, msgsent, itone40a, &itype);
    n = sizeof(mskslot_cases) / sizeof(mskslot_cases[0]);
    for (v = 0; v < n; v++) {
        const struct mskslot_case *c = &mskslot_cases[v];
        int k;
        char label[64];

        wsjtx_jt77code_free(code);
        code = wsjtx_jt77code_alloc();
        wsjtx_msk144slot_free(slot);
        slot = wsjtx_msk144slot_alloc();
        render_fixture(c->fx1, itone, itone40a, pcm1);
        if (c->nb2 > 0)
            render_fixture(c->fx2, itone, itone40a, pcm2);
        for (k = 0; k < c->nblocks; k++) {
            const int16_t *pcm;
            int pos;
            float tsec;
            char line[WSJTX_MSK144SLOT_LINE_LEN];

            if (k < c->nb1) {
                pcm = pcm1;
                pos = c->pos1 + k * c->step;
            } else {
                pcm = pcm2;
                pos = c->pos2 + (k - c->nb1) * c->step;
            }
            tsec = c->tsec0 + (float)(k * c->step) / 12000.0f;
            wsjtx_msk144slot_decode(slot, code, pcm + pos - 1,
                c->nutc0, tsec, c->ntol, c->nrxfreq,
                c->ndepth, c->mycall, c->hiscall, c->bshmsg,
                c->btrain, c->bswl, line);
            snprintf(label, sizeof(label), "v%d blk%d", (int)v,
                k);
            check(label, strcmp(line, c->lines[k]) == 0);
        }
    }
    wsjtx_msk144slot_free(slot);
    wsjtx_msk144code_free(mc);
    wsjtx_jt77code_free(code);
    if (fails == 0)
        printf("all ok\n");
    return fails != 0;
}
