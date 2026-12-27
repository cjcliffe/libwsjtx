/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wav.h"
#include <wsjtx/jt4decode.h>
#include <wsjtx/jt4slot.h>
#include <wsjtx/resample.h>

static void print_cb(void *ctx, int snr, float dt, int freq,
    int have_sync, char sync, int is_deep,
    const char decoded[23], float qual, int ich,
    int is_average, int ave)
{
    (void)ctx;
    printf("%4d %+8.3f %6d %c %c %d %.22s %8.2f %3d %d %d\n",
        snr, dt, freq, have_sync ? 'S' : '-', sync, is_deep,
        decoded, qual, ich, is_average, ave);
}

static void print_avg(void *ctx, int used, int utc, float sync,
    float dt, int freq, int flip)
{
    (void)ctx;
    printf("avg %c %d %7.2f %+8.3f %6d %c\n", used ? '$' : '.',
        utc, sync, dt, freq, flip ? '#' : '*');
}

static int load_call3(const char *path, const char **call3,
    int maxcalls)
{
    static char buf[WSJTX_JT4DECODE_MAXCALLS][81];
    char line[256];
    FILE *f;
    int n = 0;

    f = fopen(path, "r");
    if (f == NULL) {
        fprintf(stderr, "jt4decode: %s: cannot open\n",
            path);
        return -1;
    }
    while (n < maxcalls &&
        fgets(line, sizeof(line), f) != NULL) {
        size_t len = strlen(line);
        int c;

        if (len > 0 && line[len - 1] != '\n' && !feof(f)) {
            do {
                c = fgetc(f);
            } while (c != '\n' && c != EOF);
        }
        while (len > 0 && (line[len - 1] == '\n' ||
            line[len - 1] == '\r'))
            line[--len] = '\0';
        if (line[0] == '\0')
            break;
        memcpy(buf[n], line, len < 80 ? len : 80);
        buf[n][len < 80 ? len : 80] = '\0';
        call3[n] = buf[n];
        n++;
    }
    fclose(f);
    return n;
}

static void usage(void)
{
    fprintf(stderr,
        "usage: jt4decode [-q nfqso] [-t ntol] [-d depth] "
        "[-b submode] [-s minsync] [-w minw] [-u nutc] "
        "[-c] [-m mycall] [-h hiscall] [-g hisgrid] "
        "[-C call3file] <file.wav>\n");
}

int main(int argc, char **argv)
{
    const char *path = NULL;
    const char *call3path = NULL;
    const char *call3[WSJTX_JT4DECODE_MAXCALLS];
    float *samples = NULL;
    int16_t *id2 = NULL;
    wsjtx_jt4slot_t *slot = NULL;
    wsjtx_resample_t *rs = NULL;
    wav_info_t info;
    int nfqso = 1500, ntol = 100, ndepth = 1, nsubmode = 0;
    int minsync = 1, minw = 0, nutc = 0, clearave = 0;
    const char *mycall = NULL, *hiscall = NULL;
    const char *hisgrid = NULL;
    int ncall3 = 0, npts, i, rc = 1;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-q") == 0 && i + 1 < argc) {
            nfqso = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-t") == 0 &&
            i + 1 < argc) {
            ntol = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-d") == 0 &&
            i + 1 < argc) {
            ndepth = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-b") == 0 &&
            i + 1 < argc) {
            nsubmode = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-s") == 0 &&
            i + 1 < argc) {
            minsync = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-w") == 0 &&
            i + 1 < argc) {
            minw = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-u") == 0 &&
            i + 1 < argc) {
            nutc = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-c") == 0) {
            clearave = 1;
        } else if (strcmp(argv[i], "-m") == 0 &&
            i + 1 < argc) {
            mycall = argv[++i];
        } else if (strcmp(argv[i], "-h") == 0 &&
            i + 1 < argc) {
            hiscall = argv[++i];
        } else if (strcmp(argv[i], "-g") == 0 &&
            i + 1 < argc) {
            hisgrid = argv[++i];
        } else if (strcmp(argv[i], "-C") == 0 &&
            i + 1 < argc) {
            call3path = argv[++i];
        } else if (argv[i][0] != '-' && path == NULL) {
            path = argv[i];
        } else {
            usage();
            return 1;
        }
    }
    if (path == NULL) {
        usage();
        return 1;
    }
    if (ndepth < 0 || ntol < 0 || nfqso < 0 ||
        nsubmode < 0 || nsubmode > 6 || minw < 0 ||
        minw > 6) {
        fprintf(stderr, "jt4decode: bad options\n");
        return 1;
    }
    if (call3path != NULL) {
        ncall3 = load_call3(call3path, call3,
            WSJTX_JT4DECODE_MAXCALLS);
        if (ncall3 < 0)
            return 1;
    }
    if (wav_read_mono(path, &samples, &info) != 0) {
        fprintf(stderr, "jt4decode: %s: %s\n", path,
            wav_last_error());
        return 1;
    }
    if (info.rate != 12000) {
        float *rsout;
        int maxout, nout;

        rs = wsjtx_resample_alloc(info.rate, 12000);
        if (rs == NULL) {
            fprintf(stderr, "jt4decode: out of memory\n");
            goto done;
        }
        maxout = wsjtx_resample_max_out(rs, info.samples);
        rsout = (float *)malloc((size_t)maxout *
            sizeof(float));
        if (rsout == NULL) {
            fprintf(stderr, "jt4decode: out of memory\n");
            goto done;
        }
        nout = wsjtx_resample_process(rs, samples,
            info.samples, rsout, maxout);
        free(samples);
        if (nout < 0) {
            fprintf(stderr, "jt4decode: resample failed\n");
            free(rsout);
            goto done;
        }
        samples = rsout;
        info.samples = nout;
        info.rate = 12000;
    }
    npts = info.samples;
    if (npts > WSJTX_JT4SLOT_MAXPTS)
        npts = WSJTX_JT4SLOT_MAXPTS;
    id2 = (int16_t *)malloc((size_t)npts * sizeof(int16_t));
    slot = wsjtx_jt4slot_alloc();
    if ((npts > 0 && id2 == NULL) || slot == NULL) {
        fprintf(stderr, "jt4decode: out of memory\n");
        goto done;
    }
    for (i = 0; i < npts; i++)
        id2[i] = (int16_t)(samples[i] * 32768.0f);
    {
        wsjtx_jt4slot_opts_t opts;

        memset(&opts, 0, sizeof(opts));
        opts.nfqso = nfqso;
        opts.ntol = ntol;
        opts.minsync = minsync;
        opts.minw = minw;
        opts.ndepth = ndepth;
        opts.nsubmode = nsubmode;
        opts.nutc = nutc;
        opts.clearave = clearave;
        opts.mycall = mycall;
        opts.hiscall = hiscall;
        opts.hisgrid = hisgrid;
        if (ncall3 > 0) {
            opts.call3 = call3;
            opts.ncall3 = ncall3;
        }
        if (wsjtx_jt4slot_decode(slot, id2, npts, &opts,
            print_cb, NULL, print_avg, NULL) != 0) {
            fprintf(stderr,
                "jt4decode: decode failed (need %d samples)\n",
                WSJTX_JT4SLOT_MINPTS);
            goto done;
        }
    }
    rc = 0;
done:
    wsjtx_jt4slot_free(slot);
    wsjtx_resample_free(rs);
    free(id2);
    free(samples);
    return rc;
}
