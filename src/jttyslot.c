/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/fft.h>
#include <wsjtx/jttycode.h>
#include <wsjtx/jttydecode.h>
#include <wsjtx/jttyfec.h>
#include <wsjtx/jttyslot.h>
#include <wsjtx/mod.h>
#include <wsjtx/jttysync.h>
#include <wsjtx/jttyrx.h>

/* Slot decode ported from WSJT-X lib/jtty/jtty_mdecode.f90
 * jtty_mdecode and jtty_mdecode_step, lib/jtty/rjtty_sub.f90
 * stepping, and lib/jtty/subtract_jtty.f90 with the kernel
 * render shared in wsjtx_mod. The surface and mixer caches
 * stay out as pure recomputation. The streaming receive
 * context ports lib/jtty/jtty_receive_context.f90; live
 * capture and file output stay out with it. */

#define JSLOT_MAXCAND 100
#define JSLOT_NSYNC_SYM 13
#define JSLOT_NCHAN_SYM 46
#define JSLOT_NFRAME_SYM 59
#define JSLOT_FSAMPLE 6000.0f
#define JSLOT_MAX_ACTIVE 30
#define JSLOT_MAX_RECENT 480
#define JSLOT_MAX_GAP 3
#define JSLOT_MAX_RETRO 3
#define JSLOT_HIST_TOL 0.05f
#define JSLOT_FREQ_TOL 3.0f
#define JSLOT_SIM_FREQ_TOL 12.0f
#define JSLOT_CONT_TOL_F 0.1f
#define JSLOT_ALIAS_TONES 2.5f
#define JSLOT_ALIAS_MAXFRAC 0.25f
#define JSLOT_ALIAS_MINOVER 9
#define JSLOT_ALIAS_MINAGREE 0.8f
#define JSLOT_MAX_ALIAS 32
#define JSLOT_ALIAS_SYM 59
#define JSLOT_MAX_SUB 16

typedef struct {
    int64_t id;
    float f1;
    double tsync;
    double start_tsync;
    float start_snr;
    int k;
    char decoded[81];
    int trailing;
} jslot_msg_t;

typedef struct {
    float f1;
    double tsync;
} jslot_fp_t;

typedef struct {
    int64_t id;
    float f1;
    double start_tsync;
    double latest_tsync;
    float snr;
    char decoded[81];
    int complete;
    int terminal;
} jslot_update_t;

typedef struct {
    float f1;
    double tsync;
    int tones[JSLOT_ALIAS_SYM];
} jslot_alias_t;

typedef struct {
    float f1;
    double tsync;
    int payload[WSJTX_JTTY_PAYLOAD_BITS];
} jslot_sub_t;

struct wsjtx_jttyslot {
    int nsps;
    int nss;
    int nframe;
    int nchunk;
    int n6;
    int nstep;
    int nana;
    int nfa;
    int nfb;
    float f0;
    float ftol;
    float smin;
    float baud;
    float prune_period;
    float frame_period32;
    const int16_t *pcm;
    int npts;
    wsjtx_jttysync_t *sync;
    wsjtx_jttydecode_t *dec;
    wsjtx_jttycode_t *code;
    int nactive;
    jslot_msg_t active[JSLOT_MAX_ACTIVE];
    int nrecent;
    jslot_fp_t recent[JSLOT_MAX_RECENT];
    int nalias;
    int next_alias;
    jslot_alias_t alias[JSLOT_MAX_ALIAS];
    int64_t next_id;
    int ndecodes;
    int npending;
    int pending_first;
    int upcap;
    jslot_update_t *updates;
    int interferer_pending;
    float interferer_f1;
    double interferer_tsync;
    int interferer_payload[WSJTX_JTTY_PAYLOAD_BITS];
    int nsubtracted;
    jslot_sub_t subtracted[JSLOT_MAX_SUB];
    int n_ch0_ok;
    int ch0_ja[16];
    int ch0_jb[16];
    float ch0_f1[16];
    double ch0_tsync[16];
    int ncand;
    wsjtx_jttycand_t cands[JSLOT_MAXCAND];
    char cand_decoded[JSLOT_MAXCAND][81];
    double cand_tsync[JSLOT_MAXCAND];
    int istart;
    float last_snrdb;
    float fc;
    float fwid;
    int s0_valid;
    int any_subtracted;
    int ichan;
    int ipass;
    int channel_decoded;
    float last_pt;
    float last_pa;
    wsjtx_mod_t *wmod;
    wsjtx_complex_f *cref;
    wsjtx_complex_f *camp;
    wsjtx_complex_f *spec;
    wsjtx_complex_f *cfilt;
    wsjtx_complex_f *cw;
    wsjtx_fft_cc_t *sub_fwd;
    wsjtx_fft_cc_t *sub_bwd;
    wsjtx_jttyslot_cb cb;
    void *cbctx;
    int64_t rx_origin;
    int rx_running;
    int rx_nsps;
    int64_t rx_grid;
    int64_t rx_first;
    int64_t rx_next;
    int rx_retro_active;
    int rx_retro_count;
    int rx_retro_signal;
    int rx_retro_step;
    float rx_retro_f1[JSLOT_MAX_SUB];
    double rx_retro_tsync[JSLOT_MAX_SUB];
    int rx_retro_payload[JSLOT_MAX_SUB]
        [WSJTX_JTTY_PAYLOAD_BITS];
};

static int jslot_nint(float x)
{
    return x >= 0.0f ? (int)(x + 0.5f) : (int)(x - 0.5f);
}

static int jslot_nint_d(double x)
{
    return x >= 0.0 ? (int)(x + 0.5) : (int)(x - 0.5);
}

static double jslot_sample_time(wsjtx_jttyslot_t *s,
    int index)
{
    return (double)(s->rx_origin + (int64_t)(index - 1)) /
        12000.0;
}

static int jslot_same_frame(float f1a, double ta, float f1b,
    double tb)
{
    double dt = ta - tb;

    if (dt < 0.0)
        dt = -dt;
    {
        float df = f1a - f1b;

        if (df < 0.0f)
            df = -df;
        return df < JSLOT_FREQ_TOL && dt < JSLOT_HIST_TOL;
    }
}

static int jslot_same_recent(float f1a, double ta, float f1b,
    double tb)
{
    double dt = ta - tb;

    if (dt < 0.0)
        dt = -dt;
    {
        float df = f1a - f1b;

        if (df < 0.0f)
            df = -df;
        return df < JSLOT_SIM_FREQ_TOL && dt < JSLOT_HIST_TOL;
    }
}

static void jslot_reset_search(wsjtx_jttyslot_t *s)
{
    s->nactive = 0;
    s->nrecent = 0;
    s->nalias = 0;
    s->next_alias = 0;
}

static int jslot_trimmed_len(const char *text, int n)
{
    while (n > 0 && text[n - 1] == ' ')
        n--;
    return n;
}

static void jslot_display_text(const char *decoded,
    char text[81])
{
    int lt;
    int i;

    for (i = 0; i < 80; i++)
        text[i] = ' ';
    text[80] = '\0';
    {
        int n = (int)strlen(decoded);

        if (n > 80)
            n = 80;
        memcpy(text, decoded, (size_t)n);
    }
    lt = jslot_trimmed_len(text, 80);
    for (i = 0; i + 5 <= lt; i++) {
        if (memcmp(text + i, "~~~~~", 5) == 0)
            memcpy(text + i, " ... ", 5);
    }
    lt = jslot_trimmed_len(text, 80);
    for (i = 0; i < lt; i++) {
        if (text[i] == '~')
            text[i] = ' ';
    }
    if (text[0] == ' ') {
        memmove(text, text + 1, 79);
        text[79] = ' ';
    }
    text[jslot_trimmed_len(text, 80)] = '\0';
}

static int jslot_is_recent(wsjtx_jttyslot_t *s, float f1,
    double tsync)
{
    int i;

    for (i = 0; i < s->nrecent; i++) {
        if (jslot_same_recent(f1, tsync, s->recent[i].f1,
            s->recent[i].tsync))
            return 1;
    }
    return 0;
}

static void jslot_remember_recent(wsjtx_jttyslot_t *s,
    float f1, double tsync)
{
    int i;

    if (s->nrecent >= JSLOT_MAX_RECENT) {
        for (i = 1; i < JSLOT_MAX_RECENT; i++)
            s->recent[i - 1] = s->recent[i];
    } else {
        s->nrecent++;
    }
    s->recent[s->nrecent - 1].f1 = f1;
    s->recent[s->nrecent - 1].tsync = tsync;
}

static void jslot_queue_update(wsjtx_jttyslot_t *s,
    const jslot_msg_t *msg, int complete, int terminal)
{
    int i;

    for (i = 0; i < s->npending; i++) {
        int at = (s->pending_first + i) % s->upcap;

        if (s->updates[at].id == msg->id) {
            s->updates[at].f1 = msg->f1;
            s->updates[at].start_tsync = msg->start_tsync;
            s->updates[at].latest_tsync = msg->tsync;
            s->updates[at].snr = msg->start_snr;
            memcpy(s->updates[at].decoded, msg->decoded, 81);
            s->updates[at].complete = complete;
            s->updates[at].terminal = terminal;
            return;
        }
    }
    if (s->npending >= s->upcap) {
        int cap = s->upcap * 2;
        jslot_update_t *grown = malloc(sizeof(*grown) *
            (size_t)cap);

        if (grown == NULL)
            return;
        for (i = 0; i < s->npending; i++) {
            grown[i] =
                s->updates[(s->pending_first + i) % s->upcap];
        }
        free(s->updates);
        s->updates = grown;
        s->upcap = cap;
        s->pending_first = 0;
    }
    {
        int at = (s->pending_first + s->npending) % s->upcap;

        s->updates[at].id = msg->id;
        s->updates[at].f1 = msg->f1;
        s->updates[at].start_tsync = msg->start_tsync;
        s->updates[at].latest_tsync = msg->tsync;
        s->updates[at].snr = msg->start_snr;
        memcpy(s->updates[at].decoded, msg->decoded, 81);
        s->updates[at].complete = complete;
        s->updates[at].terminal = terminal;
        s->npending++;
    }
}

static void jslot_remove_message(wsjtx_jttyslot_t *s,
    int at)
{
    if (at < 0 || at >= s->nactive)
        return;
    if (at < s->nactive - 1)
        s->active[at] = s->active[s->nactive - 1];
    s->nactive--;
}

static int jslot_start_message(wsjtx_jttyslot_t *s, float f1,
    double tsync, float snrdb, const char *decoded,
    int trailing, int is_last, jslot_msg_t *out)
{
    jslot_msg_t msgbuf;
    jslot_msg_t *msg = &msgbuf;
    int n;

    memset(out, 0, sizeof(*out));
    if (!is_last && s->nactive >= JSLOT_MAX_ACTIVE)
        return 0;
    jslot_remember_recent(s, f1, tsync);
    msg->id = s->next_id;
    s->next_id++;
    msg->f1 = f1;
    msg->tsync = tsync;
    msg->start_tsync = tsync;
    msg->start_snr = snrdb;
    n = (int)strlen(decoded);
    if (n > 80)
        n = 80;
    memcpy(msg->decoded, decoded, (size_t)n);
    memset(msg->decoded + n, ' ', (size_t)(80 - n));
    msg->decoded[80] = '\0';
    if (n >= 4 && memcmp(msg->decoded, "599 ", 4) == 0) {
        int t = jslot_trimmed_len(msg->decoded, 80);

        if (t > 79)
            t = 79;
        memmove(msg->decoded + 1, msg->decoded, (size_t)t);
        msg->decoded[0] = '~';
        n = t + 1;
    }
    msg->k = n;
    msg->trailing = trailing;
    jslot_queue_update(s, msg, is_last,
        is_last ? WSJTX_JTTYSLOT_COMPLETE :
        WSJTX_JTTYSLOT_GROWING);
    if (!is_last) {
        s->active[s->nactive] = *msg;
        s->nactive++;
    }
    *out = *msg;
    return 1;
}

static void jslot_msg_cat(char *decoded, const char *frag,
    int fraglen)
{
    int t = jslot_trimmed_len(decoded, 80);
    int room = 80 - t;
    int n = fraglen < room ? fraglen : room;

    memcpy(decoded + t, frag, (size_t)n);
    memset(decoded + t + n, ' ', (size_t)(room - n));
}

static int jslot_append_message(wsjtx_jttyslot_t *s, int at,
    float f1, double tsync, const char *decoded,
    int trailing, int is_last, int gap, jslot_msg_t *out)
{
    jslot_msg_t *msg;
    int k;
    int n;

    memset(out, 0, sizeof(*out));
    if (at < 0 || at >= s->nactive)
        return 0;
    jslot_remember_recent(s, f1, tsync);
    msg = &s->active[at];
    k = msg->k;
    n = (int)strlen(decoded);
    if (gap > 1) {
        int nstart = 0;
        int kz;
        int nchar;

        if (n >= 1 && decoded[0] == '~')
            nstart = 1;
        kz = k + 5 + (n - nstart);
        if (kz > 80)
            kz = 80;
        nchar = kz - k - 5;
        if (nchar < 0)
            nchar = 0;
        jslot_msg_cat(msg->decoded, "~~~~~", 5);
        jslot_msg_cat(msg->decoded, decoded + nstart, nchar);
        msg->k = k + 5 + nchar;
    } else {
        int kz = k + n;

        if (kz > 80)
            kz = 80;
        if (msg->trailing) {
            char frag[82];

            frag[0] = ' ';
            memcpy(frag + 1, decoded, (size_t)(kz - k));
            jslot_msg_cat(msg->decoded, frag, kz - k + 1);
        } else {
            jslot_msg_cat(msg->decoded, decoded, kz - k);
        }
        msg->k = kz;
    }
    msg->trailing = trailing;
    msg->f1 = f1;
    msg->tsync = tsync;
    jslot_queue_update(s, msg, is_last,
        is_last ? WSJTX_JTTYSLOT_COMPLETE :
        WSJTX_JTTYSLOT_GROWING);
    *out = *msg;
    if (is_last)
        jslot_remove_message(s, at);
    return 1;
}

static void jslot_prune(wsjtx_jttyslot_t *s,
    double forward_tsync)
{
    double oldest;
    float limit;
    int keep = 0;
    int i;

    oldest = forward_tsync -
        (double)(3.0f * s->prune_period / 4.0f);
    for (i = 0; i < s->nrecent; i++) {
        if (s->recent[i].tsync <
            oldest - JSLOT_HIST_TOL)
            continue;
        if (keep != i)
            s->recent[keep] = s->recent[i];
        keep++;
    }
    s->nrecent = keep;
    limit = 3.0f * s->prune_period + JSLOT_CONT_TOL_F;
    i = 0;
    while (i < s->nactive) {
        if (oldest - s->active[i].tsync > (double)limit) {
            jslot_queue_update(s, &s->active[i], 0,
                WSJTX_JTTYSLOT_EXPIRED);
            jslot_remove_message(s, i);
        } else {
            i++;
        }
    }
}

static void jslot_remember_alias(wsjtx_jttyslot_t *s, float f1,
    double tsync, const int tones[JSLOT_ALIAS_SYM])
{
    jslot_alias_t *ref;
    int i;

    for (i = 0; i < s->nalias; i++) {
        double dt = s->alias[i].tsync - tsync;
        float df = s->alias[i].f1 - f1;

        if (dt < 0.0)
            dt = -dt;
        if (df < 0.0f)
            df = -df;
        if (dt < 0.01 && df < 3.0f)
            return;
    }
    ref = &s->alias[s->next_alias];
    if (s->nalias < JSLOT_MAX_ALIAS)
        s->nalias++;
    s->next_alias++;
    if (s->next_alias >= JSLOT_MAX_ALIAS)
        s->next_alias = 0;
    ref->f1 = f1;
    ref->tsync = tsync;
    memcpy(ref->tones, tones, sizeof(ref->tones));
}

static int jslot_is_alias(wsjtx_jttyslot_t *s, float f1,
    double tsync, const int rx[JSLOT_ALIAS_SYM])
{
    int r;

    for (r = 0; r < s->nalias; r++) {
        float df = f1 - s->alias[r].f1;
        float adf = df < 0.0f ? -df : df;
        double dt;
        double nsym;
        int nshift;
        int ktone;
        int noverlap = 0;
        int nagree = 0;
        int gone = 0;
        int j;

        if (adf >= JSLOT_ALIAS_TONES * s->baud)
            continue;
        for (j = 0; j < s->nsubtracted; j++) {
            double sdt = s->subtracted[j].tsync -
                s->alias[r].tsync;
            float sdf = s->subtracted[j].f1 - s->alias[r].f1;

            if (sdt < 0.0)
                sdt = -sdt;
            if (sdf < 0.0f)
                sdf = -sdf;
            if (sdt < 0.001 && sdf < 0.1f)
                gone = 1;
        }
        if (gone)
            continue;
        dt = tsync - s->alias[r].tsync;
        if (dt < 0.0)
            dt = -dt;
        if (dt >= (double)s->frame_period32)
            continue;
        nsym = (tsync - s->alias[r].tsync) *
            (double)s->baud;
        {
            double frac = nsym - (double)jslot_nint_d(nsym);

            if (frac < 0.0)
                frac = -frac;
            if (frac > JSLOT_ALIAS_MAXFRAC)
                continue;
        }
        nshift = jslot_nint_d(nsym);
        if (nshift == 0)
            continue;
        ktone = -jslot_nint(df / s->baud);
        for (j = 0; j < JSLOT_ALIAS_SYM; j++) {
            int m = j + nshift;
            int expected;

            if (m < 0 || m >= JSLOT_ALIAS_SYM)
                continue;
            expected = s->alias[r].tones[m] + ktone;
            if (expected < 0 || expected > 3)
                continue;
            noverlap++;
            if (rx[j] == expected)
                nagree++;
        }
        if (noverlap < JSLOT_ALIAS_MINOVER)
            continue;
        if ((float)nagree >= JSLOT_ALIAS_MINAGREE *
            (float)noverlap)
            return 1;
    }
    return 0;
}

static void jslot_classify(float ef1, double etsync,
    float cf1, double ctsync, float frame_period,
    int *match, int *window_dupe, int *gap)
{
    float df1 = cf1 - ef1;
    double dtsync = ctsync - etsync;
    float adf = df1 < 0.0f ? -df1 : df1;
    int nfp;
    double fp_resid;

    *match = 0;
    *window_dupe = 0;
    *gap = 1;
    nfp = jslot_nint_d(dtsync / (double)frame_period);
    fp_resid = dtsync -
        (double)(frame_period * (float)nfp);
    if (fp_resid < 0.0)
        fp_resid = -fp_resid;
    if (nfp >= 1 && nfp <= JSLOT_MAX_GAP &&
        fp_resid < (double)JSLOT_CONT_TOL_F) {
        float df_tol = 10.0f + 3.0f * (float)(nfp - 1);

        if (adf < df_tol) {
            *match = 1;
            *gap = nfp;
        }
    }
    if (!*match) {
        double qstep = (double)(frame_period / 4.0f);
        int nstep = jslot_nint_d(dtsync / qstep);
        double resid = dtsync - qstep * nstep;
        int anstep = nstep < 0 ? -nstep : nstep;

        if (resid < 0.0)
            resid = -resid;
        if (anstep <= JSLOT_MAX_RETRO && adf < 10.0f &&
            resid < (double)0.003f &&
            !(anstep % 4 == 0 && nstep != 0)) {
            *match = 1;
            *window_dupe = 1;
        }
    }
}

static void jslot_subtract(wsjtx_jttyslot_t *s,
    wsjtx_complex_f *c0, const int *tones, float f1,
    int i0)
{
    int nss = s->nss;
    int nframe = JSLOT_NFRAME_SYM * nss;
    int nfft = s->nana;
    int nfilt = 2 * nss;
    float pi = 4.0f * atanf(1.0f);
    float sumw = 0.0f;
    double carrier = 8.0 * atan(1.0) * (double)f1 / 6000.0;
    int nramp;
    int i;
    int j;

    wsjtx_mod_kernel_render(s->wmod, tones,
        JSLOT_NFRAME_SYM, nss, carrier, s->cref, nframe);
    nramp = jslot_nint((float)nss / 8.0f);
    if (nramp > 0) {
        wsjtx_mod_ramp_c(s->cref, 0, nramp,
            (float)(2 * nramp), -1.0f);
        wsjtx_mod_ramp_c(s->cref,
            JSLOT_NFRAME_SYM * nss - nramp, nramp,
            (float)(2 * nramp), 1.0f);
    }
    for (i = 0; i < nfft; i++) {
        s->camp[i].re = 0.0f;
        s->camp[i].im = 0.0f;
    }
    for (i = 0; i < nframe; i++) {
        j = i0 + i;
        if (j < 0 || j >= s->n6)
            continue;
        s->camp[i].re = c0[j].re * s->cref[i].re +
            c0[j].im * s->cref[i].im;
        s->camp[i].im = c0[j].im * s->cref[i].re -
            c0[j].re * s->cref[i].im;
    }
    for (i = 0; i <= nfilt; i++) {
        float w;
        int jj = i - nfilt / 2;

        w = cosf(pi * (float)jj / (float)nfilt);
        w *= w;
        sumw += w;
        s->cw[i].re = w;
        s->cw[i].im = 0.0f;
    }
    for (i = 0; i <= nfilt; i++) {
        s->cw[i].re /= sumw;
        s->cw[i].im /= sumw;
    }
    for (i = nfilt + 1; i < nfft; i++) {
        s->cw[i].re = 0.0f;
        s->cw[i].im = 0.0f;
    }
    {
        int rot = nfilt / 2 + 1;

        for (i = 0; i < nfft; i++) {
            int src = (i + rot) % nfft;

            s->spec[i] = s->cw[src];
        }
        for (i = 0; i < nfft; i++)
            s->cw[i] = s->spec[i];
    }
    wsjtx_fft_cc_forward(s->sub_fwd, s->cw, s->spec);
    {
        float fac = 1.0f / (float)nfft;

        for (i = 0; i < nfft; i++) {
            s->cw[i].re = s->spec[i].re * fac;
            s->cw[i].im = s->spec[i].im * fac;
        }
    }
    wsjtx_fft_cc_forward(s->sub_fwd, s->camp, s->spec);
    for (i = 0; i < nfft; i++) {
        float re = s->spec[i].re * s->cw[i].re -
            s->spec[i].im * s->cw[i].im;
        float im = s->spec[i].re * s->cw[i].im +
            s->spec[i].im * s->cw[i].re;

        s->spec[i].re = re;
        s->spec[i].im = im;
    }
    wsjtx_fft_cc_backward(s->sub_bwd, s->spec, s->cfilt);
    for (i = 0; i < nframe; i++) {
        j = i0 + i;
        if (j < 0 || j >= s->n6)
            continue;
        c0[j].re -= s->cfilt[i].re * s->cref[i].re -
            s->cfilt[i].im * s->cref[i].im;
        c0[j].im -= s->cfilt[i].re * s->cref[i].im +
            s->cfilt[i].im * s->cref[i].re;
    }
}

wsjtx_jttyslot_t *wsjtx_jttyslot_alloc(void)
{
    wsjtx_jttyslot_t *s = calloc(1, sizeof(*s));

    if (s == NULL)
        return NULL;
    s->wmod = wsjtx_mod_alloc();
    if (s->wmod == NULL) {
        wsjtx_jttyslot_free(s);
        return NULL;
    }
    return s;
}

static void jslot_free_dsp(wsjtx_jttyslot_t *s)
{
    wsjtx_jttysync_free(s->sync);
    wsjtx_jttydecode_free(s->dec);
    wsjtx_jttycode_free(s->code);
    wsjtx_fft_cc_free(s->sub_fwd);
    wsjtx_fft_cc_free(s->sub_bwd);
    free(s->cref);
    free(s->camp);
    free(s->spec);
    free(s->cfilt);
    free(s->cw);
    s->sync = NULL;
    s->dec = NULL;
    s->code = NULL;
    s->sub_fwd = NULL;
    s->sub_bwd = NULL;
    s->cref = NULL;
    s->camp = NULL;
    s->spec = NULL;
    s->cfilt = NULL;
    s->cw = NULL;
}

static void jslot_free_call(wsjtx_jttyslot_t *s)
{
    jslot_free_dsp(s);
    free(s->updates);
    s->updates = NULL;
}

void wsjtx_jttyslot_free(wsjtx_jttyslot_t *s)
{
    if (s == NULL)
        return;
    jslot_free_call(s);
    wsjtx_mod_free(s->wmod);
    free(s);
}

static int jslot_merge(wsjtx_jttyslot_t *s, int idx,
    float f1, float xdt, int nsync, float pt, float pa,
    float gate_snrdb, const int *irxsync, int ic_label)
{
    wsjtx_jttyframe_t frame;
    double tsync;
    int ok;
    int i;

    ok = wsjtx_jttydecode_decode(s->dec, s->code,
        wsjtx_jttysync_base(s->sync), f1, xdt, nsync, pt,
        pa, gate_snrdb, &frame);
    if (!ok)
        return 0;
    s->ndecodes++;
    tsync = jslot_sample_time(s, s->istart) + (double)xdt;
    s->cand_tsync[idx] = tsync;
    snprintf(s->cand_decoded[idx], sizeof(s->cand_decoded[idx]),
        "%s", frame.decoded);
    if (ic_label >= 0) {
        int rx_frame[JSLOT_ALIAS_SYM];

        for (i = 0; i < JSLOT_NSYNC_SYM; i++)
            rx_frame[i] = irxsync[i];
        for (i = 0; i < WSJTX_JTTY_INFO_BITS; i++)
            rx_frame[JSLOT_NSYNC_SYM + i] = frame.rx[i];
        if (jslot_is_alias(s, f1, tsync, rx_frame))
            return 0;
    }
    for (i = 0; i < idx; i++) {
        double dt = s->cand_tsync[i] - tsync;

        if (dt < 0.0)
            dt = -dt;
        if (strcmp(s->cand_decoded[i], frame.decoded) == 0 &&
            dt < (double)0.032f)
            return 1;
    }
    if (s->ichan != 0) {
        for (i = 0; i < s->n_ch0_ok; i++) {
            if (jslot_same_frame(f1, tsync, s->ch0_f1[i],
                s->ch0_tsync[i]))
                return 1;
        }
    }
    {
        int full[JSLOT_NFRAME_SYM];
        int i0 = jslot_nint(xdt * JSLOT_FSAMPLE);

        wsjtx_jttyfec_frame(frame.payload, full);
        jslot_subtract(s, wsjtx_jttysync_base(s->sync), full,
            f1, i0);
        s->any_subtracted = 1;
        jslot_remember_alias(s, f1, tsync, full);
        s->s0_valid = 0;
        if (s->nsubtracted < JSLOT_MAX_SUB) {
            jslot_sub_t *sub = &s->subtracted[s->nsubtracted];

            s->nsubtracted++;
            sub->f1 = f1;
            sub->tsync = tsync;
            memcpy(sub->payload, frame.payload,
                sizeof(sub->payload));
        }
    }
    {
        int is_pure_dupe = jslot_is_recent(s, f1, tsync);
        int match = 0;
        int best_cont = 0;
        int best_gap = 1;
        float best_df = 1.0e30f;
        int have_win = 0;
        jslot_msg_t accepted;
        int accepted_ok;

        if (!is_pure_dupe && s->nactive > 0) {
            for (i = 0; i < s->nactive; i++) {
                int m;
                int win;
                int gap;

                jslot_classify(s->active[i].f1,
                    s->active[i].tsync, f1, tsync,
                    s->frame_period32, &m, &win, &gap);
                if (!m)
                    continue;
                if (win) {
                    have_win = 1;
                    continue;
                }
                {
                    float df = f1 - s->active[i].f1;

                    if (df < 0.0f)
                        df = -df;
                    if (df < best_df) {
                        best_df = df;
                        best_cont = i + 1;
                        best_gap = gap;
                    }
                }
            }
            if (have_win) {
                match = 1;
                is_pure_dupe = 1;
            } else if (best_cont > 0) {
                match = 1;
            }
        }
        if (!is_pure_dupe && match) {
            accepted_ok = jslot_append_message(s, best_cont - 1,
                f1, tsync, frame.decoded, frame.trailing_sep,
                frame.is_last_frame, best_gap, &accepted);
            if (!accepted_ok)
                return 1;
        } else if (!is_pure_dupe) {
            accepted_ok = jslot_start_message(s, f1, tsync,
                frame.snrdb, frame.decoded,
                frame.trailing_sep, frame.is_last_frame,
                &accepted);
            if (!accepted_ok)
                return 1;
        }
    }
    return 1;
}

static void jslot_pick(void *ctx,
    const wsjtx_jttycand_t *cand)
{
    wsjtx_jttyslot_t *s = ctx;
    int idx = s->ncand;
    int decoded_ok = 0;

    s->cand_tsync[idx] = jslot_sample_time(s, s->istart) +
        (double)cand->xdt;
    s->cand_decoded[idx][0] = '\0';
    if (s->ichan == 0) {
        if (cand->nsync > 6 && cand->snrdb >= s->smin)
            decoded_ok = jslot_merge(s, idx, cand->f1,
                cand->xdt, cand->nsync, cand->pt, cand->pa,
                cand->snrdb, cand->irxsync, cand->ic);
    } else {
        if (cand->nsync > 8 && cand->snrdb >= 5.0f)
            decoded_ok = jslot_merge(s, idx, cand->f1,
                cand->xdt, cand->nsync, cand->pt, cand->pa,
                cand->snrdb, cand->irxsync, cand->ic);
    }
    if (decoded_ok) {
        if (s->ichan == 0) {
            wsjtx_jttysync_record_ch0(s->sync, cand->f1);
            if (s->n_ch0_ok < 16) {
                s->ch0_f1[s->n_ch0_ok] = cand->f1;
                s->ch0_tsync[s->n_ch0_ok] = s->cand_tsync[idx];
                s->n_ch0_ok++;
            }
        }
        s->channel_decoded = 1;
    }
    s->last_pt = cand->pt;
    s->last_pa = cand->pa;
    s->last_snrdb = cand->snrdb;
    s->ncand++;
}

static void jslot_retry(wsjtx_jttyslot_t *s)
{
    int ir;

    if (s->channel_decoded)
        return;
    for (ir = 0; ir < s->nactive; ir++) {
        float f1 = s->active[ir].f1;
        double back;
        float xdt_retry;

        if (f1 < s->fc - s->fwid || f1 > s->fc + s->fwid)
            continue;
        back = jslot_sample_time(s, s->istart) -
            s->active[ir].tsync - (double)s->frame_period32;
        if (back < 0.0)
            back = -back;
        if (back > (double)JSLOT_CONT_TOL_F)
            continue;
        xdt_retry = (float)(s->active[ir].tsync +
            (double)s->frame_period32 -
            jslot_sample_time(s, s->istart));
        if (xdt_retry < 0.0f)
            continue;
        if (s->ncand >= JSLOT_MAXCAND)
            break;
        {
            int idx = s->ncand;
            int decoded_ok;

            s->cand_tsync[idx] = jslot_sample_time(s, s->istart) +
                (double)xdt_retry;
            s->cand_decoded[idx][0] = '\0';
            decoded_ok = jslot_merge(s, idx, f1, xdt_retry,
                -1, s->last_pt, s->last_pa, s->last_snrdb,
                NULL, -1);
            if (decoded_ok) {
                if (s->ichan == 0) {
                    wsjtx_jttysync_record_ch0(s->sync, f1);
                    if (s->n_ch0_ok < 16) {
                        s->ch0_f1[s->n_ch0_ok] = f1;
                        s->ch0_tsync[s->n_ch0_ok] =
                            s->cand_tsync[idx];
                        s->n_ch0_ok++;
                    }
                }
                s->channel_decoded = 1;
            }
            s->ncand++;
        }
        break;
    }
}

static void jslot_process_channel(wsjtx_jttyslot_t *s,
    int ichan)
{
    int room = JSLOT_MAXCAND - s->ncand;

    s->ichan = ichan;
    s->channel_decoded = 0;
    wsjtx_jttysync_window(s->sync, ichan, &s->fc, &s->fwid);
    if (room > 0)
        wsjtx_jttysync_channel_cb(s->sync, ichan, 2, s->smin,
            s->cands + s->ncand, room, jslot_pick, s);
    jslot_retry(s);
}

static int jslot_nchan(int span)
{
    int nchan = jslot_nint((float)span / 300.0f);

    if (nchan > 16)
        nchan = 16;
    if (nchan < 2)
        nchan = 2;
    return nchan;
}

static void jslot_mdecode(wsjtx_jttyslot_t *s, int istart,
    int istart0)
{
    long quiet = 0;
    int i;
    int ipass;
    int ichan;

    s->nsubtracted = 0;
    if (istart == istart0 && !s->interferer_pending) {
        s->ndecodes = 0;
        jslot_reset_search(s);
    }
    for (i = 0; i < s->nchunk; i++)
        quiet += s->pcm[istart - 1 + i] >= 0 ?
            s->pcm[istart - 1 + i] : -s->pcm[istart - 1 + i];
    if (quiet == 0) {
        s->interferer_pending = 0;
        return;
    }
    wsjtx_jttysync_load(s->sync, s->pcm + istart - 1, s->nfa,
        s->nfb, s->f0, s->ftol);
    s->istart = istart;
    s->s0_valid = 1;
    if (s->interferer_pending) {
        int full[JSLOT_NFRAME_SYM];
        float xdt = (float)(s->interferer_tsync -
            jslot_sample_time(s, istart));
        int i0 = jslot_nint(xdt * JSLOT_FSAMPLE);

        wsjtx_jttyfec_frame(s->interferer_payload, full);
        jslot_subtract(s, wsjtx_jttysync_base(s->sync), full,
            s->interferer_f1, i0);
        s->s0_valid = 0;
    }
    s->interferer_pending = 0;
    s->ncand = 0;
    s->any_subtracted = 0;
    s->n_ch0_ok = 0;
    for (ipass = 1; ipass <= 2; ipass++) {
        if (ipass == 2 && !s->any_subtracted)
            break;
        if (!s->s0_valid) {
            wsjtx_jttysync_refresh(s->sync);
            s->s0_valid = 1;
        }
        jslot_process_channel(s, 0);
    }
    s->any_subtracted = 0;
    {
        int nchan = jslot_nchan(s->nfb - s->nfa);

        for (ipass = 1; ipass <= 2; ipass++) {
            if (ipass == 2 && !s->any_subtracted)
                break;
            if (!s->s0_valid) {
                wsjtx_jttysync_refresh(s->sync);
                s->s0_valid = 1;
            }
            for (ichan = 1; ichan <= nchan; ichan++)
                jslot_process_channel(s, ichan);
            s->s0_valid = 0;
        }
    }
}

static void jslot_step(wsjtx_jttyslot_t *s, int istart,
    int istart0)
{
    int n_local;
    float f1_local[JSLOT_MAX_SUB];
    double tsync_local[JSLOT_MAX_SUB];
    int payload_local[JSLOT_MAX_SUB]
        [WSJTX_JTTY_PAYLOAD_BITS];
    int i;
    int k;

    jslot_prune(s, jslot_sample_time(s, istart));
    s->interferer_pending = 0;
    jslot_mdecode(s, istart, istart0);
    n_local = s->nsubtracted;
    for (i = 0; i < n_local; i++) {
        f1_local[i] = s->subtracted[i].f1;
        tsync_local[i] = s->subtracted[i].tsync;
        memcpy(payload_local[i], s->subtracted[i].payload,
            sizeof(payload_local[i]));
    }
    for (i = 0; i < n_local; i++) {
        for (k = 1; k <= JSLOT_MAX_RETRO; k++) {
            int istart_prev = istart - k * s->nstep;

            if (istart_prev < 1)
                continue;
            s->interferer_pending = 1;
            s->interferer_f1 = f1_local[i];
            s->interferer_tsync = tsync_local[i];
            memcpy(s->interferer_payload, payload_local[i],
                sizeof(s->interferer_payload));
            jslot_mdecode(s, istart_prev, istart0);
        }
    }
}

static void jslot_drain(wsjtx_jttyslot_t *s)
{
    int count = s->npending;

    if (count > JSLOT_MAX_ACTIVE)
        count = JSLOT_MAX_ACTIVE;
    while (count > 0) {
        jslot_update_t *u = &s->updates[s->pending_first];
        char text[81];

        jslot_display_text(u->decoded, text);
        if (s->cb != NULL)
            s->cb(s->cbctx, u->id, u->f1,
                (float)u->start_tsync, jslot_nint(u->snr),
                u->complete, u->terminal, text);
        s->pending_first++;
        if (s->pending_first >= s->upcap)
            s->pending_first = 0;
        s->npending--;
        count--;
    }
    if (s->npending == 0)
        s->pending_first = 0;
}

int wsjtx_jttyslot_decode(wsjtx_jttyslot_t *s,
    const int16_t *pcm, int npts,
    const wsjtx_jttyslot_opts_t *opts,
    wsjtx_jttyslot_cb cb, void *ctx)
{
    int nframe;
    int nchunk;
    int istart;
    int i;

    if (s == NULL || pcm == NULL || opts == NULL)
        return -1;
    if (opts->nsps != 240 && opts->nsps != 320 &&
        opts->nsps != 384 && opts->nsps != 480)
        return -1;
    jslot_free_call(s);
    nframe = JSLOT_NFRAME_SYM * opts->nsps;
    nchunk = nframe + nframe / 4;
    if (npts < nchunk)
        return -1;
    s->nsps = opts->nsps;
    s->nss = opts->nsps / 2;
    s->nframe = nframe;
    s->nchunk = nchunk;
    s->n6 = nchunk / 2;
    s->nstep = nframe / 4;
    s->nfa = opts->nfa;
    s->nfb = opts->nfb;
    s->f0 = opts->f0;
    s->ftol = opts->ftol;
    s->smin = opts->smin;
    s->baud = JSLOT_FSAMPLE / (float)s->nss;
    s->prune_period = (float)nframe / 12000.0f;
    s->frame_period32 = (float)(nframe / 2) / 6000.0f;
    s->nana = 1;
    {
        int exp = jslot_nint(logf((float)nchunk) / logf(2.0f) +
            0.5f);

        for (i = 0; i < exp; i++)
            s->nana *= 2;
    }
    if (s->nana < 2)
        s->nana = 2;
    s->pcm = pcm;
    s->npts = npts;
    s->cb = cb;
    s->cbctx = ctx;
    s->sync = wsjtx_jttysync_alloc(s->nsps, nchunk);
    s->dec = wsjtx_jttydecode_alloc(s->nss, nchunk / 2);
    s->code = wsjtx_jttycode_alloc();
    s->cref = malloc(sizeof(*s->cref) *
        (size_t)(JSLOT_NFRAME_SYM * s->nss));
    s->camp = malloc(sizeof(*s->camp) * (size_t)s->nana);
    s->spec = malloc(sizeof(*s->spec) * (size_t)s->nana);
    s->cfilt = malloc(sizeof(*s->cfilt) * (size_t)s->nana);
    s->cw = malloc(sizeof(*s->cw) * (size_t)s->nana);
    s->sub_fwd = wsjtx_fft_cc_alloc(s->nana);
    s->sub_bwd = wsjtx_fft_cc_alloc(s->nana);
    s->upcap = JSLOT_MAX_ACTIVE;
    s->updates = malloc(sizeof(*s->updates) *
        (size_t)s->upcap);
    if (s->sync == NULL || s->dec == NULL || s->code == NULL ||
        s->cref == NULL || s->camp == NULL || s->spec == NULL ||
        s->cfilt == NULL || s->cw == NULL ||
        s->sub_fwd == NULL || s->sub_bwd == NULL ||
        s->updates == NULL) {
        jslot_free_call(s);
        return -1;
    }
    s->nactive = 0;
    s->nrecent = 0;
    s->nalias = 0;
    s->next_alias = 0;
    s->next_id = 1;
    s->ndecodes = 0;
    s->npending = 0;
    s->pending_first = 0;
    s->interferer_pending = 0;
    s->nsubtracted = 0;
    s->n_ch0_ok = 0;
    s->rx_origin = 0;
    s->rx_running = 0;
    istart = 1;
    while (istart + nchunk - 1 <= npts) {
        jslot_step(s, istart, 1);
        jslot_drain(s);
        istart += s->nstep;
    }
    return 0;
}

wsjtx_jttyrx_t *wsjtx_jttyrx_alloc(void)
{
    return wsjtx_jttyslot_alloc();
}

void wsjtx_jttyrx_free(wsjtx_jttyrx_t *r)
{
    wsjtx_jttyslot_free(r);
}

static void jslot_rx_clear_retro(wsjtx_jttyslot_t *s)
{
    s->rx_retro_active = 0;
    s->rx_retro_count = 0;
    s->rx_retro_signal = 1;
    s->rx_retro_step = 1;
}

static int jslot_rx_ensure(wsjtx_jttyslot_t *s, int nsps)
{
    int nframe = JSLOT_NFRAME_SYM * nsps;
    int nchunk = nframe + nframe / 4;
    int i;

    if (s->sync != NULL && s->nsps == nsps)
        return 0;
    jslot_free_dsp(s);
    s->nsps = nsps;
    s->nss = nsps / 2;
    s->nframe = nframe;
    s->nchunk = nchunk;
    s->n6 = nchunk / 2;
    s->nstep = nframe / 4;
    s->baud = JSLOT_FSAMPLE / (float)s->nss;
    s->prune_period = (float)nframe / 12000.0f;
    s->frame_period32 = (float)(nframe / 2) / 6000.0f;
    s->nana = 1;
    {
        int exp = jslot_nint(logf((float)nchunk) / logf(2.0f) +
            0.5f);

        for (i = 0; i < exp; i++)
            s->nana *= 2;
    }
    if (s->nana < 2)
        s->nana = 2;
    s->sync = wsjtx_jttysync_alloc(s->nsps, nchunk);
    s->dec = wsjtx_jttydecode_alloc(s->nss, nchunk / 2);
    s->code = wsjtx_jttycode_alloc();
    s->cref = malloc(sizeof(*s->cref) *
        (size_t)(JSLOT_NFRAME_SYM * s->nss));
    s->camp = malloc(sizeof(*s->camp) * (size_t)s->nana);
    s->spec = malloc(sizeof(*s->spec) * (size_t)s->nana);
    s->cfilt = malloc(sizeof(*s->cfilt) * (size_t)s->nana);
    s->cw = malloc(sizeof(*s->cw) * (size_t)s->nana);
    s->sub_fwd = wsjtx_fft_cc_alloc(s->nana);
    s->sub_bwd = wsjtx_fft_cc_alloc(s->nana);
    if (s->sync == NULL || s->dec == NULL || s->code == NULL ||
        s->cref == NULL || s->camp == NULL || s->spec == NULL ||
        s->cfilt == NULL || s->cw == NULL ||
        s->sub_fwd == NULL || s->sub_bwd == NULL) {
        jslot_free_dsp(s);
        return -1;
    }
    if (s->updates == NULL) {
        s->upcap = JSLOT_MAX_ACTIVE;
        s->updates = malloc(sizeof(*s->updates) *
            (size_t)s->upcap);
        if (s->updates == NULL)
            return -1;
    }
    return 0;
}

void wsjtx_jttyrx_begin(wsjtx_jttyrx_t *r,
    int64_t grid_origin, int64_t first_search, int nsps)
{
    int64_t step;
    int64_t start;
    int64_t rem;

    if (r == NULL)
        return;
    wsjtx_jttyrx_end(r, WSJTX_JTTYSLOT_RECEPTION_ENDED);
    if (nsps != 240 && nsps != 320 && nsps != 384 &&
        nsps != 480)
        return;
    if (jslot_rx_ensure(r, nsps) != 0)
        return;
    step = (int64_t)(JSLOT_NFRAME_SYM * nsps / 4);
    start = first_search > grid_origin ? first_search :
        grid_origin;
    rem = (grid_origin - start) % step;
    start += (rem + step) % step;
    r->rx_grid = grid_origin;
    r->rx_first = start;
    r->rx_next = start;
    r->rx_nsps = nsps;
    r->rx_running = 1;
    r->nactive = 0;
    r->nrecent = 0;
    r->nalias = 0;
    r->next_alias = 0;
    r->next_id = 1;
    r->ndecodes = 0;
    jslot_rx_clear_retro(r);
}

int64_t wsjtx_jttyrx_next_search(const wsjtx_jttyrx_t *r)
{
    if (r == NULL)
        return -1;
    return r->rx_next;
}

int64_t wsjtx_jttyrx_next_required(const wsjtx_jttyrx_t *r)
{
    int64_t step;
    int64_t need;

    if (r == NULL)
        return -1;
    step = (int64_t)(JSLOT_NFRAME_SYM * r->rx_nsps / 4);
    need = r->rx_next - (int64_t)JSLOT_MAX_RETRO * step;
    return r->rx_first > need ? r->rx_first : need;
}

static void jslot_rx_arm_retro(wsjtx_jttyslot_t *s)
{
    int i;

    s->rx_retro_active = 1;
    s->rx_retro_count = s->nsubtracted;
    s->rx_retro_signal = 1;
    s->rx_retro_step = 1;
    for (i = 0; i < s->nsubtracted; i++) {
        s->rx_retro_f1[i] = s->subtracted[i].f1;
        s->rx_retro_tsync[i] = s->subtracted[i].tsync;
        memcpy(s->rx_retro_payload[i],
            s->subtracted[i].payload,
            sizeof(s->rx_retro_payload[i]));
    }
}

int wsjtx_jttyrx_process(wsjtx_jttyrx_t *r,
    const int16_t *pcm, int count, int64_t first_sample,
    int64_t stop_sample, int max_steps, int nfa, int nfb,
    float f0, float ftol)
{
    int nframe;
    int nchunk;
    int step;
    int64_t limit;
    int steps = 0;

    if (r == NULL || pcm == NULL)
        return -1;
    if (!r->rx_running || count < 0)
        return -1;
    if (first_sample > wsjtx_jttyrx_next_required(r))
        return -2;
    if (max_steps <= 0 || count == 0)
        return 0;
    if (jslot_rx_ensure(r, r->rx_nsps) != 0)
        return -1;
    nframe = JSLOT_NFRAME_SYM * r->rx_nsps;
    nchunk = nframe + nframe / 4;
    step = nframe / 4;
    limit = stop_sample < first_sample + (int64_t)count ?
        stop_sample : first_sample + (int64_t)count;
    r->rx_origin = first_sample;
    r->nfa = nfa;
    r->nfb = nfb;
    r->f0 = f0;
    r->ftol = ftol;
    r->smin = 4.6f;
    r->pcm = pcm;
    r->npts = count;
    while (steps < max_steps) {
        int performed = 0;

        while (r->rx_retro_active && !performed) {
            int signal = r->rx_retro_signal;
            int retro_step = r->rx_retro_step;
            int64_t search;
            int index;

            if (signal > r->rx_retro_count) {
                jslot_rx_clear_retro(r);
                r->rx_next += (int64_t)step;
                break;
            }
            r->rx_retro_step = retro_step + 1;
            if (retro_step > JSLOT_MAX_RETRO) {
                r->rx_retro_signal = signal + 1;
                r->rx_retro_step = 1;
                continue;
            }
            search = r->rx_next -
                (int64_t)retro_step * (int64_t)step;
            if (search < r->rx_first)
                continue;
            index = (int)(search - first_sample) + 1;
            if (index < 1 || index + nchunk - 1 > count)
                return -2;
            r->interferer_pending = 1;
            r->interferer_f1 = r->rx_retro_f1[signal - 1];
            r->interferer_tsync =
                r->rx_retro_tsync[signal - 1];
            memcpy(r->interferer_payload,
                r->rx_retro_payload[signal - 1],
                sizeof(r->interferer_payload));
            jslot_mdecode(r, index, 0);
            steps++;
            performed = 1;
        }
        if (performed)
            continue;
        if (r->rx_next + (int64_t)nchunk > limit)
            break;
        {
            int index = (int)(r->rx_next - first_sample) + 1;

            jslot_prune(r, jslot_sample_time(r, index));
            r->interferer_pending = 0;
            jslot_mdecode(r, index, 0);
            steps++;
            if (r->nsubtracted > 0)
                jslot_rx_arm_retro(r);
            else
                r->rx_next += (int64_t)step;
        }
    }
    return steps;
}

int wsjtx_jttyrx_process_final(wsjtx_jttyrx_t *r,
    const int16_t *pcm, int count, int64_t first_sample,
    int64_t stop_sample, int max_steps, int nfa, int nfb,
    float f0, float ftol)
{
    int nframe;
    int nchunk;
    int64_t step;
    int64_t last;
    int64_t num;
    int64_t final_search;
    int64_t window_end;
    int64_t npad;
    int64_t ncopy;
    int16_t *padded;
    int rc;
    int64_t i;

    if (r == NULL || pcm == NULL)
        return -1;
    if (!r->rx_running || count < 0)
        return -1;
    nframe = JSLOT_NFRAME_SYM * r->rx_nsps;
    nchunk = nframe + nframe / 4;
    step = (int64_t)nframe / 4;
    last = stop_sample < first_sample + (int64_t)count ?
        stop_sample : first_sample + (int64_t)count;
    num = last - (int64_t)nchunk + 1 - r->rx_first;
    if (num < 0)
        num = 0;
    final_search = r->rx_first +
        step * ((num + step - 1) / step);
    window_end = final_search + nchunk;
    if (last - final_search < nframe / 2)
        window_end = last;
    npad = window_end - first_sample;
    if (npad < 0)
        npad = 0;
    padded = calloc((size_t)(npad > 0 ? npad : 1),
        sizeof(*padded));
    if (padded == NULL)
        return -1;
    ncopy = last - first_sample;
    if (ncopy > count)
        ncopy = count;
    for (i = 0; i < ncopy; i++)
        padded[i] = pcm[i];
    rc = wsjtx_jttyrx_process(r, padded, (int)npad,
        first_sample, window_end, max_steps, nfa, nfb, f0,
        ftol);
    free(padded);
    return rc;
}

void wsjtx_jttyrx_end(wsjtx_jttyrx_t *r, int reason)
{
    int i;
    int terminal;

    if (r == NULL || !r->rx_running)
        return;
    terminal = reason == WSJTX_JTTYSLOT_EXPIRED ?
        WSJTX_JTTYSLOT_EXPIRED :
        WSJTX_JTTYSLOT_RECEPTION_ENDED;
    for (i = 0; i < r->nactive; i++)
        jslot_queue_update(r, &r->active[i], 0, terminal);
    jslot_reset_search(r);
    jslot_rx_clear_retro(r);
    r->rx_running = 0;
}

int wsjtx_jttyrx_take(wsjtx_jttyrx_t *r, int capacity,
    char *text, int64_t *ids, float *freqs, double *starts,
    double *latest, int *terminals, int *snrs)
{
    int n;
    int i;

    if (r == NULL || capacity <= 0)
        return 0;
    if (text == NULL || ids == NULL || freqs == NULL ||
        starts == NULL || latest == NULL ||
        terminals == NULL || snrs == NULL)
        return 0;
    if (r->updates == NULL || r->upcap <= 0)
        return 0;
    n = capacity < r->npending ? capacity : r->npending;
    for (i = 0; i < n; i++) {
        jslot_update_t *u =
            &r->updates[(r->pending_first + i) % r->upcap];
        char line[81];
        size_t len;

        jslot_display_text(u->decoded, line);
        len = strlen(line);
        memcpy(text + i * 80, line, len);
        memset(text + i * 80 + len, ' ', 80 - len);
        ids[i] = u->id;
        freqs[i] = u->f1;
        starts[i] = u->start_tsync;
        latest[i] = u->latest_tsync;
        terminals[i] = u->terminal;
        snrs[i] = jslot_nint(u->snr);
    }
    r->pending_first = (r->pending_first + n) % r->upcap;
    r->npending -= n;
    if (r->npending == 0)
        r->pending_first = 0;
    return n;
}
