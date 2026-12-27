/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/jt4code.h>
#include <wsjtx/jt4decode.h>
#include <wsjtx/jt4demod.h>
#include <wsjtx/jt4sync.h>
#include <wsjtx/jt65code.h>
#include "synth.h"
#include "jt4decode_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

/* Deep-search correlation tolerances. */
#define DP_ABS 5e-2f
#define DP_REL 1e-3f

static float worst_abs;
static float worst_rel;
static float worst_got;
static float worst_want;

static void worst_reset(void)
{
    worst_abs = 0.0f;
    worst_rel = 0.0f;
    worst_got = 0.0f;
    worst_want = 0.0f;
}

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

static int16_t pcm[WSJTX_SYNTH_N];
static float dd[661500];
static float dat[331000];
static float s2[WSJTX_JT4SYNC_NH * WSJTX_JT4SYNC_NSMAX];

static void decode_case(const char *name,
    const jt4decode_vec_t *v)
{
    static const int nch[7] = { 1, 2, 4, 9, 18, 36, 72 };
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    wsjtx_jt4sync_t *s = wsjtx_jt4sync_alloc();
    wsjtx_jt4decode_t *d = wsjtx_jt4decode_alloc();
    char msgsent[23];
    int itone[206], itype, t, i, n11, n2, nsteps;
    float dtx, dfx, snrx, snrsync, flip, width, dtxz;
    float rsym[WSJTX_JT4DECODE_NSYM * 7];
    char label[96];

    if (v->noise) {
        wsjtx_synth_noise(v->seed, pcm);
    } else {
        wsjtx_jt4code_gen4(code, v->msg, 0, msgsent, itone,
            &itype);
        wsjtx_synth_jt4(itone, v->nsubmode, v->f0, v->snr,
            v->xdt, 0.0f, v->seed, pcm);
    }
    n11 = wsjtx_jt4sync_resample(s, pcm, WSJTX_SYNTH_N, dd);
    n2 = wsjtx_jt4sync_lowpass(s, dd, n11, dat);
    nsteps = wsjtx_jt4sync_spectra(s, dat, n2, s2);
    wsjtx_jt4sync_search(s, s2, nsteps, v->ntol, v->nfqso,
        v->mode4, v->minw + 1, &dtx, &dfx, &snrx, &snrsync,
        &flip, &width, NULL, NULL);
    snprintf(label, sizeof(label), "%s cfg", name);
    check(label, dtx == v->dtx && (int)roundf(dfx) == v->nfreq &&
        flip == v->flip);
    dtxz = dtx - 0.8f;
    for (t = 0; t < 5; t++) {
        const jt4decode_idt_t *iv = &v->idt[t];
        float dtxj = dtxz + 0.03f * (float)(t - 2);
        char decoded[23], deepbest[23];
        int nfano, ich, nw = 0, ok = 1, fok = 1;
        int ich1 = v->minw + 1, ich2 = 0;
        float qual;

        snprintf(label, sizeof(label), "%s idt%d dtxj", name,
            t - 2);
        check(label, dtxj == iv->dtxj);
        for (i = 1; i <= 7; i++) {
            if (nch[i - 1] <= v->mode4)
                ich2 = i;
        }
        for (i = ich1; i <= ich2; i++) {
            const jt4decode_width_t *wv;
            float sym[WSJTX_JT4DECODE_NSYM];
            wsjtx_jt4decode_info_t info;
            wsjtx_jt4decode_deepinfo_t dinfo;
            char edec[23], ddec[23];
            int ncount, k;
            float dqual;

            wsjtx_jt4demod_demod(dat, n2, dtxj, v->nfreq,
                flip, v->mode4, i, sym);
            if (nw >= iv->nwidths) {
                ok = 0;
                break;
            }
            wv = &iv->w[nw];
            if (i != wv->ich) {
                printf("DIAG %s idt%d w%d ich got %d want "
                    "%d\n",
                    name, t - 2, nw, i, wv->ich);
                ok = 0;
            }
            wsjtx_jt4decode_extract(d, code, sym, edec,
                &ncount, &info);
            if (ncount != wv->ncount) {
                printf("DIAG %s idt%d w%d ncount got %d want "
                    "%d\n",
                    name, t - 2, i, ncount, wv->ncount);
                ok = 0;
            }
            if (memcmp(edec, wv->decoded, 22) != 0) {
                printf("DIAG %s idt%d w%d edec got [%.22s] "
                    "want [%.22s]\n",
                    name, t - 2, i, edec, wv->decoded);
                ok = 0;
            }
            if (info.ncycles != wv->ncycles ||
                info.metric != wv->metric) {
                printf("DIAG %s idt%d w%d fano got %d/%d want "
                    "%d/%d\n",
                    name, t - 2, i, info.ncycles, info.metric,
                    wv->ncycles, wv->metric);
                ok = 0;
            }
            if (t == 0 && nw == 0) {
                for (k = 0; k < 207; k++) {
                    if (info.symq[k] != v->symq[k]) {
                        printf("DIAG %s symq[%d] got %d want "
                            "%d\n",
                            name, k, info.symq[k],
                            v->symq[k]);
                        ok = 0;
                        break;
                    }
                }
                for (k = 0; k < 206; k++) {
                    if (info.unscr[k] != v->unscr[k]) {
                        printf("DIAG %s unscr[%d] got %d want "
                            "%d\n",
                            name, k, info.unscr[k],
                            v->unscr[k]);
                        ok = 0;
                        break;
                    }
                }
                /* Failure-path bytes past the
                 * visited nodes are nondeterministic
                 * upstream; only success pins them. */
                if (ncount >= 0) {
                    for (k = 0; k < 13; k++) {
                        if (info.data1[k] != v->data1[k]) {
                            printf("DIAG %s data1[%d] got %d "
                                "want %d\n",
                                name, k, info.data1[k],
                                v->data1[k]);
                            ok = 0;
                            break;
                        }
                    }
                }
            }
            if (ncount >= 0) {
                nw++;
                break;
            }
            if ((v->ndepth & 32) == 32) {
                if (!wv->deepran) {
                    printf("DIAG %s idt%d w%d deepran got 1 "
                        "want 0\n",
                        name, t - 2, i);
                    ok = 0;
                }
                wsjtx_jt4decode_deep(d, code, sym + 1, v->neme,
                    flip, v->mycall, v->hiscall, v->hisgrid,
                    jt4decode_call3, jt4decode_ncall3, ddec,
                    &dqual, &dinfo);
                if (dinfo.ntot != wv->ntot ||
                    dinfo.ip1 != wv->ip1) {
                    printf("DIAG %s idt%d w%d deepidx got "
                        "%d/%d want %d/%d\n",
                        name, t - 2, i, dinfo.ntot, dinfo.ip1,
                        wv->ntot, wv->ip1);
                    ok = 0;
                }
                if (memcmp(ddec, wv->deepdec, 22) != 0) {
                    printf("DIAG %s idt%d w%d deepdec got "
                        "[%.22s] want [%.22s]\n",
                        name, t - 2, i, ddec, wv->deepdec);
                    ok = 0;
                }
                worst_reset();
                if (!closetol(dinfo.p1, wv->p1, DP_ABS,
                    DP_REL))
                    ok = 0, fok = 0;
                if (!closetol(dinfo.p2, wv->p2, DP_ABS,
                    DP_REL))
                    ok = 0, fok = 0;
                if (!closetol(dinfo.rms, wv->deeprms, DP_ABS,
                    DP_REL))
                    ok = 0, fok = 0;
                if (!closetol(dqual, wv->deepqual, DP_ABS,
                    DP_REL))
                    ok = 0, fok = 0;
            } else if (wv->deepran) {
                printf("DIAG %s idt%d w%d deepran got 0 want "
                    "1\n",
                    name, t - 2, i);
                ok = 0;
            }
            nw++;
        }
        snprintf(label, sizeof(label), "%s idt%d replay", name,
            t - 2);
        if (!ok && !fok) {
            printf("WORST %s: abs %.3g rel %.3g got %.9g "
                "want %.9g\n",
                label, worst_abs, worst_rel, worst_got,
                worst_want);
        }
        if (nw != iv->nwidths) {
            printf("DIAG %s idt%d nwidths got %d want %d\n",
                name, t - 2, nw, iv->nwidths);
            ok = 0;
        }
        check(label, ok);
        wsjtx_jt4decode_decode(d, code, dat, n2, dtxj,
            v->nfreq, flip, v->mode4, v->ndepth, v->neme,
            v->minw, v->mycall, v->hiscall, v->hisgrid,
            jt4decode_call3, jt4decode_ncall3, decoded,
            &nfano, deepbest, &qual, &ich, rsym);
        snprintf(label, sizeof(label), "%s idt%d final", name,
            t - 2);
        check(label,
            memcmp(decoded, iv->decoded, 22) == 0 &&
            nfano == iv->nfano && ich == iv->ich &&
            memcmp(deepbest, iv->deepbest, 22) == 0 &&
            (iv->qual == 0.0f ? qual == 0.0f :
                closetol(qual, iv->qual, DP_ABS, DP_REL)));
    }
    wsjtx_jt4decode_free(d);
    wsjtx_jt4sync_free(s);
    wsjtx_jt65code_free(code);
}

int main(void)
{
    decode_case("clean0", &jt4decode_v_clean0);
    decode_case("clean32", &jt4decode_v_clean32);
    decode_case("strong0", &jt4decode_v_strong0);
    decode_case("strong32", &jt4decode_v_strong32);
    decode_case("weak0", &jt4decode_v_weak0);
    decode_case("weak32", &jt4decode_v_weak32);
    decode_case("weak20", &jt4decode_v_weak20);
    decode_case("weak232", &jt4decode_v_weak232);
    decode_case("flip0", &jt4decode_v_flip0);
    decode_case("flip32", &jt4decode_v_flip32);
    decode_case("wide0", &jt4decode_v_wide0);
    decode_case("wide32", &jt4decode_v_wide32);
    decode_case("noise0", &jt4decode_v_noise0);
    decode_case("noise32", &jt4decode_v_noise32);
    if (fails == 0)
        printf("jt4decode: all ok\n");
    return fails ? 1 : 0;
}
