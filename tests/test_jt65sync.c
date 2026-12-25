/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/jt65code.h>
#include <wsjtx/jt65sync.h>
#include "synth.h"
#include "jt65sync_vectors.inc"
#include "jt65lor_vectors.inc"
#include "jt65vsearch_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

/* Oracle pattern tables from the upstream setup65. */
static const int want_mdat[63] = {
    2, 3, 6, 7, 8, 15, 17, 19, 20, 21, 23, 26,
    27, 29, 30, 31, 35, 36, 41, 44, 49, 50, 51, 54,
    56, 58, 61, 62, 65, 67, 69, 71, 72, 74, 75, 76,
    77, 78, 79, 82, 83, 84, 85, 86, 87, 88, 91, 93,
    94, 96, 99, 101, 103, 105, 106, 109, 110, 112, 113, 115,
    116, 117, 118
};

static const int want_mref[63][2] = {
    { 1, 4 }, { 1, 4 }, { 5, 9 }, { 5, 9 }, { 5, 9 }, { 14, 16 },
    { 16, 18 }, { 18, 22 }, { 18, 22 }, { 18, 22 }, { 22, 24 }, { 25, 28 },
    { 25, 28 }, { 28, 32 }, { 28, 32 }, { 28, 32 }, { 34, 37 }, { 34, 37 },
    { 40, 42 }, { 43, 45 }, { 48, 52 }, { 48, 52 }, { 48, 52 }, { 53, 55 },
    { 55, 57 }, { 57, 59 }, { 60, 63 }, { 60, 63 }, { 64, 66 }, { 66, 68 },
    { 68, 70 }, { 70, 73 }, { 70, 73 }, { 73, 80 }, { 73, 80 }, { 73, 80 },
    { 73, 80 }, { 73, 80 }, { 73, 80 }, { 81, 89 }, { 81, 89 }, { 81, 89 },
    { 81, 89 }, { 81, 89 }, { 81, 89 }, { 81, 89 }, { 90, 92 }, { 92, 95 },
    { 92, 95 }, { 95, 97 }, { 98, 100 }, { 100, 102 }, { 102, 104 },
    { 104, 107 }, { 104, 107 }, { 108, 111 }, { 108, 111 }, { 111, 114 },
    { 111, 114 }, { 114, 119 }, { 114, 119 }, { 114, 119 }, { 114, 119 }
};

static const int want_mdat2[63] = {
    1, 4, 5, 9, 10, 11, 12, 13, 14, 16, 18, 22,
    24, 25, 28, 32, 33, 34, 37, 38, 39, 40, 42, 43,
    45, 46, 47, 48, 52, 53, 55, 57, 59, 60, 63, 64,
    66, 68, 70, 73, 80, 81, 89, 90, 92, 95, 97, 98,
    100, 102, 104, 107, 108, 111, 114, 119, 120, 121, 122, 123,
    124, 125, 126
};

static const int want_mref2[63][2] = {
    { 2, 2 }, { 3, 6 }, { 3, 6 }, { 8, 15 }, { 8, 15 }, { 8, 15 },
    { 8, 15 }, { 8, 15 }, { 8, 15 }, { 15, 17 }, { 17, 19 }, { 21, 23 },
    { 23, 26 }, { 23, 26 }, { 27, 29 }, { 31, 35 }, { 31, 35 }, { 31, 35 },
    { 36, 41 }, { 36, 41 }, { 36, 41 }, { 36, 41 }, { 41, 44 }, { 41, 44 },
    { 44, 49 }, { 44, 49 }, { 44, 49 }, { 44, 49 }, { 51, 54 }, { 51, 54 },
    { 54, 56 }, { 56, 58 }, { 58, 61 }, { 58, 61 }, { 62, 65 }, { 62, 65 },
    { 65, 67 }, { 67, 69 }, { 69, 71 }, { 72, 74 }, { 79, 82 }, { 79, 82 },
    { 88, 91 }, { 88, 91 }, { 91, 93 }, { 94, 96 }, { 96, 99 }, { 96, 99 },
    { 99, 101 }, { 101, 103 }, { 103, 105 }, { 106, 109 }, { 106, 109 },
    { 110, 112 }, { 113, 115 }, { 118, 118 }, { 118, 118 }, { 118, 118 },
    { 118, 118 }, { 118, 118 }, { 118, 118 }, { 118, 118 }, { 118, 118 }
};

/* Oracle pr signs, one per symbol. */
static const char *want_prsigns =
    "+--++" "---++" "++++-" "+-+--" "-+-++" "--+--" "-+++-" "-++++"
    "-++-+" "+++--" "-++-+" "-+-++" "--++-" "+-+-+" "--+--" "----+"
    "+----" "---++" "-+--+" "-++-+" "-+-+-" "-++--" "+--+-" "---++"
    "+++++" "+";

/* Oracle correlator output at the signal bin, before and after
 * slope removal with xpk 44. */
static const float ccf_raw[115] = {
    -1.377545929E+02f, -1.162709045E+02f, -5.481577301E+01f,
    3.974473572E+01f, 1.035549316E+02f, 1.214083786E+02f,
    1.158919601E+02f, 6.263802719E+01f, 5.921628571E+01f,
    -3.617513657E+01f, -5.512315750E+01f, -1.055292587E+02f,
    -3.591208649E+01f, 8.970166206E+00f, 2.835545731E+01f,
    8.739015961E+01f, 3.124062729E+01f, 5.658902740E+01f,
    4.396325684E+01f, 1.226890945E+01f, 5.541948318E+01f,
    5.259019470E+01f, 6.043064880E+01f, 1.170073166E+02f,
    1.590448914E+02f, 1.251057281E+02f, 7.928653717E+01f,
    8.025991821E+01f, 1.247021637E+02f, 1.107027893E+02f,
    -1.448408127E+00f, -5.828725815E+01f, 3.400813675E+01f,
    7.168577194E+00f, 2.825752449E+01f, 1.718848610E+01f,
    -4.504347801E+00f, -1.249741459E+01f, -6.751053810E+00f,
    2.206601715E+01f, 2.656393433E+02f, 5.323631592E+02f,
    8.057396240E+02f, 9.867828979E+02f, 7.204487915E+02f,
    4.497016602E+02f, 1.887608032E+02f, -2.141680908E+01f,
    1.337966156E+01f, 2.247594261E+01f, -1.325375652E+01f,
    2.500042725E+01f, 2.003610611E+01f, 6.706167603E+01f,
    -6.058031082E+00f, -6.309600449E+01f, -1.498441772E+02f,
    -1.868468781E+02f, -2.041870575E+02f, -1.665939789E+02f,
    -1.266997681E+02f, -1.419355621E+02f, -8.974821472E+01f,
    -3.998007584E+01f, 4.703783798E+01f, 2.708203697E+01f,
    -3.991942978E+01f, -6.155669785E+01f, -1.555668488E+02f,
    -1.021046371E+02f, -4.366653442E+01f, -7.398935699E+01f,
    -3.523163986E+01f, 1.058423042E+01f, -5.204657364E+01f,
    -2.602332878E+01f, 2.978360748E+01f, 3.715901947E+01f,
    -9.613780975E+00f, -1.165102463E+02f, -1.174015732E+02f,
    -1.434782562E+02f, -6.791558838E+01f, 1.537223434E+01f,
    -4.069973755E+01f, -2.910129166E+01f, -4.048637009E+01f,
    -4.137822342E+01f, -9.328742218E+01f, -7.950225067E+01f,
    -1.006784286E+02f, -7.851056671E+01f, -4.820804596E+01f,
    -6.333171844E+01f, -4.951779175E+01f, -4.869010925E+01f,
    -1.047122574E+01f, 4.456181717E+01f, 5.431179428E+01f,
    1.188326797E+02f, 4.362914276E+01f, 1.139456272E+01f,
    6.703220367E+01f, 5.229714966E+01f, 2.945634842E+01f,
    1.968015862E+01f, -9.565718651E+00f, -1.273713684E+02f,
    -2.102577209E+02f, -1.938499298E+02f, -1.626797028E+02f,
    -9.805937958E+01f, -2.199917603E+01f, -8.539530754E+00f,
    -7.829528046E+01f
};

static const float ccf_sloped[115] = {
    -2.199090004E+00f, -1.910047174E+00f, -1.104041696E+00f,
    1.301252097E-01f, 9.665892720E-01f, 1.208681464E+00f,
    1.148524284E+00f, 4.709639251E-01f, 4.378978014E-01f,
    -7.846390009E-01f, -1.018510938E+00f, -1.659239411E+00f,
    -7.476720214E-01f, -1.560084969E-01f, 1.058953926E-01f,
    8.805966973E-01f, 1.655866951E-01f, 5.046132207E-01f,
    3.525087237E-01f, -4.621521384E-02f, 5.230519772E-01f,
    4.976482093E-01f, 6.102393866E-01f, 1.353150249E+00f,
    1.908022761E+00f, 1.480265856E+00f, 8.988611698E-01f,
    9.226384759E-01f, 1.508611321E+00f, 1.338741541E+00f,
    -1.005542353E-01f, -8.244793415E-01f, 3.803921342E-01f,
    4.445658624E-02f, 3.283943534E-01f, 1.964235455E-01f,
    -7.294793427E-02f, -1.651362926E-01f, -7.962867618E-02f,
    3.042592108E-01f, 3.465652466E+00f, 6.926456928E+00f,
    1.047330284E+01f, 1.282597637E+01f, 9.392587662E+00f,
    5.902125359E+00f, 2.538489342E+00f, -1.686106622E-01f,
    2.926104963E-01f, 4.214436114E-01f, -2.947070636E-02f,
    4.764700830E-01f, 4.234533310E-01f, 1.042837024E+00f,
    1.083468273E-01f, -6.181536317E-01f, -1.728904724E+00f,
    -2.196283102E+00f, -2.409360409E+00f, -1.911969900E+00f,
    -1.384818196E+00f, -1.570678949E+00f, -8.845363855E-01f,
    -2.296823561E-01f, 9.069339037E-01f, 6.600280404E-01f,
    -1.953331828E-01f, -4.639859796E-01f, -1.668658376E+00f,
    -9.660277367E-01f, -1.990424544E-01f, -5.800280571E-01f,
    -6.757494807E-02f, 5.361633301E-01f, -2.626708746E-01f,
    8.508368582E-02f, 8.180392981E-01f, 9.246158600E-01f,
    3.308779299E-01f, -1.040456772E+00f, -1.040796399E+00f,
    -1.366865516E+00f, -3.784032166E-01f, 7.099707127E-01f,
    -4.036078695E-03f, 1.571582556E-01f, 2.109997720E-02f,
    2.075363509E-02f, -6.394149065E-01f, -4.499388933E-01f,
    -7.126283050E-01f, -4.147366583E-01f, -1.163707115E-02f,
    -1.960475743E-01f, -6.199784111E-03f, 1.569312997E-02f,
    5.211773515E-01f, 1.244123936E+00f, 1.381411552E+00f,
    2.227067232E+00f, 1.265626192E+00f, 8.599153757E-01f,
    1.590681553E+00f, 1.411297083E+00f, 1.127078533E+00f,
    1.011828423E+00f, 6.447712779E-01f, -8.676551580E-01f,
    -1.928460121E+00f, -1.705065250E+00f, -1.290743232E+00f,
    -4.438016415E-01f, 5.510954261E-01f, 7.363612652E-01f,
    -1.546219587E-01f
};

static void patterns(void)
{
    wsjtx_jt65sync_pattern_t pat;
    int i, plus = 0;

    check("prsigns len", strlen(want_prsigns) == 126);
    for (i = 0; i < 126; i++) {
        if (want_prsigns[i] == '+')
            plus++;
    }
    check("prsigns pop", plus == 63);
    wsjtx_jt65sync_setup(&pat);
    check("mdat", memcmp(pat.mdat, want_mdat, sizeof(want_mdat)) == 0);
    check("mref", memcmp(pat.mref, want_mref, sizeof(want_mref)) == 0);
    check("mdat2", memcmp(pat.mdat2, want_mdat2, sizeof(want_mdat2)) == 0);
    check("mref2", memcmp(pat.mref2, want_mref2, sizeof(want_mref2)) == 0);
    for (i = 0; i < 126; i++) {
        float want = want_prsigns[i] == '+' ? 1.0f : -1.0f;

        if (pat.pr[i] != want)
            break;
    }
    check("pr", i == 126);
    for (i = 63; i < 126; i++) {
        if (pat.mdat[i] != 0 || pat.mdat2[i] != 0 ||
            pat.mref[i][0] != 0 || pat.mref[i][1] != 0 ||
            pat.mref2[i][0] != 0 || pat.mref2[i][1] != 0)
            break;
    }
    check("tails", i == 126);
}

static void utils(void)
{
    float x[5] = { 1.0f, -2.0f, 3.0f, -4.0f, 5.0f };
    float y[5] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    float s[6] = { 3.0f, 1.0f, 2.0f, 1.0f, 0.0f, -1.0f };
    float p[5] = { 5.0f, 1.0f, 3.0f, 2.0f, 4.0f };
    float dx;

    wsjtx_jt65sync_move(x, y, 5);
    check("move", memcmp(x, y, sizeof(x)) == 0);
    check("db", wsjtx_jt65sync_db(10.0f) == 10.0f &&
        wsjtx_jt65sync_db(1.0f) == 0.0f &&
        wsjtx_jt65sync_db(0.0f) == -99.0f &&
        wsjtx_jt65sync_db(1e-11f) == -99.0f);
    wsjtx_jt65sync_peakup(1.0f, 2.0f, 1.0f, &dx);
    check("peakup sym", dx == 0.0f);
    wsjtx_jt65sync_peakup(1.0f, 3.0f, 2.0f, &dx);
    check("peakup asym", fabsf(dx - 0.16666667f) < 1e-7f);
    wsjtx_jt65sync_shell(6, s);
    check("shell", s[0] == -1.0f && s[1] == 0.0f && s[2] == 1.0f &&
        s[3] == 1.0f && s[4] == 2.0f && s[5] == 3.0f);
    wsjtx_jt65sync_shell(0, s);
    check("shell empty", s[0] == -1.0f);
    check("pctile", wsjtx_jt65sync_pctile(p, 5, 40) == 2.0f &&
        wsjtx_jt65sync_pctile(p, 5, 0) == 1.0f &&
        wsjtx_jt65sync_pctile(p, 5, 100) == 5.0f &&
        wsjtx_jt65sync_pctile(p, 5, 101) == 1.0f &&
        wsjtx_jt65sync_pctile(p, 0, 50) == 1.0f);
}

static void slopes(void)
{
    float y[115];
    float worst = 0.0f;
    int i;

    memcpy(y, ccf_raw, sizeof(y));
    wsjtx_jt65sync_slope(y, 115, 44.0f);
    for (i = 0; i < 115; i++) {
        float d = fabsf(y[i] - ccf_sloped[i]);

        if (d > worst)
            worst = d;
    }
    check("slope vec", worst < 1e-4f);
}

static int16_t pcm[WSJTX_SYNTH_N];
static float dd[WSJTX_SYNTH_N];

/* Spectral tolerances. kissfft-vs-FFTW diffs measure under 5e-4
 * absolute and 1.1e-3 relative; flattening percentile picks can
 * jump a quantum between neighbors. A one-sample window shift
 * exceeds 3e-2 relative on every input. */
#define SPEC_ABS 2e-3f
#define SPEC_REL 5e-3f
#define SUM_ABS 0.5
#define SUM_REL 1e-4

/* Correlator tolerances. Raw correlator outputs match within
 * 4e-3 absolute; sloped peaks and candidate fields within 3e-5. */
#define CCF_ABS 5e-2f
#define CCF_REL 1e-4f
#define CSUM_ABS 0.25
#define CSUM_REL 1e-5
#define DT_ABS 1e-5f
#define DT_REL 1e-5f
#define SYNC_ABS 1e-3f
#define SYNC_REL 1e-3f
#define PCT_ABS 1e-2f
#define PCT_REL 1e-3f

static float worst_abs;
static float worst_rel;
static float worst_got;
static float worst_want;

static int closetol(float got, float want, float abstol, float reltol)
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

static int closef(float got, float want)
{
    return closetol(got, want, SPEC_ABS, SPEC_REL);
}

static void report(const char *name, const char *what, int ok)
{
    char label[64];

    snprintf(label, sizeof(label), "%s %s", name, what);
    if (!ok) {
        printf("WORST %s: abs %.3g rel %.3g got %.9g want %.9g\n",
            label, worst_abs, worst_rel, worst_got, worst_want);
    }
    check(label, ok);
}

static void xcor_case(const char *name, wsjtx_jt65sync_t *s,
    const wsjtx_jt65sync_pattern_t *pat, const jt65sync_search_vec_t *vec)
{
    int b, ok;

    worst_abs = 0.0f;
    worst_rel = 0.0f;
    ok = 1;
    for (b = 0; b < 7; b++) {
        const jt65sync_xcor_vec_t *x = &vec->xcor[b];
        float ccf[WSJTX_JT65SYNC_NLAG];
        float ccf0, flip, rmin, rmax, smin, smax;
        double rsum = 0.0, ssum = 0.0;
        int lagpk, lag;

        wsjtx_jt65sync_xcor(s, pat, x->ipk, ccf, &ccf0, &lagpk, &flip,
            0.0f, 0);
        if (lagpk != x->lagpk || flip != x->flip)
            ok = 0;
        if (!closetol(ccf0, x->ccf0, CCF_ABS, CCF_REL))
            ok = 0;
        rmin = ccf[0];
        rmax = ccf[0];
        for (lag = 0; lag < WSJTX_JT65SYNC_NLAG; lag++) {
            rsum += ccf[lag];
            if (ccf[lag] < rmin)
                rmin = ccf[lag];
            if (ccf[lag] > rmax)
                rmax = ccf[lag];
        }
        if (fabs(rsum - x->raw_sum) >
            CSUM_ABS + CSUM_REL * fabs(x->raw_sum))
            ok = 0;
        if (!closetol(rmin, x->raw_min, CCF_ABS, CCF_REL))
            ok = 0;
        if (!closetol(rmax, x->raw_max, CCF_ABS, CCF_REL))
            ok = 0;
        wsjtx_jt65sync_slope(ccf, WSJTX_JT65SYNC_NLAG, (float)lagpk + 33.0f);
        smin = ccf[0];
        smax = ccf[0];
        for (lag = 0; lag < WSJTX_JT65SYNC_NLAG; lag++) {
            ssum += ccf[lag];
            if (ccf[lag] < smin)
                smin = ccf[lag];
            if (ccf[lag] > smax)
                smax = ccf[lag];
        }
        if (fabs(ssum - x->sloped_sum) >
            CSUM_ABS + CSUM_REL * fabs(x->sloped_sum))
            ok = 0;
        if (!closetol(smin, x->sloped_min, CCF_ABS, CCF_REL))
            ok = 0;
        if (!closetol(smax, x->sloped_max, CCF_ABS, CCF_REL))
            ok = 0;
        if (!closetol(ccf[lagpk + 32], x->speak, CCF_ABS, CCF_REL))
            ok = 0;
    }
    report(name, "xcor", ok);
}

static void search_case(const char *name, wsjtx_jt65sync_t *s,
    const wsjtx_jt65sync_pattern_t *pat, const jt65sync_search_vec_t *vec)
{
    wsjtx_jt65sync_cand_t ca[WSJTX_JT65SYNC_MAXCAND];
    wsjtx_jt65sync_cand_t car[WSJTX_JT65SYNC_MAXCAND];
    const float *savg = wsjtx_jt65sync_savg(s);
    char label[64];
    int ncand, ncandr, k, ok;

    ncand = wsjtx_jt65sync_search(s, pat, 200, 4000, 2.5f, 0, 0, ca,
        WSJTX_JT65SYNC_MAXCAND);
    ncandr = wsjtx_jt65sync_search(s, pat, 200, 4000, 2.5f, 1, 0, car,
        WSJTX_JT65SYNC_MAXCAND);
    snprintf(label, sizeof(label), "%s ncand", name);
    check(label, ncand == vec->ncand);
    snprintf(label, sizeof(label), "%s ncandr", name);
    check(label, ncandr == vec->ncandr);
    worst_abs = 0.0f;
    worst_rel = 0.0f;
    ok = 1;
    for (k = 0; k < ncand && k < vec->ncand; k++) {
        if (ca[k].freq != vec->cands[k].freq ||
            ca[k].flip != vec->cands[k].flip)
            ok = 0;
        if (!closetol(ca[k].dt, vec->cands[k].dt, DT_ABS, DT_REL))
            ok = 0;
        if (!closetol(ca[k].sync, vec->cands[k].sync, SYNC_ABS, SYNC_REL))
            ok = 0;
    }
    if (ncand != vec->ncand)
        ok = 0;
    report(name, "search", ok);
    worst_abs = 0.0f;
    worst_rel = 0.0f;
    ok = 1;
    for (k = 0; k < ncandr && k < vec->ncandr; k++) {
        if (car[k].freq != vec->rcands[k].freq ||
            car[k].flip != vec->rcands[k].flip)
            ok = 0;
        if (!closetol(car[k].dt, vec->rcands[k].dt, DT_ABS, DT_REL))
            ok = 0;
        if (!closetol(car[k].sync, vec->rcands[k].sync, SYNC_ABS, SYNC_REL))
            ok = 0;
    }
    if (ncandr != vec->ncandr)
        ok = 0;
    report(name, "robust", ok);
    worst_abs = 0.0f;
    worst_rel = 0.0f;
    ok = closetol(wsjtx_jt65sync_pctile(savg, WSJTX_JT65SYNC_NSZ, 28),
            vec->pct[0], PCT_ABS, PCT_REL) &&
        closetol(wsjtx_jt65sync_pctile(savg, WSJTX_JT65SYNC_NSZ, 35),
            vec->pct[1], PCT_ABS, PCT_REL) &&
        closetol(wsjtx_jt65sync_pctile(savg, WSJTX_JT65SYNC_NSZ, 50),
            vec->pct[2], PCT_ABS, PCT_REL);
    report(name, "pct", ok);
}

static void symspec_case(const char *name, const jt65sync_vec_t *vec,
    const jt65sync_search_vec_t *svec)
{
    wsjtx_jt65sync_t *s = wsjtx_jt65sync_alloc();
    wsjtx_jt65sync_pattern_t pat;
    const float *savg;
    double sum = 0.0;
    float min, max;
    char label[64];
    int i, j, k, ok;

    for (i = 0; i < WSJTX_SYNTH_N; i++)
        dd[i] = (float)pcm[i];
    snprintf(label, sizeof(label), "%s alloc", name);
    check(label, s != NULL);
    if (s == NULL)
        return;
    snprintf(label, sizeof(label), "%s nqsym", name);
    check(label, wsjtx_jt65sync_symspec(s, dd, WSJTX_SYNTH_N) == vec->nqsym);
    snprintf(label, sizeof(label), "%s dfref", name);
    check(label, wsjtx_jt65sync_dfref(s) == 12000.0f / 8192.0f);
    savg = wsjtx_jt65sync_savg(s);
    min = savg[0];
    max = savg[0];
    for (i = 0; i < WSJTX_JT65SYNC_NSZ; i++) {
        sum += savg[i];
        if (savg[i] < min)
            min = savg[i];
        if (savg[i] > max)
            max = savg[i];
    }
    worst_abs = 0.0f;
    worst_rel = 0.0f;
    ok = fabs(sum - vec->savg_sum) <= SUM_ABS + SUM_REL * fabs(vec->savg_sum);
    if (!ok) {
        printf("WORST %s sum: got %.9g want %.9g\n", name, sum, vec->savg_sum);
    }
    snprintf(label, sizeof(label), "%s savg sum", name);
    check(label, ok);
    worst_abs = 0.0f;
    worst_rel = 0.0f;
    ok = closef(min, vec->savg_min) && closef(max, vec->savg_max);
    report(name, "savg minmax", ok);
    worst_abs = 0.0f;
    worst_rel = 0.0f;
    ok = 1;
    for (k = 0; k < 54; k++) {
        if (!closef(savg[k * 64], vec->savg_stride[k]))
            ok = 0;
    }
    report(name, "savg stride", ok);
    worst_abs = 0.0f;
    worst_rel = 0.0f;
    ok = 1;
    for (k = 0; k < 35; k++) {
        double rsum = 0.0;
        float rmin, rmax;

        j = k * 16;
        rmin = wsjtx_jt65sync_ss(s, j, 0);
        rmax = rmin;
        for (i = 0; i < WSJTX_JT65SYNC_NSZ; i++) {
            float v = wsjtx_jt65sync_ss(s, j, i);

            rsum += v;
            if (v < rmin)
                rmin = v;
            if (v > rmax)
                rmax = v;
        }
        if (fabs(rsum - vec->rowsum[k]) >
            SUM_ABS + SUM_REL * fabs(vec->rowsum[k]))
            ok = 0;
        if (!closef(rmin, vec->rowmin[k]))
            ok = 0;
        if (!closef(rmax, vec->rowmax[k]))
            ok = 0;
    }
    report(name, "ss rows", ok);
    worst_abs = 0.0f;
    worst_rel = 0.0f;
    ok = closef(wsjtx_jt65sync_ss(s, 0, 0), vec->corn[0]) &&
        closef(wsjtx_jt65sync_ss(s, 0, WSJTX_JT65SYNC_NSZ - 1),
            vec->corn[1]) &&
        closef(wsjtx_jt65sync_ss(s, vec->nqsym - 1, 0), vec->corn[2]) &&
        closef(wsjtx_jt65sync_ss(s, vec->nqsym - 1, WSJTX_JT65SYNC_NSZ - 1),
            vec->corn[3]);
    report(name, "ss corners", ok);
    {
        const float *ref = wsjtx_jt65sync_ref(s);
        double rsum = 0.0;
        float rmin, rmax;

        rmin = ref[0];
        rmax = ref[0];
        for (i = 0; i < WSJTX_JT65SYNC_NSZ; i++) {
            rsum += ref[i];
            if (ref[i] < rmin)
                rmin = ref[i];
            if (ref[i] > rmax)
                rmax = ref[i];
        }
        ok = fabs(rsum - vec->ref_sum) <= 100.0 + 1e-6 * fabs(vec->ref_sum);
        if (!ok) {
            printf("WORST %s ref sum: got %.9g want %.9g\n", name, rsum,
                vec->ref_sum);
        }
        snprintf(label, sizeof(label), "%s ref sum", name);
        check(label, ok);
        worst_abs = 0.0f;
        worst_rel = 0.0f;
        ok = closetol(rmin, vec->ref_min, 1e-2f, 1e-4f) &&
            closetol(rmax, vec->ref_max, 1e-2f, 1e-4f);
        report(name, "ref minmax", ok);
        worst_abs = 0.0f;
        worst_rel = 0.0f;
        ok = 1;
        for (k = 0; k < 54; k++) {
            if (!closetol(ref[k * 64], vec->ref_stride[k], 2.0f, 2e-3f))
                ok = 0;
        }
        report(name, "ref stride", ok);
    }
    wsjtx_jt65sync_setup(&pat);
    xcor_case(name, s, &pat, svec);
    search_case(name, s, &pat, svec);
    wsjtx_jt65sync_free(s);
}

static void symspecs(void)
{
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();

    wsjtx_synth_tone(1500.0f, 10000.0f, pcm);
    symspec_case("tone", &jt65sync_vec_tone, &jt65sync_search_tone);
    wsjtx_synth_noise(12345u, pcm);
    symspec_case("noise", &jt65sync_vec_noise, &jt65sync_search_noise);
    wsjtx_synth_jt65(code, "KA1ABC WB9XYZ EN34", 1500.0f, -15.0f, 0.0f,
        0.0f, 999u, 1, pcm);
    symspec_case("jt65", &jt65sync_vec_jt65, &jt65sync_search_jt65);
    wsjtx_synth_jt65(code, "KA1ABC WB9XYZ OOO", 1500.0f, -15.0f, 0.0f,
        0.0f, 777u, 1, pcm);
    symspec_case("ooo", &jt65sync_vec_ooo, &jt65sync_search_ooo);
    wsjtx_jt65code_free(code);
}

static void lor_case(const jt65lor_case_t *c)
{
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    wsjtx_jt65sync_t *s = wsjtx_jt65sync_alloc();
    const float *savg;
    float df = 12000.0f / 8192.0f;
    float a[5];
    int ia, ib, nz, i, ok;

    if (c->kind == 'n') {
        wsjtx_synth_noise(c->seed, pcm);
    } else if (c->kind == 't') {
        wsjtx_synth_tone(1500.0f, 10000.0f, pcm);
    } else {
        wsjtx_synth_jt65(code, c->msg, c->f0, c->snr, 0.0f, 0.0f,
            c->seed, c->modemode, pcm);
    }
    for (i = 0; i < WSJTX_SYNTH_N; i++)
        dd[i] = (float)pcm[i];
    wsjtx_jt65sync_symspec(s, dd, WSJTX_SYNTH_N);
    savg = wsjtx_jt65sync_savg(s);
    ia = (int)roundf((float)(c->nfa - 100) / df);
    if (ia < 1)
        ia = 1;
    ib = (int)roundf((float)(c->nfb + 100) / df);
    if (ib > WSJTX_JT65SYNC_NSZ)
        ib = WSJTX_JT65SYNC_NSZ;
    nz = ib - ia + 1;
    ok = ia == c->ia && nz == c->nz;
    wsjtx_jt65sync_lorentzian(savg + ia - 1, nz, a);
    worst_abs = 0.0f;
    worst_rel = 0.0f;
    for (i = 0; ok && i < 5; i++) {
        if (!closetol(a[i], c->a[i], 1e-2f, 1e-3f))
            ok = 0;
    }
    report(c->name, "lorentzian", ok);
    wsjtx_jt65sync_free(s);
    wsjtx_jt65code_free(code);
}

static void lorentzians(void)
{
    size_t i;

    for (i = 0; i < sizeof(jt65lor_cases) / sizeof(jt65lor_cases[0]);
        i++)
        lor_case(&jt65lor_cases[i]);
}

static void vsearch_case(const jt65vsearch_case_t *c)
{
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    wsjtx_jt65sync_t *s = wsjtx_jt65sync_alloc();
    wsjtx_jt65sync_pattern_t pat;
    wsjtx_jt65sync_cand_t ca[WSJTX_JT65SYNC_MAXCAND];
    int i, k, ncand, ok;

    if (c->kind == 'n') {
        wsjtx_synth_noise(c->seed, pcm);
    } else {
        wsjtx_synth_jt65(code, c->msg, c->f0, c->snr, 0.0f, 0.0f,
            c->seed, c->modemode, pcm);
    }
    for (i = 0; i < WSJTX_SYNTH_N; i++)
        dd[i] = (float)pcm[i];
    wsjtx_jt65sync_symspec(s, dd, WSJTX_SYNTH_N);
    wsjtx_jt65sync_setup(&pat);
    ncand = wsjtx_jt65sync_search(s, &pat, c->nfa, c->nfb, c->thresh,
        c->nrobust, c->bvhf, ca, WSJTX_JT65SYNC_MAXCAND);
    if (ncand > 50)
        ncand = 50;
    ok = ncand == c->ncand;
    worst_abs = 0.0f;
    worst_rel = 0.0f;
    for (k = 0; ok && k < ncand; k++) {
        if (ca[k].freq != c->cand[k].freq ||
            ca[k].flip != c->cand[k].flip)
            ok = 0;
        if (!closetol(ca[k].dt, c->cand[k].dt, DT_ABS, DT_REL))
            ok = 0;
        if (!closetol(ca[k].sync, c->cand[k].sync, SYNC_ABS, SYNC_REL))
            ok = 0;
    }
    report(c->name, "vsearch", ok);
    wsjtx_jt65sync_free(s);
    wsjtx_jt65code_free(code);
}

static void vsearches(void)
{
    size_t i;

    for (i = 0; i < sizeof(jt65vsearch_cases) /
        sizeof(jt65vsearch_cases[0]); i++)
        vsearch_case(&jt65vsearch_cases[i]);
}

int main(void)
{
    patterns();
    utils();
    slopes();
    symspecs();
    lorentzians();
    vsearches();
    return fails ? 1 : 0;
}
