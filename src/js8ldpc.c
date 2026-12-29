/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <wsjtx/js8ldpc.h>
#include <wsjtx/q65sync.h>

/* LDPC(174,87) decoders ported from js8call v2.3.1
 * lib/ft8/bpdecode174.f90 and lib/ft8/osd174.f90,
 * with file-static copies of the mrbencode,
 * nextpat, boxit, and fetchit helpers. */

static const int js8ldpc_colorder[174] = {
    0, 1, 2, 3, 30, 4, 5, 6, 7, 8, 9, 10, 11, 32, 12, 40, 13, 14, 15, 16,
    17, 18, 37, 45, 29, 19, 20, 21, 41, 22, 42, 31, 33, 34, 44, 35, 47, 51, 50, 43,
    36, 52, 63, 46, 25, 55, 27, 24, 23, 53, 39, 49, 59, 38, 48, 61, 60, 57, 28, 62,
    56, 58, 65, 66, 26, 70, 64, 69, 68, 67, 74, 71, 54, 76, 72, 75, 78, 77, 80, 79,
    73, 83, 84, 81, 82, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97, 98, 99,
    100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 118, 119,
    120, 121, 122, 123, 124, 125, 126, 127, 128, 129, 130, 131, 132, 133, 134, 135, 136, 137, 138, 139,
    140, 141, 142, 143, 144, 145, 146, 147, 148, 149, 150, 151, 152, 153, 154, 155, 156, 157, 158, 159,
    160, 161, 162, 163, 164, 165, 166, 167, 168, 169, 170, 171, 172, 173,
};
static const int js8ldpc_mn[174][3] = {
    { 1, 25, 69 },
    { 2, 5, 73 },
    { 3, 32, 68 },
    { 4, 51, 61 },
    { 6, 63, 70 },
    { 7, 33, 79 },
    { 8, 50, 86 },
    { 9, 37, 43 },
    { 10, 41, 65 },
    { 11, 14, 64 },
    { 12, 75, 77 },
    { 13, 23, 81 },
    { 15, 16, 82 },
    { 17, 56, 66 },
    { 18, 53, 60 },
    { 19, 31, 52 },
    { 20, 67, 84 },
    { 21, 29, 72 },
    { 22, 24, 44 },
    { 26, 35, 76 },
    { 27, 36, 38 },
    { 28, 40, 42 },
    { 30, 54, 55 },
    { 34, 49, 87 },
    { 39, 57, 58 },
    { 45, 74, 83 },
    { 46, 62, 80 },
    { 47, 48, 85 },
    { 59, 71, 78 },
    { 1, 50, 53 },
    { 2, 47, 84 },
    { 3, 25, 79 },
    { 4, 6, 14 },
    { 5, 7, 80 },
    { 8, 34, 55 },
    { 9, 36, 69 },
    { 10, 43, 83 },
    { 11, 23, 74 },
    { 12, 17, 44 },
    { 13, 57, 76 },
    { 15, 27, 56 },
    { 16, 28, 29 },
    { 18, 19, 59 },
    { 20, 40, 63 },
    { 21, 35, 52 },
    { 22, 54, 64 },
    { 24, 62, 78 },
    { 26, 32, 77 },
    { 30, 72, 85 },
    { 31, 65, 87 },
    { 33, 39, 51 },
    { 37, 48, 75 },
    { 38, 70, 71 },
    { 41, 42, 68 },
    { 45, 67, 86 },
    { 46, 81, 82 },
    { 49, 66, 73 },
    { 58, 60, 66 },
    { 61, 65, 85 },
    { 1, 14, 21 },
    { 2, 13, 59 },
    { 3, 67, 82 },
    { 4, 32, 73 },
    { 5, 36, 54 },
    { 6, 43, 46 },
    { 7, 28, 75 },
    { 8, 33, 71 },
    { 9, 49, 76 },
    { 10, 58, 64 },
    { 11, 48, 68 },
    { 12, 19, 45 },
    { 15, 50, 61 },
    { 16, 22, 26 },
    { 17, 72, 80 },
    { 18, 40, 55 },
    { 20, 35, 51 },
    { 23, 25, 34 },
    { 24, 63, 87 },
    { 27, 39, 74 },
    { 29, 78, 83 },
    { 30, 70, 77 },
    { 31, 69, 84 },
    { 22, 37, 86 },
    { 38, 41, 81 },
    { 42, 44, 57 },
    { 47, 53, 62 },
    { 52, 56, 79 },
    { 60, 75, 81 },
    { 1, 39, 77 },
    { 2, 16, 41 },
    { 3, 31, 54 },
    { 4, 36, 78 },
    { 5, 45, 65 },
    { 6, 57, 85 },
    { 7, 14, 49 },
    { 8, 21, 46 },
    { 9, 15, 72 },
    { 10, 20, 62 },
    { 11, 17, 71 },
    { 12, 34, 47 },
    { 13, 68, 86 },
    { 18, 23, 43 },
    { 19, 64, 73 },
    { 24, 48, 79 },
    { 25, 70, 83 },
    { 26, 80, 87 },
    { 27, 32, 40 },
    { 28, 56, 69 },
    { 29, 63, 66 },
    { 30, 42, 50 },
    { 33, 37, 82 },
    { 35, 60, 74 },
    { 38, 55, 84 },
    { 44, 52, 61 },
    { 51, 53, 72 },
    { 58, 59, 67 },
    { 47, 56, 76 },
    { 1, 19, 37 },
    { 2, 61, 75 },
    { 3, 8, 66 },
    { 4, 60, 84 },
    { 5, 34, 39 },
    { 6, 26, 53 },
    { 7, 32, 57 },
    { 9, 52, 67 },
    { 10, 12, 15 },
    { 11, 51, 69 },
    { 13, 14, 65 },
    { 16, 31, 43 },
    { 17, 20, 36 },
    { 18, 80, 86 },
    { 21, 48, 59 },
    { 22, 40, 46 },
    { 23, 33, 62 },
    { 24, 30, 74 },
    { 25, 42, 64 },
    { 27, 49, 85 },
    { 28, 38, 73 },
    { 29, 44, 81 },
    { 35, 68, 70 },
    { 41, 63, 76 },
    { 45, 49, 71 },
    { 50, 58, 87 },
    { 48, 54, 83 },
    { 13, 55, 79 },
    { 77, 78, 82 },
    { 1, 2, 24 },
    { 3, 6, 75 },
    { 4, 56, 87 },
    { 5, 44, 53 },
    { 7, 50, 83 },
    { 8, 10, 28 },
    { 9, 55, 62 },
    { 11, 29, 67 },
    { 12, 33, 40 },
    { 14, 16, 20 },
    { 15, 35, 73 },
    { 17, 31, 39 },
    { 18, 36, 57 },
    { 19, 46, 76 },
    { 21, 42, 84 },
    { 22, 34, 59 },
    { 23, 26, 61 },
    { 25, 60, 65 },
    { 27, 64, 80 },
    { 30, 37, 66 },
    { 32, 45, 72 },
    { 38, 51, 86 },
    { 41, 77, 79 },
    { 43, 56, 68 },
    { 47, 74, 82 },
    { 40, 52, 78 },
    { 54, 61, 71 },
    { 46, 58, 69 },
};
static const int js8ldpc_nm[87][7] = {
    { 1, 30, 60, 89, 118, 147, 0 },
    { 2, 31, 61, 90, 119, 147, 0 },
    { 3, 32, 62, 91, 120, 148, 0 },
    { 4, 33, 63, 92, 121, 149, 0 },
    { 2, 34, 64, 93, 122, 150, 0 },
    { 5, 33, 65, 94, 123, 148, 0 },
    { 6, 34, 66, 95, 124, 151, 0 },
    { 7, 35, 67, 96, 120, 152, 0 },
    { 8, 36, 68, 97, 125, 153, 0 },
    { 9, 37, 69, 98, 126, 152, 0 },
    { 10, 38, 70, 99, 127, 154, 0 },
    { 11, 39, 71, 100, 126, 155, 0 },
    { 12, 40, 61, 101, 128, 145, 0 },
    { 10, 33, 60, 95, 128, 156, 0 },
    { 13, 41, 72, 97, 126, 157, 0 },
    { 13, 42, 73, 90, 129, 156, 0 },
    { 14, 39, 74, 99, 130, 158, 0 },
    { 15, 43, 75, 102, 131, 159, 0 },
    { 16, 43, 71, 103, 118, 160, 0 },
    { 17, 44, 76, 98, 130, 156, 0 },
    { 18, 45, 60, 96, 132, 161, 0 },
    { 19, 46, 73, 83, 133, 162, 0 },
    { 12, 38, 77, 102, 134, 163, 0 },
    { 19, 47, 78, 104, 135, 147, 0 },
    { 1, 32, 77, 105, 136, 164, 0 },
    { 20, 48, 73, 106, 123, 163, 0 },
    { 21, 41, 79, 107, 137, 165, 0 },
    { 22, 42, 66, 108, 138, 152, 0 },
    { 18, 42, 80, 109, 139, 154, 0 },
    { 23, 49, 81, 110, 135, 166, 0 },
    { 16, 50, 82, 91, 129, 158, 0 },
    { 3, 48, 63, 107, 124, 167, 0 },
    { 6, 51, 67, 111, 134, 155, 0 },
    { 24, 35, 77, 100, 122, 162, 0 },
    { 20, 45, 76, 112, 140, 157, 0 },
    { 21, 36, 64, 92, 130, 159, 0 },
    { 8, 52, 83, 111, 118, 166, 0 },
    { 21, 53, 84, 113, 138, 168, 0 },
    { 25, 51, 79, 89, 122, 158, 0 },
    { 22, 44, 75, 107, 133, 155, 172 },
    { 9, 54, 84, 90, 141, 169, 0 },
    { 22, 54, 85, 110, 136, 161, 0 },
    { 8, 37, 65, 102, 129, 170, 0 },
    { 19, 39, 85, 114, 139, 150, 0 },
    { 26, 55, 71, 93, 142, 167, 0 },
    { 27, 56, 65, 96, 133, 160, 174 },
    { 28, 31, 86, 100, 117, 171, 0 },
    { 28, 52, 70, 104, 132, 144, 0 },
    { 24, 57, 68, 95, 137, 142, 0 },
    { 7, 30, 72, 110, 143, 151, 0 },
    { 4, 51, 76, 115, 127, 168, 0 },
    { 16, 45, 87, 114, 125, 172, 0 },
    { 15, 30, 86, 115, 123, 150, 0 },
    { 23, 46, 64, 91, 144, 173, 0 },
    { 23, 35, 75, 113, 145, 153, 0 },
    { 14, 41, 87, 108, 117, 149, 170 },
    { 25, 40, 85, 94, 124, 159, 0 },
    { 25, 58, 69, 116, 143, 174, 0 },
    { 29, 43, 61, 116, 132, 162, 0 },
    { 15, 58, 88, 112, 121, 164, 0 },
    { 4, 59, 72, 114, 119, 163, 173 },
    { 27, 47, 86, 98, 134, 153, 0 },
    { 5, 44, 78, 109, 141, 0, 0 },
    { 10, 46, 69, 103, 136, 165, 0 },
    { 9, 50, 59, 93, 128, 164, 0 },
    { 14, 57, 58, 109, 120, 166, 0 },
    { 17, 55, 62, 116, 125, 154, 0 },
    { 3, 54, 70, 101, 140, 170, 0 },
    { 1, 36, 82, 108, 127, 174, 0 },
    { 5, 53, 81, 105, 140, 0, 0 },
    { 29, 53, 67, 99, 142, 173, 0 },
    { 18, 49, 74, 97, 115, 167, 0 },
    { 2, 57, 63, 103, 138, 157, 0 },
    { 26, 38, 79, 112, 135, 171, 0 },
    { 11, 52, 66, 88, 119, 148, 0 },
    { 20, 40, 68, 117, 141, 160, 0 },
    { 11, 48, 81, 89, 146, 169, 0 },
    { 29, 47, 80, 92, 146, 172, 0 },
    { 6, 32, 87, 104, 145, 169, 0 },
    { 27, 34, 74, 106, 131, 165, 0 },
    { 12, 56, 84, 88, 139, 0, 0 },
    { 13, 56, 62, 111, 146, 171, 0 },
    { 26, 37, 80, 105, 144, 151, 0 },
    { 17, 31, 82, 113, 121, 161, 0 },
    { 28, 49, 59, 94, 137, 0, 0 },
    { 7, 55, 83, 101, 131, 168, 0 },
    { 24, 50, 78, 106, 143, 149, 0 },
};
static const int js8ldpc_nrw[87] = {
    6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6,
    6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 7,
    6, 6, 6, 6, 6, 7, 6, 6, 6, 6, 6, 6, 6, 6, 6, 7, 6, 6, 6, 6,
    7, 6, 5, 6, 6, 6, 6, 6, 6, 5, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6,
    5, 6, 6, 6, 5, 6, 6,
};
static const char *const js8ldpc_gen_hex[87] = {
    "23bba830e23b6b6f50982e",
    "1f8e55da218c5df3309052",
    "ca7b3217cd92bd59a5ae20",
    "56f78313537d0f4382964e",
    "29c29dba9c545e267762fe",
    "6be396b5e2e819e373340c",
    "293548a138858328af4210",
    "cb6c6afcdc28bb3f7c6e86",
    "3f2a86f5c5bd225c961150",
    "849dd2d63673481860f62c",
    "56cdaec6e7ae14b43feeee",
    "04ef5cfa3766ba778f45a4",
    "c525ae4bd4f627320a3974",
    "fe37802941d66dde02b99c",
    "41fd9520b2e4abeb2f989c",
    "40907b01280f03c0323946",
    "7fb36c24085a34d8c1dbc4",
    "40fc3e44bb7d2bb2756e44",
    "d38ab0a1d2e52a8ec3bc76",
    "3d0f929ef3949bd84d4734",
    "45d3814f504064f80549ae",
    "f14dbf263825d0bd04b05e",
    "f08a91fb2e1f78290619a8",
    "7a8dec79a51e8ac5388022",
    "ca4186dd44c3121565cf5c",
    "db714f8f64e8ac7af1a76e",
    "8d0274de71e7c1a8055eb0",
    "51f81573dd4049b082de14",
    "d037db825175d851f3af00",
    "d8f937f31822e57c562370",
    "1bf1490607c54032660ede",
    "1616d78018d0b4745ca0f2",
    "a9fa8e50bcb032c85e3304",
    "83f640f1a48a8ebc0443ea",
    "eca9afa0f6b01d92305edc",
    "3776af54ccfbae916afde6",
    "6abb212d9739dfc02580f2",
    "05209a0abb530b9e7e34b0",
    "612f63acc025b6ab476f7c",
    "0af7723161ec223080be86",
    "a8fc906976c35669e79ce0",
    "45b7ab6242b77474d9f11a",
    "b274db8abd3c6f396ea356",
    "9059dfa2bb20ef7ef73ad4",
    "3d188ea477f6fa41317a4e",
    "8d9071b7e7a6a2eed6965e",
    "a377253773ea678367c3f6",
    "ecbd7c73b9cd34c3720c8a",
    "b6537f417e61d1a7085336",
    "6c280d2a0523d9c4bc5946",
    "d36d662a69ae24b74dcbd8",
    "d747bfc5fd65ef70fbd9bc",
    "a9fa2eefa6f8796a355772",
    "cc9da55fe046d0cb3a770c",
    "f6ad4824b87c80ebfce466",
    "cc6de59755420925f90ed2",
    "164cc861bdd803c547f2ac",
    "c0fc3ec4fb7d2bb2756644",
    "0dbd816fba1543f721dc72",
    "a0c0033a52ab6299802fd2",
    "bf4f56e073271f6ab4bf80",
    "57da6d13cb96a7689b2790",
    "81cfc6f18c35b1e1f17114",
    "481a2a0df8a23583f82d6c",
    "1ac4672b549cd6dba79bcc",
    "c87af9a5d5206abca532a8",
    "97d4169cb33e7435718d90",
    "a6573f3dc8b16c9d19f746",
    "2c4142bf42b01e71076acc",
    "081c29a10d468ccdbcecb6",
    "5b0f7742bca86b8012609a",
    "012dee2198eba82b19a1da",
    "f1627701a2d692fd9449e6",
    "35ad3fb0faeb5f1b0c30dc",
    "b1ca4ea2e3d173bad4379c",
    "37d8e0af9258b9e8c5f9b2",
    "cd921fdf59e882683763f6",
    "6114e08483043fd3f38a8a",
    "2e547dd7a05f6597aac516",
    "95e45ecd0135aca9d6e6ae",
    "b33ec97be83ce413f9acc8",
    "c8b5dffc335095dcdcaf2a",
    "3dd01a59d86310743ec752",
    "14cd0f642fc0c5fe3a65ca",
    "3a0a1dfd7eee29c2e827e0",
    "8abdb889efbe39a510a118",
    "3f231f212055371cf3e2a2",
};

/* Piecewise atanh matching platanh. */
static float js8ldpc_platanh(float x)
{
    float z = x < 0.0f ? -x : x;
    int isign = x < 0.0f ? -1 : 1;

    if (z <= 0.664f)
        return x / 0.83f;
    if (z <= 0.9217f)
        return isign * (z - 0.4064f) / 0.322f;
    if (z <= 0.9951f)
        return isign * (z - 0.8378f) / 0.0524f;
    if (z <= 0.9998f)
        return isign * (z - 0.9914f) / 0.0012f;
    return isign * 7.0f;
}

int wsjtx_js8ldpc_bp(const float llr[174], int maxiter,
    int decoded[87], int cw[174], int *nhard)
{
    float tov[3][174];
    float toc[7][87];
    float tanhtoc[7][87];
    float zn[174];
    int codeword[174];
    int cwb[174];
    int iter, i, j, k;
    int ncnt = 0;
    int nclast = 0;

    for (j = 0; j < 87; j++) {
        for (i = 0; i < 7; i++) {
            toc[i][j] = 0.0f;
            tanhtoc[i][j] = 0.0f;
        }
        for (i = 0; i < js8ldpc_nrw[j]; i++)
            toc[i][j] = llr[js8ldpc_nm[j][i] - 1];
    }
    for (i = 0; i < 174; i++) {
        tov[0][i] = 0.0f;
        tov[1][i] = 0.0f;
        tov[2][i] = 0.0f;
    }
    for (i = 0; i < 87; i++)
        decoded[i] = 0;

    for (iter = 0; iter <= maxiter; iter++) {
        int ncheck = 0;
        int nerr;

        for (i = 0; i < 174; i++)
            zn[i] = llr[i] +
                (tov[0][i] + tov[1][i] + tov[2][i]);
        for (i = 0; i < 174; i++) {
            cwb[i] = zn[i] > 0.0f ? 1 : 0;
            cw[i] = cwb[i];
        }
        for (i = 0; i < 87; i++) {
            int s = 0;

            for (k = 0; k < js8ldpc_nrw[i]; k++)
                s += cwb[js8ldpc_nm[i][k] - 1];
            if (s % 2 != 0)
                ncheck++;
        }
        if (ncheck == 0) {
            for (i = 0; i < 174; i++)
                codeword[i] = cwb[js8ldpc_colorder[i]];
            for (i = 0; i < 87; i++)
                decoded[i] = codeword[87 + i];
            nerr = 0;
            for (i = 0; i < 174; i++) {
                if ((2 * cwb[i] - 1) * llr[i] < 0.0f)
                    nerr++;
            }
            *nhard = nerr;
            return iter;
        }
        if (iter > 0) {
            int nd = ncheck - nclast;

            if (nd < 0)
                ncnt = 0;
            else
                ncnt++;
            if (ncnt >= 5 && iter >= 10 && ncheck > 15) {
                *nhard = -1;
                return iter;
            }
        }
        nclast = ncheck;
        for (j = 0; j < 87; j++) {
            for (i = 0; i < js8ldpc_nrw[j]; i++) {
                int ibj = js8ldpc_nm[j][i] - 1;

                toc[i][j] = zn[ibj];
                for (k = 0; k < 3; k++) {
                    if (js8ldpc_mn[ibj][k] - 1 == j)
                        toc[i][j] -= tov[k][ibj];
                }
            }
        }
        for (i = 0; i < 87; i++) {
            for (k = 0; k < 7; k++)
                tanhtoc[k][i] = tanhf(-toc[k][i] / 2.0f);
        }
        for (j = 0; j < 174; j++) {
            for (i = 0; i < 3; i++) {
                int ichk = js8ldpc_mn[j][i] - 1;
                float tmn = 1.0f;

                for (k = 0; k < js8ldpc_nrw[ichk]; k++) {
                    if (js8ldpc_nm[ichk][k] - 1 != j)
                        tmn *= tanhtoc[k][ichk];
                }
                tov[i][j] = 2.0f * js8ldpc_platanh(-tmn);
            }
        }
    }
    *nhard = -1;
    return iter;
}

static void js8ldpc_mrbencode(const int8_t *me,
    int8_t *codeword, int8_t g2[174][87])
{
    int i, r;

    for (r = 0; r < 174; r++)
        codeword[r] = 0;
    for (i = 0; i < 87; i++) {
        if (me[i] == 1) {
            for (r = 0; r < 174; r++)
                codeword[r] = (int8_t)(codeword[r] ^
                    g2[r][i]);
        }
    }
}

static void js8ldpc_nextpat(int8_t *mi, int k, int iorder,
    int *iflag)
{
    int8_t ms[87];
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

struct js8ldpc_boxes {
    int indexes[4001][2];
    int fp[525001];
    int np[4001];
    int lastpat;
    int inext;
};

static void js8ldpc_boxit(struct js8ldpc_boxes *b,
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

static void js8ldpc_fetchit(struct js8ldpc_boxes *b,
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

/* Parse one hex digit the way Z1 editing reads it. */
static int js8ldpc_hexval(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    return c - 'a' + 10;
}

int wsjtx_js8ldpc_osd(const float llr[174], int ndeep,
    int decoded[87], int cw[174], float *dmin)
{
    int8_t gen[87][174];
    int8_t genmrb[87][174];
    int8_t g2[174][87];
    int8_t temp[87], m0[87], me[87], mi[87], misub[87];
    int8_t e2sub[87], e2[87], ui[87], r2pat[87];
    int8_t hdec[174], ce[174], c0[174];
    int8_t cwinner[174];
    int indices[174], nxor[174], indx[174];
    float rx[174], absrx[174];
    int nord = 0, npre1 = 0, npre2 = 0;
    int nt = 0, ntheta = 0, ntau = 0;
    int nhardmin;
    float dminl;
    int i, r, id, icol, ii;
    int iorder, iflagw, iend, n1, in1, in2;
    int ntotal, i1, i2, i2b;
    float d1, dd;

    for (i = 0; i < 87; i++) {
        for (r = 0; r < 174; r++)
            gen[i][r] = 0;
    }
    for (i = 0; i < 87; i++) {
        for (r = 0; r < 22; r++) {
            int istr = js8ldpc_hexval(
                js8ldpc_gen_hex[i][r]);
            int jj;

            for (jj = 0; jj < 4; jj++) {
                int irow = r * 4 + jj;

                /* Upstream writes 88 rows into 87;
                 * the last bit lands in the next
                 * column, first row. */
                if (irow == 87) {
                    if (istr & 1)
                        gen[0][i + 1] = 1;
                } else if (istr & (1 << (3 - jj))) {
                    gen[irow][i] = 1;
                }
            }
        }
    }
    for (i = 0; i < 87; i++)
        gen[i][87 + i] = 1;

    if (ndeep > 5)
        ndeep = 5;
    if (ndeep < 0)
        ndeep = 0;

    for (i = 0; i < 174; i++) {
        rx[i] = llr[js8ldpc_colorder[i]];
        hdec[i] = rx[i] >= 0.0f ? 1 : 0;
        absrx[i] = rx[i] < 0.0f ? -rx[i] : rx[i];
    }
    wsjtx_q65sync_indexx(absrx, 174, indx);
    for (i = 0; i < 174; i++) {
        int src = indx[174 - 1 - i];

        for (r = 0; r < 87; r++)
            genmrb[r][i] = gen[r][src];
        indices[i] = indx[174 - 1 - i];
    }

    for (id = 0; id < 87; id++) {
        for (icol = id; icol < 87 + 20 && icol < 174;
            icol++) {
            if (genmrb[id][icol] == 1) {
                if (icol != id) {
                    int itmp;

                    for (r = 0; r < 87; r++)
                        temp[r] = genmrb[r][id];
                    for (r = 0; r < 87; r++)
                        genmrb[r][id] = genmrb[r][icol];
                    for (r = 0; r < 87; r++)
                        genmrb[r][icol] = temp[r];
                    itmp = indices[id];
                    indices[id] = indices[icol];
                    indices[icol] = itmp;
                }
                for (ii = 0; ii < 87; ii++) {
                    if (ii != id && genmrb[ii][id] == 1) {
                        for (r = 0; r < 174; r++)
                            genmrb[ii][r] =
                                (int8_t)(genmrb[ii][r] ^
                                genmrb[id][r]);
                    }
                }
                break;
            }
        }
    }

    for (i = 0; i < 174; i++) {
        for (r = 0; r < 87; r++)
            g2[i][r] = genmrb[r][i];
    }

    {
        int8_t hdec_tmp[174];
        float rx_tmp[174], abs_tmp[174];

        for (i = 0; i < 174; i++) {
            hdec_tmp[i] = hdec[indices[i]];
            rx_tmp[i] = rx[indices[i]];
            abs_tmp[i] = absrx[indices[i]];
        }
        for (i = 0; i < 174; i++) {
            hdec[i] = hdec_tmp[i];
            rx[i] = rx_tmp[i];
            absrx[i] = abs_tmp[i];
        }
    }
    for (i = 0; i < 87; i++)
        m0[i] = hdec[i];

    js8ldpc_mrbencode(m0, c0, g2);
    nhardmin = 0;
    dminl = 0.0f;
    for (i = 0; i < 174; i++) {
        nxor[i] = c0[i] ^ hdec[i];
        nhardmin += nxor[i];
        dminl += nxor[i] * absrx[i];
    }
    for (i = 0; i < 174; i++)
        cwinner[i] = c0[i];

    if (ndeep == 1) {
        nord = 1;
        nt = 40;
        ntheta = 12;
    } else if (ndeep == 2) {
        nord = 1;
        npre1 = 1;
        nt = 40;
        ntheta = 12;
    } else if (ndeep == 3) {
        nord = 1;
        npre1 = 1;
        npre2 = 1;
        nt = 40;
        ntheta = 12;
        ntau = 14;
    } else if (ndeep == 4) {
        nord = 2;
        npre1 = 1;
        nt = 40;
        ntheta = 12;
        ntau = 19;
    } else if (ndeep == 5) {
        nord = 2;
        npre1 = 1;
        npre2 = 1;
        nt = 40;
        ntheta = 12;
        ntau = 19;
    }

    for (iorder = 1; iorder <= nord; iorder++) {
        for (i = 0; i < 87 - iorder; i++)
            misub[i] = 0;
        for (i = 87 - iorder; i < 87; i++)
            misub[i] = 1;
        iflagw = 87 - iorder;
        while (iflagw >= 0) {
            int nd1kpt;

            if (iorder == nord && npre1 == 0)
                iend = iflagw;
            else
                iend = 0;
            d1 = 0.0f;
            for (n1 = iflagw; n1 >= iend; n1--) {
                for (i = 0; i < 87; i++)
                    mi[i] = misub[i];
                mi[n1] = 1;
                for (i = 0; i < 87; i++)
                    me[i] = (int8_t)(m0[i] ^ mi[i]);
                if (n1 == iflagw) {
                    js8ldpc_mrbencode(me, ce, g2);
                    for (i = 0; i < 87; i++) {
                        e2sub[i] =
                            (int8_t)(ce[87 + i] ^
                            hdec[87 + i]);
                        e2[i] = e2sub[i];
                    }
                    nd1kpt = 1;
                    for (i = 0; i < nt; i++)
                        nd1kpt += e2sub[i];
                    d1 = 0.0f;
                    for (i = 0; i < 87; i++)
                        d1 += (me[i] ^ hdec[i]) *
                            absrx[i];
                } else {
                    nd1kpt = 2;
                    for (i = 0; i < 87; i++)
                        e2[i] = (int8_t)(e2sub[i] ^
                            g2[87 + i][n1]);
                    for (i = 0; i < nt; i++)
                        nd1kpt += e2[i];
                }
                if (nd1kpt <= ntheta) {
                    js8ldpc_mrbencode(me, ce, g2);
                    for (i = 0; i < 174; i++)
                        nxor[i] = ce[i] ^ hdec[i];
                    if (n1 == iflagw) {
                        dd = d1;
                        for (i = 0; i < 87; i++)
                            dd += e2sub[i] *
                                absrx[87 + i];
                    } else {
                        dd = d1 +
                            (ce[n1] ^ hdec[n1]) *
                            absrx[n1];
                        for (i = 0; i < 87; i++)
                            dd += e2[i] *
                                absrx[87 + i];
                    }
                    if (dd < dminl) {
                        dminl = dd;
                        for (i = 0; i < 174; i++)
                            cwinner[i] = ce[i];
                        nhardmin = 0;
                        for (i = 0; i < 174; i++)
                            nhardmin += nxor[i];
                    }
                }
            }
            js8ldpc_nextpat(misub, 87, iorder, &iflagw);
        }
    }

    if (npre2 == 1) {
        struct js8ldpc_boxes *boxes =
            calloc(1, sizeof(*boxes));

        if (!boxes)
            return -1;
        for (i = 0; i < 525001; i++)
            boxes->fp[i] = -1;
        for (i = 0; i < 4001; i++) {
            boxes->np[i] = -1;
            boxes->indexes[i][0] = -1;
            boxes->indexes[i][1] = -1;
        }
        ntotal = 0;
        for (i1 = 86; i1 >= 0; i1--) {
            for (i2 = i1 - 1; i2 >= 0; i2--) {
                int8_t mie[19];

                ntotal++;
                for (i = 0; i < ntau; i++)
                    mie[i] = (int8_t)(g2[87 + i][i1] ^
                        g2[87 + i][i2]);
                js8ldpc_boxit(boxes, mie, ntau, ntotal,
                    i1 + 1, i2 + 1);
            }
        }

        boxes->lastpat = -1;
        for (i = 0; i < 87 - nord; i++)
            misub[i] = 0;
        for (i = 87 - nord; i < 87; i++)
            misub[i] = 1;
        iflagw = 87 - nord;
        while (iflagw >= 0) {
            for (i = 0; i < 87; i++)
                me[i] = (int8_t)(m0[i] ^ misub[i]);
            js8ldpc_mrbencode(me, ce, g2);
            for (i = 0; i < 87; i++)
                e2sub[i] =
                    (int8_t)(ce[87 + i] ^ hdec[87 + i]);
            for (i2b = 0; i2b <= ntau; i2b++) {
                for (i = 0; i < 87; i++)
                    ui[i] = 0;
                if (i2b > 0)
                    ui[i2b - 1] = 1;
                for (i = 0; i < 87; i++)
                    r2pat[i] =
                        (int8_t)(e2sub[i] ^ ui[i]);
                for (;;) {
                    js8ldpc_fetchit(boxes, r2pat, ntau,
                        &in1, &in2);
                    if (in1 > 0 && in2 > 0) {
                        int s = 0;

                        for (i = 0; i < 87; i++)
                            mi[i] = misub[i];
                        mi[in1 - 1] = 1;
                        mi[in2 - 1] = 1;
                        for (i = 0; i < 87; i++)
                            s += mi[i];
                        if (s < nord + npre1 + npre2)
                            continue;
                        for (i = 0; i < 87; i++)
                            me[i] =
                                (int8_t)(m0[i] ^ mi[i]);
                        js8ldpc_mrbencode(me, ce, g2);
                        for (i = 0; i < 174; i++)
                            nxor[i] = ce[i] ^ hdec[i];
                        dd = 0.0f;
                        for (i = 0; i < 174; i++)
                            dd += nxor[i] * absrx[i];
                        if (dd < dminl) {
                            dminl = dd;
                            for (i = 0; i < 174; i++)
                                cwinner[i] = ce[i];
                            nhardmin = 0;
                            for (i = 0; i < 174; i++)
                                nhardmin += nxor[i];
                        }
                    } else {
                        break;
                    }
                }
            }
            js8ldpc_nextpat(misub, 87, nord, &iflagw);
        }
        free(boxes);
    }

    {
        int8_t cw_tmp[174];

        for (i = 0; i < 174; i++)
            cw_tmp[indices[i]] = cwinner[i];
        for (i = 0; i < 174; i++)
            cwinner[i] = cw_tmp[i];
    }
    for (i = 0; i < 87; i++)
        decoded[i] = cwinner[87 + i];
    {
        int8_t cw_tmp[174];

        for (i = 0; i < 174; i++)
            cw_tmp[js8ldpc_colorder[i]] = cwinner[i];
        for (i = 0; i < 174; i++)
            cw[i] = cw_tmp[i];
    }
    *dmin = dminl;
    return nhardmin;
}
