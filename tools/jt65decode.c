/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wav.h"
#include <wsjtx/jt65slot.h>
#include <wsjtx/resample.h>

static void print_cb(void *ctx, float sync, int snr, float dt, int freq,
    int drift, int nflip, float width, const char *decoded, int ft,
    int qual, int nsmo, int nsum, int minsync)
{
    (void)ctx;
    (void)width;
    (void)nsum;
    (void)minsync;
    printf("%6.2f %4d %+7.3f %5d %4d %2d %.22s %3d %4d %2d\n", sync,
        snr, dt, freq, drift, nflip, decoded, ft, qual, nsmo);
}

static int parse_range(const char *s, int *lo, int *hi)
{
    char *comma = strchr(s, ',');

    if (comma == NULL)
        return -1;
    *lo = atoi(s);
    *hi = atoi(comma + 1);
    return *lo > 0 && *hi > *lo ? 0 : -1;
}

int main(int argc, char **argv)
{
    const char *path = NULL;
    float *samples = NULL, *dd = NULL;
    wsjtx_jt65slot_t *slot = NULL;
    wsjtx_resample_t *rs = NULL;
    wav_info_t info;
    int nf1 = 200, nf2 = 4000, minsync = 1, ntrials = 1000;
    int naggressive = 10, mode65 = 1, npass = 1, npts, i, rc = 1;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-f") == 0 && i + 1 < argc) {
            if (parse_range(argv[++i], &nf1, &nf2) != 0) {
                fprintf(stderr, "jt65decode: bad range '%s'\n", argv[i]);
                return 1;
            }
        } else if (strcmp(argv[i], "-m") == 0 && i + 1 < argc) {
            minsync = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-t") == 0 && i + 1 < argc) {
            ntrials = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-a") == 0 && i + 1 < argc) {
            naggressive = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-p") == 0 && i + 1 < argc) {
            npass = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-M") == 0 && i + 1 < argc) {
            i++;
            if (strcmp(argv[i], "1") == 0 || strcmp(argv[i], "A") == 0 ||
                strcmp(argv[i], "a") == 0)
                mode65 = 1;
            else if (strcmp(argv[i], "2") == 0 ||
                strcmp(argv[i], "B") == 0 || strcmp(argv[i], "b") == 0)
                mode65 = 2;
            else if (strcmp(argv[i], "4") == 0 ||
                strcmp(argv[i], "C") == 0 || strcmp(argv[i], "c") == 0)
                mode65 = 4;
            else {
                fprintf(stderr, "jt65decode: bad mode '%s'\n", argv[i]);
                return 1;
            }
        } else if (argv[i][0] != '-' && path == NULL) {
            path = argv[i];
        } else {
            fprintf(stderr,
                "usage: jt65decode [-f lo,hi] [-m minsync] "
                "[-t ntrials] [-a naggressive] [-M mode] [-p passes] "
                "<file.wav>\n");
            return 1;
        }
    }
    if (path == NULL) {
        fprintf(stderr,
            "usage: jt65decode [-f lo,hi] [-m minsync] "
            "[-t ntrials] [-a naggressive] [-M mode] [-p passes] "
            "<file.wav>\n");
        return 1;
    }
    if (ntrials < 1 || naggressive < 0 || naggressive > 11 ||
        npass < 1 || npass > 4) {
        fprintf(stderr, "jt65decode: bad trial counts\n");
        return 1;
    }
    if (wav_read_mono(path, &samples, &info) != 0) {
        fprintf(stderr, "jt65decode: %s: %s\n", path, wav_last_error());
        return 1;
    }
    if (info.rate != 12000) {
        float *rsout;
        int maxout, nout;

        rs = wsjtx_resample_alloc(info.rate, 12000);
        if (rs == NULL) {
            fprintf(stderr, "jt65decode: out of memory\n");
            goto done;
        }
        maxout = wsjtx_resample_max_out(rs, info.samples);
        rsout = (float *)malloc((size_t)maxout * sizeof(float));
        if (rsout == NULL) {
            fprintf(stderr, "jt65decode: out of memory\n");
            goto done;
        }
        nout = wsjtx_resample_process(rs, samples, info.samples,
            rsout, maxout);
        free(samples);
        if (nout < 0) {
            fprintf(stderr, "jt65decode: resample failed\n");
            free(rsout);
            goto done;
        }
        samples = rsout;
        info.samples = nout;
        info.rate = 12000;
    }
    npts = info.samples;
    if (npts > WSJTX_JT65SLOT_NMAX) {
        fprintf(stderr, "jt65decode: truncating to %d samples\n",
            WSJTX_JT65SLOT_NMAX);
        npts = WSJTX_JT65SLOT_NMAX;
    }
    dd = (float *)malloc((size_t)npts * sizeof(float));
    slot = wsjtx_jt65slot_alloc();
    if ((npts > 0 && dd == NULL) || slot == NULL) {
        fprintf(stderr, "jt65decode: out of memory\n");
        goto done;
    }
    for (i = 0; i < npts; i++)
        dd[i] = samples[i] * 32768.0f;
    {
        wsjtx_jt65slot_opts_t opts;

        memset(&opts, 0, sizeof(opts));
        opts.nf1 = nf1;
        opts.nf2 = nf2;
        opts.minsync = minsync;
        opts.mode65 = mode65;
        opts.ntrials = ntrials;
        opts.naggressive = naggressive;
        opts.npass = npass;
        opts.pass_cb = NULL;
        opts.navg = 0;
        opts.nutc = 0;
        opts.ntol = 600;
        opts.clearave = 0;
        opts.nfqso = 1500;
        wsjtx_jt65slot_decode(slot, dd, npts, &opts, print_cb, NULL);
    }
    rc = 0;
done:
    wsjtx_jt65slot_free(slot);
    wsjtx_resample_free(rs);
    free(dd);
    free(samples);
    return rc;
}
