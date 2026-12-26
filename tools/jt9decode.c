/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wav.h"
#include <wsjtx/jt9slot.h>
#include <wsjtx/resample.h>

static void print_cb(void *ctx, float sync, int snr, float dt,
    float freq, int drift, const char decoded[23])
{
    (void)ctx;
    printf("%6.2f %4d %+7.3f %8.2f %4d %.22s\n", sync, snr,
        dt, freq, drift, decoded);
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
    float *samples = NULL;
    int16_t *id2 = NULL;
    wsjtx_jt9slot_t *slot = NULL;
    wsjtx_resample_t *rs = NULL;
    wav_info_t info;
    int nfa = 200, nfb = 4000, nfqso = 1500, ntol = 20;
    int ndepth = 1, nsubmode = 0, npts, i, rc = 1;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-f") == 0 && i + 1 < argc) {
            if (parse_range(argv[++i], &nfa, &nfb) != 0) {
                fprintf(stderr, "jt9decode: bad range '%s'\n",
                    argv[i]);
                return 1;
            }
        } else if (strcmp(argv[i], "-q") == 0 && i + 1 < argc) {
            nfqso = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-t") == 0 && i + 1 < argc) {
            ntol = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-d") == 0 && i + 1 < argc) {
            ndepth = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-b") == 0 && i + 1 < argc) {
            nsubmode = atoi(argv[++i]);
        } else if (argv[i][0] != '-' && path == NULL) {
            path = argv[i];
        } else {
            fprintf(stderr,
                "usage: jt9decode [-f lo,hi] [-q nfqso] "
                "[-t ntol] [-d depth] [-b submode] <file.wav>\n");
            return 1;
        }
    }
    if (path == NULL) {
        fprintf(stderr,
            "usage: jt9decode [-f lo,hi] [-q nfqso] "
            "[-t ntol] [-d depth] [-b submode] <file.wav>\n");
        return 1;
    }
    if (ndepth < 1 || ndepth > 3 || ntol < 1 || nfqso < 1 ||
        nsubmode < 0 || nsubmode > 3) {
        fprintf(stderr, "jt9decode: bad options\n");
        return 1;
    }
    if (wav_read_mono(path, &samples, &info) != 0) {
        fprintf(stderr, "jt9decode: %s: %s\n", path,
            wav_last_error());
        return 1;
    }
    if (info.rate != 12000) {
        float *rsout;
        int maxout, nout;

        rs = wsjtx_resample_alloc(info.rate, 12000);
        if (rs == NULL) {
            fprintf(stderr, "jt9decode: out of memory\n");
            goto done;
        }
        maxout = wsjtx_resample_max_out(rs, info.samples);
        rsout = (float *)malloc((size_t)maxout * sizeof(float));
        if (rsout == NULL) {
            fprintf(stderr, "jt9decode: out of memory\n");
            goto done;
        }
        nout = wsjtx_resample_process(rs, samples, info.samples,
            rsout, maxout);
        free(samples);
        if (nout < 0) {
            fprintf(stderr, "jt9decode: resample failed\n");
            free(rsout);
            goto done;
        }
        samples = rsout;
        info.samples = nout;
        info.rate = 12000;
    }
    npts = info.samples;
    id2 = (int16_t *)malloc((size_t)npts * sizeof(int16_t));
    slot = wsjtx_jt9slot_alloc();
    if ((npts > 0 && id2 == NULL) || slot == NULL) {
        fprintf(stderr, "jt9decode: out of memory\n");
        goto done;
    }
    for (i = 0; i < npts; i++)
        id2[i] = (int16_t)(samples[i] * 32768.0f);
    {
        wsjtx_jt9slot_opts_t opts;

        memset(&opts, 0, sizeof(opts));
        opts.nfqso = nfqso;
        opts.ntol = ntol;
        opts.nfa = nfa;
        opts.nfsplit = 2700;
        opts.nfb = nfb;
        opts.ndepth = ndepth;
        opts.nmode = 9;
        opts.nagain = 0;
        opts.nsubmode = nsubmode;
        if (wsjtx_jt9slot_decode(slot, id2, npts, &opts,
            print_cb, NULL) != 0) {
            fprintf(stderr,
                "jt9decode: decode failed (need %d samples)\n",
                8 * WSJTX_JT9SLOT_NPTS8);
            goto done;
        }
    }
    rc = 0;
done:
    wsjtx_jt9slot_free(slot);
    wsjtx_resample_free(rs);
    free(id2);
    free(samples);
    return rc;
}
