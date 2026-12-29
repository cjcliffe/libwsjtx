/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/js8code.h>
#include <wsjtx/js8tx.h>
#include "js8tx_vectors.inc"

static int fails = 0;

static void check_int(const char *tag, int i,
    const char *field, int got, int want)
{
    if (got != want) {
        printf("FAIL %s-%d %s got %d want %d\n", tag, i,
            field, got, want);
        fails++;
    }
}

static void check_tones(int i, const int *got,
    const int *want)
{
    int k;

    for (k = 0; k < 79; k++) {
        if (got[k] != want[k]) {
            printf("FAIL tone-%d at %d got %d want %d\n",
                i, k, got[k], want[k]);
            fails++;
            return;
        }
    }
}

static double tone_freq(const int16_t *s, size_t n)
{
    double r0 = 0.0, r1 = 0.0;
    double r;
    size_t k;

    for (k = 0; k < n; k++)
        r0 += (double)s[k] * (double)s[k];
    for (k = 0; k + 1 < n; k++)
        r1 += (double)s[k] * (double)s[k + 1];
    r = r1 / r0;
    if (r > 1.0)
        r = 1.0;
    if (r < -1.0)
        r = -1.0;
    return 48000.0 * acos(r) /
        (2.0 * 3.14159265358979323846);
}

static void one_wave(int submode, const int *tones)
{
    wsjtx_js8sub_t sub;
    int16_t *out;
    int n, rc;
    double spacing;
    size_t nsym, k;
    int peak = 0, trough = 0;

    wsjtx_js8_submode(submode, &sub);
    n = wsjtx_js8tx_nsamples(submode);
    if (n != 79 * 4 * sub.nsps) {
        printf("FAIL wave-%d nsamples got %d want %d\n",
            submode, n, 79 * 4 * sub.nsps);
        fails++;
        return;
    }
    out = (int16_t *)malloc((size_t)n * sizeof(*out));
    if (!out) {
        printf("FAIL wave-%d malloc\n", submode);
        fails++;
        return;
    }
    rc = wsjtx_js8tx_modulate(submode, tones, 1500.0, out,
        (size_t)n);
    if (rc != 0) {
        printf("FAIL wave-%d modulate rc=%d\n", submode,
            rc);
        fails++;
        free(out);
        return;
    }
    spacing = 12000.0 / (double)sub.nsps;
    nsym = (size_t)4 * (size_t)sub.nsps;
    /* Symbol 10 oscillates at its own tone frequency. */
    {
        double f10 = 1500.0 + (double)tones[10] * spacing;
        double fest = tone_freq(out + 10 * nsym, nsym);
        double d = fest > f10 ? fest - f10 : f10 - fest;

        if (!(d < spacing / 10.0)) {
            printf("FAIL wave-%d tone freq %g want %g\n",
                submode, fest, f10);
            fails++;
        }
    }
    for (k = 5 * nsym; k < 71 * nsym; k++) {
        if (out[k] > peak)
            peak = out[k];
        if (out[k] < trough)
            trough = out[k];
    }
    if (peak < 32000 || peak > 32767) {
        printf("FAIL wave-%d peak %d\n", submode, peak);
        fails++;
    }
    if (trough > -32000 || trough < -32767) {
        printf("FAIL wave-%d trough %d\n", submode,
            trough);
        fails++;
    }
    /* The tail fades under its envelope. */
    {
        unsigned i0 = (unsigned)((79 - 0.017) * 4.0 *
            (double)sub.nsps);
        double amp = 32767.0 *
            pow(0.98, (double)((size_t)n - 1 - i0));
        double last = out[n - 1] < 0 ?
            -(double)out[n - 1] : (double)out[n - 1];

        if (!(last <= amp + 1.0)) {
            printf("FAIL wave-%d tail %g over %g\n",
                submode, last, amp);
            fails++;
        }
    }
    /* First and middle samples match an independent pass. */
    {
        double phi = 0.0, amp = 32767.0;
        double dphi = 0.0;
        int isym0 = -1;
        size_t marks[2] = { 0, (size_t)n / 2 };
        int mi;

        for (k = 0; k < (size_t)n; k++) {
            int isym = (int)((double)k /
                (4.0 * (double)sub.nsps));
            long want;

            if (isym != isym0) {
                dphi = 2.0 * 3.14159265358979323846 *
                    (1500.0 + (double)tones[isym] *
                    spacing) / 48000.0;
                isym0 = isym;
            }
            phi += dphi;
            if (phi > 2.0 * 3.14159265358979323846)
                phi -= 2.0 * 3.14159265358979323846;
            want = lround(amp * sin(phi));
            for (mi = 0; mi < 2; mi++) {
                if (k == marks[mi]) {
                    long got = out[k];
                    long d = got > want ? got - want :
                        want - got;

                    if (d > 1) {
                        printf("FAIL wave-%d sample%lu "
                            "got %ld want %ld\n", submode,
                            (unsigned long)k, got, want);
                        fails++;
                    }
                }
            }
        }
    }
    free(out);
}

int main(void)
{
    int i, k;
    static const int bad_subs[] = { 3, 5, 6, 7, 9, 16,
        -1, 100 };
    static const char bad_chars[] = { '/', '?', '.', ' ',
        ':', '@', '~', 0x01, 0x7f };

    for (i = 0; i < js8tx_tone_n; i++) {
        int tones[79];
        int rc = wsjtx_js8tx_encode(
            js8tx_tone_vec[i].frame, js8tx_tone_vec[i].i3,
            js8tx_tone_vec[i].submode, tones);

        check_int("tone", i, "rc", rc, 0);
        if (rc == 0)
            check_tones(i, tones,
                js8tx_tone_vec[i].tones);
    }
    /* The type masks to 3 bits. */
    {
        int a[79], b[79];

        wsjtx_js8tx_encode("Vk64SVAY5600", 3, 0, a);
        wsjtx_js8tx_encode("Vk64SVAY5600", 11, 0, b);
        for (k = 0; k < 79; k++) {
            if (a[k] != b[k]) {
                printf("FAIL i3mask at %d\n", k);
                fails++;
                break;
            }
        }
    }
    for (i = 0; i < 8; i++) {
        int tones[79];

        check_int("badsub", i, "rc",
            wsjtx_js8tx_encode("Vk64SVAY5600", 0,
                bad_subs[i], tones),
            -1);
        check_int("badsub", i, "nsamples",
            wsjtx_js8tx_nsamples(bad_subs[i]), 0);
    }
    for (i = 0; i < 9; i++) {
        char frame[13];
        int tones[79];

        memcpy(frame, "Vk64SVAY5600", 12);
        frame[12] = 0;
        frame[0] = bad_chars[i];
        check_int("badchar", i, "rc",
            wsjtx_js8tx_encode(frame, 0, 0, tones), -1);
    }
    {
        int16_t tiny[16];
        int tones[79];

        wsjtx_js8tx_encode("Vk64SVAY5600", 0, 0, tones);
        check_int("cap", 0, "rc",
            wsjtx_js8tx_modulate(0, tones, 1500.0, tiny,
                16),
            -1);
        check_int("cap", 0, "badsub",
            wsjtx_js8tx_modulate(3, tones, 1500.0, tiny,
                16),
            -1);
    }
    {
        static const int subs[] = { 0, 1, 2, 4, 8 };

        for (i = 0; i < 5; i++) {
            int v;

            for (v = 0; v < js8tx_tone_n; v++) {
                if (js8tx_tone_vec[v].submode == subs[i]) {
                    one_wave(subs[i],
                        js8tx_tone_vec[v].tones);
                    break;
                }
            }
        }
    }
    if (fails == 0)
        printf("js8tx: all ok\n");
    return fails != 0;
}
