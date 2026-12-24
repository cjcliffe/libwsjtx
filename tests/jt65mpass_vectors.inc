/* Generated from oracle slotvec multipass sections. */
typedef struct {
    float freq;
    float dt;
    float sync;
    float flip;
} jt65mpass_cand_t;
typedef struct {
    int ipass;
    int ncand;
    const jt65mpass_cand_t *cand;
} jt65mpass_pass_t;
typedef struct {
    float sync;
    int snr;
    float dt;
    int freq;
    int drift;
    int nflip;
    float width;
    char decoded[23];
    int ft;
    int qual;
    int nsmo;
    int nsum;
    int minsync;
} jt65mpass_cb_t;
typedef struct {
    int npass;
    const jt65mpass_pass_t *passes;
    int ncb;
    const jt65mpass_cb_t *cb;
} jt65mpass_vec_t;
static const jt65mpass_cand_t mpass_cand_dual_1[] = {
    {1500.0f, 1.015018225f, 15.34859085f, 1.0f},
    {2299.804688f, 1.010031581f, 20.30079269f, 1.0f},
    {3665.039062f, -0.4619873464f, 2.586144447f, 1.0f},
};
static const jt65mpass_cand_t mpass_cand_dual_2[] = {
    {528.8085938f, 3.537463188f, 2.144913673f, -1.0f},
    {921.3867188f, 2.509199858f, 2.132998943f, 1.0f},
    {1495.605469f, 0.9495719671f, 4.907932281f, -1.0f},
    {1500.0f, 1.017576337f, 5.335213661f, -1.0f},
    {1505.859375f, 1.009530306f, 4.073970795f, -1.0f},
    {2124.023438f, 2.133333445f, 2.403681278f, 1.0f},
    {2296.875f, 1.000813842f, 6.43165493f, -1.0f},
    {2301.269531f, 1.002808332f, 6.225854874f, -1.0f},
    {2365.722656f, -1.11420083f, 2.349480152f, 1.0f},
    {2759.765625f, -2.78241539f, 2.34819603f, -1.0f},
    {3260.742188f, -2.97215414f, 2.029511452f, -1.0f},
    {3465.820312f, -2.601848364f, 2.058345318f, -1.0f},
    {3665.039062f, -0.45566535f, 2.559855938f, 1.0f},
};
static const jt65mpass_pass_t mpass_pass_dual[] = {
    {1, 3, mpass_cand_dual_1},
    {2, 13, mpass_cand_dual_2},
};
static const jt65mpass_cb_t mpass_cb_dual[] = {
    {15.34859085f, -18, -0.00300437212f, 1500, 0, 1, 0.0f, "KA1ABC WB9XYZ EN34    ", 1, 1000, 0, 1, 1},
    {20.30079269f, -15, 0.001142978668f, 2300, 0, 1, 0.0f, "CQ KA1ABC EN34        ", 1, 1000, 0, 1, 1},
};
static const jt65mpass_vec_t mpass_vec_dual = {2, mpass_pass_dual, 2, mpass_cb_dual};
static const jt65mpass_cand_t mpass_cand_sw_1[] = {
    {1495.605469f, 0.7433644533f, 2.916749716f, 1.0f},
    {1500.0f, 1.010317087f, 20.45792198f, 1.0f},
    {1816.40625f, 3.064814806f, 2.64999938f, -1.0f},
    {2299.804688f, 1.020642281f, 8.170293808f, 1.0f},
    {3771.972656f, -0.6502557397f, 2.527479887f, 1.0f},
};
static const jt65mpass_cand_t mpass_cand_sw_2[] = {
    {546.3867188f, 1.295826912f, 2.152045012f, -1.0f},
    {788.0859375f, 4.740972996f, 2.29592967f, -1.0f},
    {1489.746094f, 0.9388468266f, 3.326417208f, -1.0f},
    {1494.140625f, 1.007169366f, 7.90254879f, -1.0f},
    {1500.0f, 1.022957325f, 3.023157358f, 1.0f},
    {1816.40625f, 3.064299583f, 2.692182302f, -1.0f},
    {2299.804688f, 1.014504194f, 8.167837143f, 1.0f},
    {2503.417969f, 4.640645504f, 2.045306444f, -1.0f},
    {2947.265625f, -0.9307724833f, 2.482233763f, -1.0f},
    {3229.980469f, 3.905154467f, 2.375518084f, -1.0f},
    {3771.972656f, -0.6504204273f, 2.50832057f, 1.0f},
};
static const jt65mpass_pass_t mpass_pass_sw[] = {
    {1, 5, mpass_cand_sw_1},
    {2, 11, mpass_cand_sw_2},
};
static const jt65mpass_cb_t mpass_cb_sw[] = {
    {2.916749716f, -13, 0.001574873924f, 1500, 0, 1, 0.0f, "KA1ABC WB9XYZ EN34    ", 1, 1000, 0, 1, 1},
};
static const jt65mpass_vec_t mpass_vec_sw = {2, mpass_pass_sw, 1, mpass_cb_sw};
static const jt65mpass_cand_t mpass_cand_noise_1[] = {
    {1831.054688f, 6.720450878f, 2.815117121f, 1.0f},
    {3479.003906f, -2.51026845f, 2.742048025f, 1.0f},
};
static const jt65mpass_cand_t mpass_cand_noise_2[] = {
    {1253.90625f, -2.234073877f, 2.136755705f, 1.0f},
    {1335.9375f, 2.505259991f, 2.286649942f, 1.0f},
    {1625.976562f, 6.311666489f, 2.122065306f, -1.0f},
    {1831.054688f, 6.720450878f, 2.815117121f, 1.0f},
    {3479.003906f, -2.51026845f, 2.742048025f, 1.0f},
    {3931.640625f, 2.046473503f, 2.490162134f, -1.0f},
};
static const jt65mpass_pass_t mpass_pass_noise[] = {
    {1, 2, mpass_cand_noise_1},
    {2, 6, mpass_cand_noise_2},
};
static const jt65mpass_cb_t mpass_cb_noise[] = {
    {0.0f, 0, 0.0f, 0, 0, 0, 0.0f, "", 0, 0, 0, 0, 0},
};
static const jt65mpass_vec_t mpass_vec_noise = {2, mpass_pass_noise, 0, mpass_cb_noise};
