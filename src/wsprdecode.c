/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/wsprcode.h>
#include <wsjtx/wsprdecode.h>
#include "wsprcode_int.h"

/* Sequential decode absorbed from WSJT-X lib/wsprd/fano.c,
 * lib/wsprd/jelinek.c, and the metric setup in
 * lib/wsprd/wsprd.c. Only the used metric row rides
 * along. The stack leak and the success-on-OOM return
 * are fixed; oversize stack inputs are rejected. */

static const float wspr_met2[256] = {
    0.9999f, 0.9998f, 0.9998f, 0.9998f, 0.9998f, 0.9998f, 0.9997f, 0.9997f,
    0.9997f, 0.9997f, 0.9997f, 0.9996f, 0.9996f, 0.9996f, 0.9995f, 0.9995f,
    0.9994f, 0.9994f, 0.9994f, 0.9993f, 0.9993f, 0.9992f, 0.9991f, 0.9991f,
    0.9990f, 0.9989f, 0.9988f, 0.9988f, 0.9988f, 0.9986f, 0.9985f, 0.9984f,
    0.9983f, 0.9982f, 0.9980f, 0.9979f, 0.9977f, 0.9976f, 0.9974f, 0.9971f,
    0.9969f, 0.9968f, 0.9965f, 0.9962f, 0.9960f, 0.9957f, 0.9953f, 0.9950f,
    0.9947f, 0.9941f, 0.9937f, 0.9933f, 0.9928f, 0.9922f, 0.9917f, 0.9911f,
    0.9904f, 0.9897f, 0.9890f, 0.9882f, 0.9874f, 0.9863f, 0.9855f, 0.9843f,
    0.9832f, 0.9819f, 0.9806f, 0.9792f, 0.9777f, 0.9760f, 0.9743f, 0.9724f,
    0.9704f, 0.9683f, 0.9659f, 0.9634f, 0.9609f, 0.9581f, 0.9550f, 0.9516f,
    0.9481f, 0.9446f, 0.9406f, 0.9363f, 0.9317f, 0.9270f, 0.9218f, 0.9160f,
    0.9103f, 0.9038f, 0.8972f, 0.8898f, 0.8822f, 0.8739f, 0.8647f, 0.8554f,
    0.8457f, 0.8357f, 0.8231f, 0.8115f, 0.7984f, 0.7854f, 0.7704f, 0.7556f,
    0.7391f, 0.7210f, 0.7038f, 0.6840f, 0.6633f, 0.6408f, 0.6174f, 0.5939f,
    0.5678f, 0.5410f, 0.5137f, 0.4836f, 0.4524f, 0.4193f, 0.3850f, 0.3482f,
    0.3132f, 0.2733f, 0.2315f, 0.1891f, 0.1435f, 0.0980f, 0.0493f, 0.0000f,
    -0.0510f, -0.1052f, -0.1593f, -0.2177f, -0.2759f, -0.3374f, -0.4005f, -0.4599f,
    -0.5266f, -0.5935f, -0.6626f, -0.7328f, -0.8051f, -0.8757f, -0.9498f, -1.0271f,
    -1.1019f, -1.1816f, -1.2642f, -1.3459f, -1.4295f, -1.5077f, -1.5958f, -1.6818f,
    -1.7647f, -1.8548f, -1.9387f, -2.0295f, -2.1152f, -2.2154f, -2.3011f, -2.3904f,
    -2.4820f, -2.5786f, -2.6730f, -2.7652f, -2.8616f, -2.9546f, -3.0526f, -3.1445f,
    -3.2445f, -3.3416f, -3.4357f, -3.5325f, -3.6324f, -3.7313f, -3.8225f, -3.9209f,
    -4.0248f, -4.1278f, -4.2261f, -4.3193f, -4.4220f, -4.5262f, -4.6214f, -4.7242f,
    -4.8234f, -4.9245f, -5.0298f, -5.1250f, -5.2232f, -5.3267f, -5.4332f, -5.5342f,
    -5.6431f, -5.7270f, -5.8401f, -5.9350f, -6.0407f, -6.1418f, -6.2363f, -6.3384f,
    -6.4536f, -6.5429f, -6.6582f, -6.7433f, -6.8438f, -6.9478f, -7.0789f, -7.1894f,
    -7.2714f, -7.3815f, -7.4810f, -7.5575f, -7.6852f, -7.8071f, -7.8580f, -7.9724f,
    -8.1000f, -8.2207f, -8.2867f, -8.4017f, -8.5287f, -8.6347f, -8.7082f, -8.8319f,
    -8.9448f, -9.0355f, -9.1885f, -9.2095f, -9.2863f, -9.4186f, -9.5064f, -9.6386f,
    -9.7207f, -9.8286f, -9.9453f, -10.0701f, -10.1735f, -10.3001f, -10.2858f, -10.5427f,
    -10.5982f, -10.7361f, -10.7042f, -10.9212f, -11.0097f, -11.0469f, -11.1155f, -11.2812f,
    -11.3472f, -11.4988f, -11.5327f, -11.6692f, -11.9376f, -11.8606f, -12.1372f, -13.2539f
};

#define WSPRPOLY1 0xf2d05351u
#define WSPRPOLY2 0xe4613c47u

#define WSPRENCODE(sym, encstate) { \
    unsigned long wtmp; \
    wtmp = (unsigned long)((encstate) & WSPRPOLY1); \
    wtmp ^= wtmp >> 16; \
    (sym) = (unsigned int)(wsjtx_wsprcode_partab[ \
        (wtmp ^ (wtmp >> 8)) & 0xff] << 1); \
    wtmp = (unsigned long)((encstate) & WSPRPOLY2); \
    wtmp ^= wtmp >> 16; \
    (sym) |= (unsigned int)wsjtx_wsprcode_partab[ \
        (wtmp ^ (wtmp >> 8)) & 0xff]; \
}

void wsjtx_wsprdecode_metrics(int mettab[2][256],
    float bias)
{
    int i;

    for (i = 0; i < 256; i++) {
        mettab[0][i] = (int)round(10 * (wspr_met2[i] -
            bias));
        mettab[1][i] = (int)round(10 * (wspr_met2[255 - i] -
            bias));
    }
}

struct wspr_fanonode {
    unsigned long encstate;
    long gamma;
    int metrics[4];
    int tm[2];
    int i;
};

int wsjtx_wsprdecode_fano(unsigned int *metric,
    unsigned int *cycles, unsigned int *maxnp,
    unsigned char *data, const unsigned char *symbols,
    unsigned int nbits, int mettab[2][256], int delta,
    unsigned int maxcycles)
{
    struct wspr_fanonode *nodes;
    struct wspr_fanonode *np;
    struct wspr_fanonode *lastnode;
    struct wspr_fanonode *tail;
    int t;
    int m0, m1;
    int ngamma;
    unsigned int lsym;
    unsigned int i;

    nodes = (struct wspr_fanonode *)malloc((nbits + 1) *
        sizeof(struct wspr_fanonode));
    if (nodes == NULL) {
        printf("malloc failed\n");
        return -1;
    }
    lastnode = &nodes[nbits - 1];
    tail = &nodes[nbits - 31];
    *maxnp = 0;
    for (np = nodes; np <= lastnode; np++) {
        np->metrics[0] = mettab[0][symbols[0]] +
            mettab[0][symbols[1]];
        np->metrics[1] = mettab[0][symbols[0]] +
            mettab[1][symbols[1]];
        np->metrics[2] = mettab[1][symbols[0]] +
            mettab[0][symbols[1]];
        np->metrics[3] = mettab[1][symbols[0]] +
            mettab[1][symbols[1]];
        symbols += 2;
    }
    np = nodes;
    np->encstate = 0;
    WSPRENCODE(lsym, np->encstate);
    m0 = np->metrics[lsym];
    m1 = np->metrics[3 ^ lsym];
    if (m0 > m1) {
        np->tm[0] = m0;
        np->tm[1] = m1;
    } else {
        np->tm[0] = m1;
        np->tm[1] = m0;
        np->encstate++;
    }
    np->i = 0;
    maxcycles *= nbits;
    np->gamma = t = 0;
    for (i = 1; i <= maxcycles; i++) {
        if ((int)(np - nodes) > (int)*maxnp)
            *maxnp = (unsigned int)(np - nodes);
        ngamma = (int)(np->gamma + np->tm[np->i]);
        if (ngamma >= t) {
            if (np->gamma < t + delta) {
                while (ngamma >= t + delta)
                    t += delta;
            }
            np[1].gamma = ngamma;
            np[1].encstate = np->encstate << 1;
            if (++np == (lastnode + 1)) {
                break;
            }
            WSPRENCODE(lsym, np->encstate);
            if (np >= tail) {
                np->tm[0] = np->metrics[lsym];
            } else {
                m0 = np->metrics[lsym];
                m1 = np->metrics[3 ^ lsym];
                if (m0 > m1) {
                    np->tm[0] = m0;
                    np->tm[1] = m1;
                } else {
                    np->tm[0] = m1;
                    np->tm[1] = m0;
                    np->encstate++;
                }
            }
            np->i = 0;
            continue;
        }
        for (;;) {
            if (np == nodes || np[-1].gamma < t) {
                t -= delta;
                if (np->i != 0) {
                    np->i = 0;
                    np->encstate ^= 1;
                }
                break;
            }
            if (--np < tail && np->i != 1) {
                np->i++;
                np->encstate ^= 1;
                break;
            }
        }
    }
    *metric = (unsigned int)np->gamma;
    nbits >>= 3;
    np = &nodes[7];
    while (nbits-- != 0) {
        *data++ = (unsigned char)np->encstate;
        np += 8;
    }
    *cycles = i + 1;
    free(nodes);
    if (i >= maxcycles)
        return -1;
    return 0;
}

int wsjtx_wsprdecode_stack(unsigned int *metric,
    unsigned int *cycles, unsigned char *data,
    const unsigned char *symbols, unsigned int nbits,
    unsigned int stacksize,
    wsjtx_wsprdecode_snode_t *stack, int mettab[2][256],
    unsigned int maxcycles)
{
    long int metrics[81][4];
    unsigned int i;
    unsigned int lsym, ntail = 31;
    uint64_t encstate = 0;
    unsigned int nbuckets = 1000;
    unsigned int low_bucket;
    unsigned int high_bucket = 0;
    unsigned int *buckets;
    unsigned int bucket;
    unsigned int ptr = 1;
    unsigned int stackptr = 1;
    unsigned int depth = 0;
    unsigned int nbits_minus_ntail;
    unsigned int stacksize_minus_1;
    long int totmet0, totmet1, gamma = 0;
    unsigned int ncycles;

    if (nbits == 0 || nbits > 81)
        return -1;
    for (i = 0; i < nbits; i++) {
        metrics[i][0] = mettab[0][symbols[0]] +
            mettab[0][symbols[1]];
        metrics[i][1] = mettab[0][symbols[0]] +
            mettab[1][symbols[1]];
        metrics[i][2] = mettab[1][symbols[0]] +
            mettab[0][symbols[1]];
        metrics[i][3] = mettab[1][symbols[0]] +
            mettab[1][symbols[1]];
        symbols += 2;
    }
    memset(stack, 0, stacksize * sizeof(*stack));
    low_bucket = nbuckets - 1;
    buckets = (unsigned int *)malloc(nbuckets *
        sizeof(unsigned int));
    if (buckets == NULL) {
        printf("malloc failed\n");
        return -1;
    }
    memset(buckets, 0, nbuckets * sizeof(unsigned int));
    nbits_minus_ntail = nbits - ntail;
    stacksize_minus_1 = stacksize - 1;
    ncycles = maxcycles * nbits;
    for (i = 1; i <= ncycles; i++) {
        if (depth < 56) {
            encstate = encstate << 1;
            WSPRENCODE(lsym, encstate);
        } else {
            WSPRENCODE(lsym, encstate << (depth - 55));
        }
        totmet0 = gamma + metrics[depth][lsym];
        totmet1 = gamma + metrics[depth][3 ^ lsym];
        depth++;
        bucket = (unsigned int)((totmet0 >> 5) + 200);
        if (bucket > high_bucket)
            high_bucket = bucket;
        if (bucket < low_bucket)
            low_bucket = bucket;
        stack[ptr].encstate = encstate;
        stack[ptr].gamma = (int)totmet0;
        stack[ptr].depth = depth;
        stack[ptr].jpointer = buckets[bucket];
        buckets[bucket] = ptr;
        if (depth <= nbits_minus_ntail) {
            if (stackptr < stacksize_minus_1) {
                stackptr++;
                ptr = stackptr;
            } else {
                while (buckets[low_bucket] == 0) {
                    low_bucket++;
                }
                ptr = buckets[low_bucket];
                buckets[low_bucket] = stack[ptr].jpointer;
            }
            bucket = (unsigned int)((totmet1 >> 5) + 200);
            if (bucket > high_bucket)
                high_bucket = bucket;
            if (bucket < low_bucket)
                low_bucket = bucket;
            stack[ptr].encstate = encstate + 1;
            stack[ptr].gamma = (int)totmet1;
            stack[ptr].depth = depth;
            stack[ptr].jpointer = buckets[bucket];
            buckets[bucket] = ptr;
        }
        while (buckets[high_bucket] == 0) {
            high_bucket--;
        }
        ptr = buckets[high_bucket];
        buckets[high_bucket] = stack[ptr].jpointer;
        depth = stack[ptr].depth;
        gamma = stack[ptr].gamma;
        encstate = stack[ptr].encstate;
        if (depth == nbits) {
            break;
        }
    }
    *cycles = i + 1;
    *metric = (unsigned int)gamma;
    for (i = 0; i < 7; i++) {
        data[i] = (unsigned char)((encstate >> (48 - i * 8)) &
            0xff);
    }
    for (i = 7; i < 11; i++) {
        data[i] = 0;
    }
    free(buckets);
    if (*cycles / nbits >= maxcycles) {
        return -1;
    }
    return 0;
}

int wsjtx_wsprdecode_message(const unsigned char *decdata,
    char *hashtab, char *loctab, char msg[23],
    char call[13])
{
    int8_t message[11];
    int i;

    for (i = 0; i < 11; i++) {
        if (decdata[i] > 127)
            message[i] = (int8_t)(decdata[i] - 256);
        else
            message[i] = (int8_t)decdata[i];
    }
    return wsjtx_wsprcode_unpack(message, hashtab, loctab,
        msg, call);
}

unsigned int wsjtx_wsprdecode_hard_errors(
    const unsigned char *symbols, const int *tones)
{
    uint8_t cw[162];
    unsigned int nerrors = 0;
    int i, is;

    for (i = 0; i < 162; i++)
        cw[i] = tones[i] >= 2 ? 1 : 0;
    wsjtx_wsprcode_deinterleave(cw);
    for (i = 0; i < 162; i++) {
        is = symbols[i] > 127 ? 1 : 0;
        nerrors = nerrors + (unsigned int)(is == cw[i] ? 0 :
            1);
    }
    return nerrors;
}

#define WSPR_OSD_N 162
#define WSPR_OSD_K 50

static const int8_t wspr_osd_gg[64] = {
    1, 1, 0, 1, 0, 1, 0, 0, 1, 0, 0, 0, 1, 1, 0, 0,
    1, 0, 1, 0, 0, 1, 0, 1, 1, 1, 0, 1, 1, 0, 0, 0,
    0, 1, 0, 0, 0, 0, 0, 0, 1, 0, 0, 1, 1, 1, 1, 0,
    0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 1, 1, 1, 1, 1, 1
};

static void wspr_indexx(const float *arr0, int n,
    int *indx0)
{
    float arr[WSPR_OSD_N + 1];
    int indx[WSPR_OSD_N + 1];
    int istack[51];
    int i, indxt, ir, itemp, j, jstack, k, l;
    float a;

    for (j = 1; j <= n; j++)
        indx[j] = j;
    for (j = 0; j < n; j++)
        arr[j + 1] = arr0[j];
    jstack = 0;
    l = 1;
    ir = n;
loop:
    if (ir - l < 7) {
        for (j = l + 1; j <= ir; j++) {
            indxt = indx[j];
            a = arr[indxt];
            for (i = j - 1; i >= 1; i--) {
                if (arr[indx[i]] <= a)
                    break;
                indx[i + 1] = indx[i];
            }
            if (i < 1)
                i = 0;
            indx[i + 1] = indxt;
        }
        if (jstack == 0) {
            for (j = 0; j < n; j++)
                indx0[j] = indx[j + 1] - 1;
            return;
        }
        ir = istack[jstack];
        l = istack[jstack - 1];
        jstack -= 2;
    } else {
        k = (l + ir) / 2;
        itemp = indx[k];
        indx[k] = indx[l + 1];
        indx[l + 1] = itemp;
        if (arr[indx[l + 1]] > arr[indx[ir]]) {
            itemp = indx[l + 1];
            indx[l + 1] = indx[ir];
            indx[ir] = itemp;
        }
        if (arr[indx[l]] > arr[indx[ir]]) {
            itemp = indx[l];
            indx[l] = indx[ir];
            indx[ir] = itemp;
        }
        if (arr[indx[l + 1]] > arr[indx[l]]) {
            itemp = indx[l + 1];
            indx[l + 1] = indx[l];
            indx[l] = itemp;
        }
        i = l + 1;
        j = ir;
        indxt = indx[l];
        a = arr[indxt];
part:
        i++;
        if (arr[indx[i]] < a)
            goto part;
scan:
        j--;
        if (arr[indx[j]] > a)
            goto scan;
        if (j < i)
            goto done;
        itemp = indx[i];
        indx[i] = indx[j];
        indx[j] = itemp;
        goto part;
done:
        indx[l] = indx[j];
        indx[j] = indxt;
        jstack += 2;
        if (jstack > 50)
            abort();
        if (ir - i + 1 >= j - l) {
            istack[jstack] = ir;
            istack[jstack - 1] = i;
            ir = j - 1;
        } else {
            istack[jstack] = j - 1;
            istack[jstack - 1] = l;
            l = i;
        }
    }
    goto loop;
}

static void wspr_mrbencode(const int8_t *me, int8_t *codeword,
    int8_t g2[WSPR_OSD_N][WSPR_OSD_K])
{
    int i, r;

    for (r = 0; r < WSPR_OSD_N; r++)
        codeword[r] = 0;
    for (i = 0; i < WSPR_OSD_K; i++) {
        if (me[i] == 1) {
            for (r = 0; r < WSPR_OSD_N; r++)
                codeword[r] = (int8_t)(codeword[r] ^
                    g2[r][i]);
        }
    }
}

static void wspr_nextpat(int8_t *mi, int k, int iorder,
    int *iflag)
{
    int8_t ms[WSPR_OSD_K];
    int ind = -1;
    int i, nz;

    for (i = 0; i < k - 1; i++) {
        if (mi[i] == 0 && mi[i + 1] == 1)
            ind = i;
    }
    if (ind < 0) {
        *iflag = ind;
        return;
    }
    for (i = 0; i < k; i++)
        ms[i] = 0;
    for (i = 0; i < ind; i++)
        ms[i] = mi[i];
    ms[ind] = 1;
    ms[ind + 1] = 0;
    if (ind + 1 < k - 1) {
        int s = 0;

        for (i = 0; i < k; i++)
            s += ms[i];
        nz = iorder - s;
        for (i = k - nz; i < k; i++)
            ms[i] = 1;
    }
    for (i = 0; i < k; i++)
        mi[i] = ms[i];
    for (i = 0; i < k; i++) {
        if (mi[i] == 1) {
            *iflag = i;
            return;
        }
    }
}

struct wspr_osdboxes {
    int indexes[4001][2];
    int fp[525001];
    int np[4001];
    int lastpat;
    int inext;
};

static void wspr_boxit(struct wspr_osdboxes *b,
    const int8_t *e2, int ntau, int npindex, int i1,
    int i2)
{
    int ipat = 0;
    int ip, i;

    b->indexes[npindex][0] = i1;
    b->indexes[npindex][1] = i2;
    for (i = 0; i < ntau; i++) {
        if (e2[i] == 1)
            ipat += 1 << (ntau - 1 - i);
    }
    ip = b->fp[ipat];
    if (ip == -1) {
        b->fp[ipat] = npindex;
    } else {
        while (b->np[ip] != -1)
            ip = b->np[ip];
        b->np[ip] = npindex;
    }
}

static void wspr_fetchit(struct wspr_osdboxes *b,
    const int8_t *e2, int ntau, int *i1, int *i2)
{
    int ipat = 0;
    int idx, i;

    for (i = 0; i < ntau; i++) {
        if (e2[i] == 1)
            ipat += 1 << (ntau - 1 - i);
    }
    idx = b->fp[ipat];
    if (b->lastpat != ipat && idx > 0) {
        *i1 = b->indexes[idx][0];
        *i2 = b->indexes[idx][1];
        b->inext = b->np[idx];
    } else if (b->lastpat == ipat && b->inext > 0) {
        *i1 = b->indexes[b->inext][0];
        *i2 = b->indexes[b->inext][1];
        b->inext = b->np[b->inext];
    } else {
        *i1 = -1;
        *i2 = -1;
        b->inext = -1;
    }
    b->lastpat = ipat;
}

int wsjtx_wsprdecode_osd(const unsigned char *symbols,
    const unsigned char *apmask, int ndepth, int8_t *cw,
    int *nhardmin, float *dmin)
{
    int8_t gen[WSPR_OSD_K][WSPR_OSD_N];
    int8_t genmrb[WSPR_OSD_K][WSPR_OSD_N];
    int8_t g2[WSPR_OSD_N][WSPR_OSD_K];
    int8_t m0[WSPR_OSD_K];
    int8_t me[WSPR_OSD_K];
    int8_t mi[WSPR_OSD_K];
    int8_t misub[WSPR_OSD_K];
    int8_t e2sub[WSPR_OSD_N - WSPR_OSD_K];
    int8_t e2[WSPR_OSD_N - WSPR_OSD_K];
    int8_t ui[WSPR_OSD_N - WSPR_OSD_K];
    int8_t r2pat[WSPR_OSD_N - WSPR_OSD_K];
    int8_t apmaskr[WSPR_OSD_N];
    int8_t hdec[WSPR_OSD_N];
    int8_t c0[WSPR_OSD_N];
    int8_t ce[WSPR_OSD_N];
    int indices[WSPR_OSD_N];
    int indx[WSPR_OSD_N];
    float rx[WSPR_OSD_N];
    float absrx[WSPR_OSD_N];
    int nord = 1, npre1 = 0, npre2 = 0;
    int nt = 66, ntheta = 16, ntau = 0;
    int i, j, r, t, k, id, icol, ii, itmp;
    int iorder, iflag, iend, n1, nd1Kpt;
    int i1, i2, ntotal, nh;
    float d1, dd;

    for (r = 0; r < WSPR_OSD_K; r++) {
        for (j = 0; j < WSPR_OSD_N; j++)
            gen[r][j] = 0;
    }
    for (j = 0; j < 64; j++)
        gen[0][j] = wspr_osd_gg[j];
    for (r = 1; r < WSPR_OSD_K; r++) {
        for (j = 0; j < WSPR_OSD_N; j++)
            gen[r][j] =
                gen[r - 1][(j + WSPR_OSD_N - 2) %
                WSPR_OSD_N];
    }
    for (i = 0; i < WSPR_OSD_N; i++) {
        rx[i] = ((float)symbols[i] - 128.0f) / 127.0f;
        apmaskr[i] = (int8_t)apmask[i];
        hdec[i] = (int8_t)(rx[i] >= 0.0f ? 1 : 0);
        absrx[i] = fabsf(rx[i]);
    }
    wspr_indexx(absrx, WSPR_OSD_N, indx);
    for (i = 0; i < WSPR_OSD_N; i++) {
        int col = indx[WSPR_OSD_N - 1 - i];

        for (r = 0; r < WSPR_OSD_K; r++)
            genmrb[r][i] = gen[r][col];
        indices[i] = col;
    }
    for (id = 0; id < WSPR_OSD_K; id++) {
        for (icol = id; icol <= WSPR_OSD_K + 19; icol++) {
            if (genmrb[id][icol] == 1) {
                if (icol != id) {
                    for (r = 0; r < WSPR_OSD_K; r++) {
                        int8_t tp = genmrb[r][id];

                        genmrb[r][id] = genmrb[r][icol];
                        genmrb[r][icol] = tp;
                    }
                    itmp = indices[id];
                    indices[id] = indices[icol];
                    indices[icol] = itmp;
                }
                for (ii = 0; ii < WSPR_OSD_K; ii++) {
                    if (ii != id && genmrb[ii][id] == 1) {
                        for (j = 0; j < WSPR_OSD_N; j++)
                            genmrb[ii][j] = (int8_t)(
                                genmrb[ii][j] ^
                                genmrb[id][j]);
                    }
                }
                break;
            }
        }
    }
    for (i = 0; i < WSPR_OSD_N; i++) {
        for (j = 0; j < WSPR_OSD_K; j++)
            g2[i][j] = genmrb[j][i];
    }
    {
        int8_t th[WSPR_OSD_N];
        float trx[WSPR_OSD_N];
        float tax[WSPR_OSD_N];
        int8_t tmap[WSPR_OSD_N];

        for (i = 0; i < WSPR_OSD_N; i++) {
            th[i] = hdec[i];
            trx[i] = rx[i];
            tax[i] = absrx[i];
            tmap[i] = apmaskr[i];
        }
        for (i = 0; i < WSPR_OSD_N; i++) {
            int col = indices[i];

            hdec[i] = th[col];
            rx[i] = trx[col];
            absrx[i] = tax[col];
            apmaskr[i] = tmap[col];
        }
    }
    for (i = 0; i < WSPR_OSD_K; i++)
        m0[i] = hdec[i];
    wspr_mrbencode(m0, c0, g2);
    nh = 0;
    dd = 0.0f;
    for (i = 0; i < WSPR_OSD_N; i++) {
        int x = c0[i] ^ hdec[i];

        nh += x;
        dd += (float)x * absrx[i];
    }
    *nhardmin = nh;
    *dmin = dd;
    for (i = 0; i < WSPR_OSD_N; i++)
        cw[i] = c0[i];
    if (ndepth > 0) {
        if (ndepth > 5)
            ndepth = 5;
        if (ndepth == 1) {
            nord = 1;
            npre1 = 0;
            npre2 = 0;
            nt = 66;
            ntheta = 16;
        } else if (ndepth == 2) {
            nord = 1;
            npre1 = 1;
            npre2 = 0;
            nt = 66;
            ntheta = 22;
            ntau = 16;
        } else if (ndepth == 3) {
            nord = 1;
            npre1 = 1;
            npre2 = 1;
            nt = 66;
            ntheta = 22;
            ntau = 16;
        } else if (ndepth == 4) {
            nord = 2;
            npre1 = 1;
            npre2 = 1;
            nt = 66;
            ntheta = 22;
            ntau = 16;
        } else if (ndepth == 5) {
            nord = 3;
            npre1 = 1;
            npre2 = 1;
            nt = 66;
            ntheta = 22;
            ntau = 16;
        }
        for (iorder = 1; iorder <= nord; iorder++) {
            for (i = 0; i < WSPR_OSD_K - iorder; i++)
                misub[i] = 0;
            for (i = WSPR_OSD_K - iorder; i < WSPR_OSD_K;
                i++)
                misub[i] = 1;
            iflag = WSPR_OSD_K - iorder;
            while (iflag >= 0) {
                if (iorder == nord && npre1 == 0)
                    iend = iflag;
                else
                    iend = 0;
                d1 = 0.0f;
                for (n1 = iflag; n1 >= iend; n1--) {
                    int skip = 0;

                    for (i = 0; i < WSPR_OSD_K; i++)
                        mi[i] = misub[i];
                    mi[n1] = 1;
                    for (i = 0; i < WSPR_OSD_K; i++) {
                        if ((apmaskr[i] & mi[i]) == 1) {
                            skip = 1;
                            break;
                        }
                    }
                    if (skip)
                        continue;
                    for (i = 0; i < WSPR_OSD_K; i++)
                        me[i] = (int8_t)(m0[i] ^ mi[i]);
                    if (n1 == iflag) {
                        wspr_mrbencode(me, ce, g2);
                        for (t = 0;
                            t < WSPR_OSD_N - WSPR_OSD_K;
                            t++) {
                            e2sub[t] = (int8_t)(
                                ce[WSPR_OSD_K + t] ^
                                hdec[WSPR_OSD_K + t]);
                            e2[t] = e2sub[t];
                        }
                        nd1Kpt = 1;
                        for (t = 0; t < nt; t++)
                            nd1Kpt += e2sub[t];
                        d1 = 0.0f;
                        for (k = 0; k < WSPR_OSD_K; k++)
                            d1 += (float)(me[k] ^
                                hdec[k]) * absrx[k];
                    } else {
                        for (t = 0;
                            t < WSPR_OSD_N - WSPR_OSD_K;
                            t++)
                            e2[t] = (int8_t)(e2sub[t] ^
                                g2[WSPR_OSD_K + t][n1]);
                        nd1Kpt = 2;
                        for (t = 0; t < nt; t++)
                            nd1Kpt += e2[t];
                    }
                    if (nd1Kpt <= ntheta) {
                        float ds;

                        wspr_mrbencode(me, ce, g2);
                        if (n1 == iflag) {
                            ds = 0.0f;
                            for (t = 0;
                                t < WSPR_OSD_N -
                                WSPR_OSD_K;
                                t++)
                                ds += (float)e2sub[t] *
                                    absrx[WSPR_OSD_K +
                                    t];
                            dd = d1 + ds;
                        } else {
                            ds = 0.0f;
                            for (t = 0;
                                t < WSPR_OSD_N -
                                WSPR_OSD_K;
                                t++)
                                ds += (float)e2[t] *
                                    absrx[WSPR_OSD_K +
                                    t];
                            dd = d1 + (float)(ce[n1] ^
                                hdec[n1]) * absrx[n1] +
                                ds;
                        }
                        if (dd < *dmin) {
                            *dmin = dd;
                            for (i = 0; i < WSPR_OSD_N;
                                i++)
                                cw[i] = ce[i];
                            nh = 0;
                            for (i = 0; i < WSPR_OSD_N;
                                i++)
                                nh += ce[i] ^ hdec[i];
                            *nhardmin = nh;
                        }
                    }
                }
                wspr_nextpat(misub, WSPR_OSD_K, iorder,
                    &iflag);
            }
        }
        if (npre2 == 1) {
            struct wspr_osdboxes *b =
                (struct wspr_osdboxes *)malloc(
                    sizeof(struct wspr_osdboxes));

            if (b == NULL)
                return -1;
            memset(b, 0xff, sizeof(struct wspr_osdboxes));
            ntotal = 0;
            for (i1 = WSPR_OSD_K - 1; i1 >= 0; i1--) {
                for (i2 = i1 - 1; i2 >= 0; i2--) {
                    ntotal++;
                    for (t = 0; t < ntau; t++)
                        mi[t] = (int8_t)(
                            g2[WSPR_OSD_K + t][i1] ^
                            g2[WSPR_OSD_K + t][i2]);
                    wspr_boxit(b, mi, ntau, ntotal, i1,
                        i2);
                }
            }
            b->lastpat = -1;
            for (i = 0; i < WSPR_OSD_K - nord; i++)
                misub[i] = 0;
            for (i = WSPR_OSD_K - nord; i < WSPR_OSD_K;
                i++)
                misub[i] = 1;
            iflag = WSPR_OSD_K - nord;
            while (iflag >= 0) {
                for (i = 0; i < WSPR_OSD_K; i++)
                    me[i] = (int8_t)(m0[i] ^ misub[i]);
                wspr_mrbencode(me, ce, g2);
                for (t = 0; t < WSPR_OSD_N - WSPR_OSD_K;
                    t++)
                    e2sub[t] = (int8_t)(
                        ce[WSPR_OSD_K + t] ^
                        hdec[WSPR_OSD_K + t]);
                for (i2 = 0; i2 <= ntau; i2++) {
                    for (t = 0; t < WSPR_OSD_N -
                        WSPR_OSD_K;
                        t++)
                        ui[t] = 0;
                    if (i2 > 0)
                        ui[i2 - 1] = 1;
                    for (t = 0; t < WSPR_OSD_N -
                        WSPR_OSD_K;
                        t++)
                        r2pat[t] = (int8_t)(e2sub[t] ^
                            ui[t]);
                    for (;;) {
                        int in1, in2;

                        wspr_fetchit(b, r2pat, ntau,
                            &in1, &in2);
                        if (in1 < 0 || in2 < 0)
                            break;
                        for (i = 0; i < WSPR_OSD_K; i++)
                            mi[i] = misub[i];
                        mi[in1] = 1;
                        mi[in2] = 1;
                        {
                            int s = 0;
                            int bad = 0;

                            for (i = 0; i < WSPR_OSD_K;
                                i++) {
                                s += mi[i];
                                if ((apmaskr[i] &
                                    mi[i]) == 1)
                                    bad = 1;
                            }
                            if (s <
                                nord + npre1 + npre2 ||
                                bad)
                                break;
                        }
                        for (i = 0; i < WSPR_OSD_K; i++)
                            me[i] = (int8_t)(m0[i] ^
                                mi[i]);
                        wspr_mrbencode(me, ce, g2);
                        dd = 0.0f;
                        for (i = 0; i < WSPR_OSD_N; i++)
                            dd += (float)(ce[i] ^
                                hdec[i]) * absrx[i];
                        if (dd < *dmin) {
                            *dmin = dd;
                            for (i = 0; i < WSPR_OSD_N;
                                i++)
                                cw[i] = ce[i];
                            nh = 0;
                            for (i = 0; i < WSPR_OSD_N;
                                i++)
                                nh += ce[i] ^ hdec[i];
                            *nhardmin = nh;
                        }
                    }
                }
                wspr_nextpat(misub, WSPR_OSD_K, nord,
                    &iflag);
            }
            free(b);
        }
    }
    {
        int8_t tmp[WSPR_OSD_N];

        for (i = 0; i < WSPR_OSD_N; i++)
            tmp[i] = cw[i];
        for (i = 0; i < WSPR_OSD_N; i++)
            cw[indices[i]] = tmp[i];
    }
    return 0;
}

int wsjtx_wsprdecode_osd_accept(const unsigned char *decdata,
    const char *hashtab, const char *loctab)
{
    int8_t message[11];
    char callsign[13];
    char grid[5];
    int32_t n1, n2;
    int n3, nadd, nu, ntype, ihash, itype, i;

    for (i = 0; i < 11; i++) {
        if (decdata[i] > 127)
            message[i] = (int8_t)(decdata[i] - 256);
        else
            message[i] = (int8_t)decdata[i];
    }
    memset(callsign, 0, sizeof(callsign));
    memset(grid, 0, sizeof(grid));
    wsjtx_wsprcode_unpack50(message, &n1, &n2);
    if (!wspr_unpackcall(n1, callsign))
        return 0;
    callsign[12] = 0;
    if (!wspr_unpackgrid(n2, grid))
        return 0;
    grid[4] = 0;
    ntype = (int)((n2 & 127) - 64);
    if (ntype >= 0 && ntype <= 62) {
        nu = ntype % 10;
        itype = 1;
        if (!(nu == 0 || nu == 3 || nu == 7)) {
            nadd = nu;
            if (nu > 3)
                nadd = nu - 3;
            if (nu > 7)
                nadd = nu - 7;
            n3 = (int)(n2 / 128 + 32768 * (nadd - 1));
            if (!wspr_unpackpfx(n3, callsign))
                return 0;
            itype = 2;
        }
        ihash = (int)wsjtx_wsprcode_nhash(callsign);
        if (strncmp(hashtab + ihash * 13, callsign, 13) ==
            0) {
            if ((itype == 1 &&
                strncmp(loctab + ihash * 5, grid, 5) ==
                0) || itype == 2)
                return 1;
        }
    }
    return 0;
}
