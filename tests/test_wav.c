/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wav.h"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

static void put16(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)(v & 0xFFu);
    p[1] = (unsigned char)((v >> 8) & 0xFFu);
}

static void put32(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)(v & 0xFFu);
    p[1] = (unsigned char)((v >> 8) & 0xFFu);
    p[2] = (unsigned char)((v >> 16) & 0xFFu);
    p[3] = (unsigned char)((v >> 24) & 0xFFu);
}

/* Minimal WAV writer for formats the helper must read but never writes. */
static int craft(const char *path, int fmt_tag, int channels, int bits,
    const double *ch0, const double *ch1, int frames, int junk,
    int extensible, int sub_tag)
{
    FILE *f;
    unsigned char buf[64];
    unsigned fmt_len = extensible ? 40u : 16u;
    unsigned data_len = (unsigned)frames * (unsigned)channels *
        (unsigned)bits / 8u;
    unsigned riff_len = 4u + (junk ? 12u : 0u) + 8u + fmt_len + 8u + data_len;
    int i, ch;

    f = fopen(path, "wb");
    if (f == NULL)
        return -1;
    memcpy(buf, "RIFF", 4);
    put32(buf + 4, riff_len);
    memcpy(buf + 8, "WAVE", 4);
    if (fwrite(buf, 1, 12, f) != 12) {
        fclose(f);
        return -1;
    }
    if (junk) {
        /* Odd-sized unknown chunk exercises padding. */
        memcpy(buf, "JUNK", 4);
        put32(buf + 4, 3);
        buf[8] = 'a';
        buf[9] = 'b';
        buf[10] = 'c';
        buf[11] = 0;
        if (fwrite(buf, 1, 12, f) != 12) {
            fclose(f);
            return -1;
        }
    }
    memcpy(buf, "fmt ", 4);
    put32(buf + 4, fmt_len);
    put16(buf + 8, (unsigned)fmt_tag);
    put16(buf + 10, (unsigned)channels);
    put32(buf + 12, 12000);
    put32(buf + 16, (unsigned long)12000 * (unsigned)channels *
        (unsigned)bits / 8u);
    put16(buf + 20, (unsigned)channels * (unsigned)bits / 8u);
    put16(buf + 22, (unsigned)bits);
    if (extensible) {
        put16(buf + 24, 22);
        put16(buf + 26, (unsigned)bits);
        put32(buf + 28, 0);
        put16(buf + 32, (unsigned)sub_tag);
        memset(buf + 34, 0, 14);
    }
    if (fwrite(buf, 1, 8u + fmt_len, f) != 8u + fmt_len) {
        fclose(f);
        return -1;
    }
    memcpy(buf, "data", 4);
    put32(buf + 4, data_len);
    if (fwrite(buf, 1, 8, f) != 8) {
        fclose(f);
        return -1;
    }
    for (i = 0; i < frames; i++) {
        for (ch = 0; ch < channels; ch++) {
            double v = ch == 0 ? ch0[i] : ch1[i];

            if (fmt_tag == 3 && bits == 32) {
                float w = (float)v;
                unsigned u;

                memcpy(&u, &w, 4);
                put32(buf, u);
                if (fwrite(buf, 1, 4, f) != 4) {
                    fclose(f);
                    return -1;
                }
            } else if (bits == 8) {
                int s = (int)(v * 128.0 + 128.0 + 0.5);

                if (s < 0)
                    s = 0;
                if (s > 255)
                    s = 255;
                buf[0] = (unsigned char)s;
                if (fwrite(buf, 1, 1, f) != 1) {
                    fclose(f);
                    return -1;
                }
            } else if (bits == 16) {
                int s = (int)(v * 32768.0 + (v >= 0.0 ? 0.5 : -0.5));
                unsigned u;

                if (s < -32768)
                    s = -32768;
                if (s > 32767)
                    s = 32767;
                u = s < 0 ? (unsigned)(s + 65536) : (unsigned)s;
                put16(buf, u);
                if (fwrite(buf, 1, 2, f) != 2) {
                    fclose(f);
                    return -1;
                }
            } else if (bits == 24) {
                int s = (int)(v * 8388608.0 + (v >= 0.0 ? 0.5 : -0.5));
                unsigned u;

                if (s < -8388608)
                    s = -8388608;
                if (s > 8388607)
                    s = 8388607;
                u = s < 0 ? (unsigned)(s + 16777216) : (unsigned)s;
                buf[0] = (unsigned char)(u & 0xFFu);
                buf[1] = (unsigned char)((u >> 8) & 0xFFu);
                buf[2] = (unsigned char)((u >> 16) & 0xFFu);
                if (fwrite(buf, 1, 3, f) != 3) {
                    fclose(f);
                    return -1;
                }
            } else if (bits == 32) {
                double d = v * 2147483648.0 + (v >= 0.0 ? 0.5 : -0.5);
                unsigned long u;

                if (d < -2147483648.0)
                    d = -2147483648.0;
                if (d > 2147483647.0)
                    d = 2147483647.0;
                u = d < 0.0 ? (unsigned long)(d + 4294967296.0) :
                    (unsigned long)d;
                put32(buf, u);
                if (fwrite(buf, 1, 4, f) != 4) {
                    fclose(f);
                    return -1;
                }
            } else {
                memset(buf, 0, 8);
                if (fwrite(buf, 1, (size_t)bits / 8u, f) !=
                    (size_t)bits / 8u) {
                    fclose(f);
                    return -1;
                }
            }
        }
    }
    if (fclose(f) != 0)
        return -1;
    return 0;
}

static int read_all(const char *path, float **samples, wav_info_t *info)
{
    int rc = wav_read_mono(path, samples, info);

    if (rc != 0)
        printf("  reader said: %s\n", wav_last_error());
    return rc;
}

int main(void)
{
    /* Exact binary fractions, so every depth round-trips bit for bit. */
    static const double vals[8] =
        { 0.5, -0.25, 0.0, -1.0, 0.125, -0.875, 0.0625, -0.5 };
    static const double half[8] =
        { 0.25, -0.125, 0.0, -0.5, 0.0625, -0.4375, 0.03125, -0.25 };
    static const double edge[4] =
        { 0.999969482421875, -1.0, 1.0, -1.000030518509476 };
    static const double edge_want[4] =
        { 0.999969482421875, -1.0, 0.999969482421875, -1.0 };
    float *samples = NULL, *tone = NULL;
    wav_info_t info;
    int i, rc;
    float worst;

    tone = (float *)malloc(12000 * sizeof(*tone));
    if (tone == NULL) {
        printf("FAIL setup: out of memory\n");
        return 1;
    }
    /* 0.9 keeps peaks off the asymmetric rails (+32767/-32768). */
    for (i = 0; i < 12000; i++)
        tone[i] = 0.9f * cosf(2.0f * 3.141592653589793f * 1000.0f * (float)i /
            12000.0f);
    check("rt-write", wav_write_mono16("test_wav_rt.wav", tone, 12000, 12000) == 0);
    rc = read_all("test_wav_rt.wav", &samples, &info);
    check("rt-read", rc == 0);
    check("rt-info", rc == 0 && info.rate == 12000 && info.channels == 1 &&
        info.bits == 16 && info.samples == 12000);
    worst = 0.0f;
    if (rc == 0) {
        for (i = 0; i < 12000; i++) {
            float d = fabsf(samples[i] - tone[i]);

            if (d > worst)
                worst = d;
        }
    }
    /* 16-bit quantization bounds the error at half an LSB. */
    check("rt-level", rc == 0 && worst < 2e-5f);
    free(samples);
    samples = NULL;

    {
        static const int depths[5] = { 8, 16, 24, 32, 32 };
        static const int fmts[5] = { 1, 1, 1, 1, 3 };
        static const char *names[5] =
            { "pcm8", "pcm16", "pcm24", "pcm32", "float32" };

        for (i = 0; i < 5; i++) {
            char name[32];
            int k, same;

            snprintf(name, sizeof(name), "test_wav_%s.wav", names[i]);
            check(name, craft(name, fmts[i], 1, depths[i], vals, NULL, 8, 1,
                0, 0) == 0);
            rc = read_all(name, &samples, &info);
            snprintf(name, sizeof(name), "%s-read", names[i]);
            check(name, rc == 0 && info.samples == 8 && info.bits == depths[i]);
            same = rc == 0;
            if (rc == 0) {
                for (k = 0; k < 8; k++) {
                    /* 32-bit ints exceed float precision; the rest is exact. */
                    float tol = depths[i] == 32 && fmts[i] == 1 ? 1e-6f : 0.0f;

                    if (fabsf(samples[k] - (float)vals[k]) > tol) {
                        same = 0;
                        break;
                    }
                }
            }
            snprintf(name, sizeof(name), "%s-exact", names[i]);
            check(name, same);
            free(samples);
            samples = NULL;
        }
    }

    check("stereo-craft", craft("test_wav_st.wav", 1, 2, 16, vals, half, 8, 1,
        0, 0) == 0);
    rc = read_all("test_wav_st.wav", &samples, &info);
    check("stereo-read", rc == 0 && info.channels == 2 && info.samples == 8);
    if (rc == 0) {
        for (i = 0; i < 8; i++) {
            float want = (float)((vals[i] + half[i]) / 2.0);

            if (fabsf(samples[i] - want) > 1e-9f)
                break;
        }
    }
    check("stereo-mix", rc == 0 && i == 8);
    free(samples);
    samples = NULL;

    check("edge-craft", craft("test_wav_edge.wav", 1, 1, 16, edge, NULL, 4, 0,
        0, 0) == 0);
    rc = read_all("test_wav_edge.wav", &samples, &info);
    if (rc == 0) {
        for (i = 0; i < 4; i++) {
            if (samples[i] != (float)edge_want[i])
                break;
        }
    }
    /* Full scale and saturation clamp to the 16-bit rails. */
    check("edge-rails", rc == 0 && i == 4);
    free(samples);
    samples = NULL;

    check("ext-craft", craft("test_wav_ext.wav", 0xFFFE, 1, 16, vals, NULL, 8,
        0, 1, 1) == 0);
    rc = read_all("test_wav_ext.wav", &samples, &info);
    if (rc == 0) {
        for (i = 0; i < 8; i++) {
            if (samples[i] != (float)vals[i])
                break;
        }
    }
    check("ext-read", rc == 0 && i == 8);
    free(samples);
    samples = NULL;

    check("extbad-craft", craft("test_wav_extbad.wav", 0xFFFE, 1, 16, vals,
        NULL, 8, 0, 1, 6) == 0);
    check("extbad-reject", wav_read_mono("test_wav_extbad.wav", &samples,
        &info) == -1);
    check("alaw-craft", craft("test_wav_alaw.wav", 6, 1, 16, vals, NULL, 8, 0,
        0, 0) == 0);
    check("alaw-reject", wav_read_mono("test_wav_alaw.wav", &samples,
        &info) == -1);
    check("f64-craft", craft("test_wav_f64.wav", 3, 1, 64, vals, NULL, 8, 0,
        0, 0) == 0);
    check("f64-reject", wav_read_mono("test_wav_f64.wav", &samples,
        &info) == -1);

    {
        FILE *f = fopen("test_wav_bad.wav", "wb");
        static const unsigned char tiny[12] =
            { 'R', 'I', 'F', 'F', 4, 0, 0, 0, 'W', 'A', 'V', 'E' };

        if (f != NULL) {
            fwrite("hello world, not a wav file", 1, 27, f);
            fclose(f);
        }
        check("garbage-reject", wav_read_mono("test_wav_bad.wav", &samples,
            &info) == -1);
        f = fopen("test_wav_tiny.wav", "wb");
        if (f != NULL) {
            fwrite(tiny, 1, sizeof(tiny), f);
            fclose(f);
        }
        check("tiny-reject", wav_read_mono("test_wav_tiny.wav", &samples,
            &info) == -1);
        f = fopen("test_wav_empty.wav", "wb");
        if (f != NULL)
            fclose(f);
        check("empty-reject", wav_read_mono("test_wav_empty.wav", &samples,
            &info) == -1);
        check("missing-reject", wav_read_mono("test_wav_nope.wav", &samples,
            &info) == -1);
        check("null-reject", wav_read_mono(NULL, &samples, &info) == -1);
        check("err-text", wav_last_error()[0] != '\0');
    }

    {
        /* A fmt chunk under 16 bytes carries no valid format. */
        static const unsigned char short_fmt[40] = {
            'R', 'I', 'F', 'F', 32, 0, 0, 0, 'W', 'A', 'V', 'E',
            'f', 'm', 't', ' ', 8, 0, 0, 0, 1, 0, 1, 0,
            0, 0, 0, 0, 'd', 'a', 't', 'a', 0, 0, 0, 0
        };
        FILE *f = fopen("test_wav_short.wav", "wb");

        if (f != NULL) {
            fwrite(short_fmt, 1, sizeof(short_fmt), f);
            fclose(f);
        }
        check("shortfmt-reject", wav_read_mono("test_wav_short.wav", &samples,
            &info) == -1);
    }

    {
        /* Shrink a valid data chunk by one byte to break alignment. */
        FILE *f;
        long len;
        unsigned char *raw;

        check("skew-craft", craft("test_wav_skew.wav", 1, 1, 16, vals, NULL,
            8, 0, 0, 0) == 0);
        f = fopen("test_wav_skew.wav", "rb");
        if (f == NULL) {
            len = -1;
            raw = NULL;
        } else {
            fseek(f, 0, SEEK_END);
            len = ftell(f);
            fseek(f, 0, SEEK_SET);
            raw = len > 0 ? (unsigned char *)malloc((size_t)len) : NULL;
            if (raw == NULL || fread(raw, 1, (size_t)len, f) != (size_t)len)
                len = -1;
            fclose(f);
        }
        if (len > 0) {
            /* data size sits right after "data" at offset 40. */
            raw[40] = 15;
            raw[41] = 0;
            raw[42] = 0;
            raw[43] = 0;
            f = fopen("test_wav_skew.wav", "wb");
            fwrite(raw, 1, (size_t)len, f);
            fclose(f);
        }
        free(raw);
        check("skew-reject", len > 0 &&
            wav_read_mono("test_wav_skew.wav", &samples, &info) == -1);
    }

    check("zero-write", wav_write_mono16("test_wav_zero.wav", NULL, 0, 12000) == 0);
    rc = read_all("test_wav_zero.wav", &samples, &info);
    check("zero-read", rc == 0 && info.samples == 0 && samples == NULL);
    free(samples);

    check("write-null", wav_write_mono16(NULL, tone, 10, 12000) == -1);
    check("write-negrate", wav_write_mono16("test_wav_x.wav", tone, 10, 0) == -1);
    check("write-negcount", wav_write_mono16("test_wav_x.wav", tone, -1, 12000) == -1);

    free(tone);
    if (fails == 0)
        printf("wav: all checks passed\n");
    return fails != 0;
}
