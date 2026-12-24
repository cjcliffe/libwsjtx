/* Generated from oracle slotvec sections. Gate codes steer
 * the test cascade; a star-field param means upstream hit
 * its zero-candidate divide, mapped here to the guarded 0. */
typedef struct {
    float freq;
    float dt;
    float sync;
    float flip;
} jt65slot_cand_t;
typedef struct {
    float sync2;
    float a[5];
    float dt;
    int nft;
    float qual;
    int nhist;
    int nsmo;
    int gate;
    int param[9];
    int nflip;
    char decoded[23];
} jt65slot_one_t;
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
} jt65slot_cb_t;
typedef struct {
    int ncand;
    const jt65slot_cand_t *cand;
    const jt65slot_one_t *one;
    int ncb;
    const jt65slot_cb_t *cb;
} jt65slot_vec_t;
static const jt65slot_cand_t slot_cand_jt65[] = {
    {836.4257812f, 4.181025028f, 2.556948662f, -1.0f},
    {1500.0f, 1.010701776f, 19.64977646f, 1.0f},
    {2182.617188f, 3.345098734f, 2.689572811f, -1.0f},
    {3512.695312f, 5.849575043f, 2.674332619f, 1.0f},
};
static const jt65slot_one_t slot_one_jt65[] = {
    {2.122421741f, {-7.979531288f, 6.374535084f, 0.0f, 0.0f, 0.0f}, -0.291479528f, 0, 3.218000174f, 4, 0, 1, {415, 49, 44, 51, 962, 93, 1000, 3218, 3343}, 1, "                      "},
    {107.1488953f, {0.05757111311f, 0.08736051619f, 0.0f, 0.0f, 0.0f}, 0.9962052107f, 1, 1000.000061f, 5, 0, 0, {0, 0, 0, 0, 0, 0, 0, 1000000, 0}, 1, "KA1ABC WB9XYZ EN34    "},
    {2.594406128f, {-3.682020903f, -6.724738121f, 0.0f, 0.0f, 0.0f}, -2.054896116f, 0, 3.274000168f, 4, 0, 1, {66, 48, 42, 45, 915, 90, 1000, 3274, 3575}, 1, "                      "},
    {3.127192974f, {5.86594677f, -0.1274896562f, 0.0f, 0.0f, 0.0f}, -0.3903865814f, 0, 3.27300024f, 3, 0, 2, {249, 48, 45, 49, 986, 93, 1000, 3273, 3318}, 1, "                      "},
};
static const jt65slot_cb_t slot_cb_jt65[] = {
    {19.64977646f, -15, -0.003794789314f, 1500, 0, 1, 0.0f, "KA1ABC WB9XYZ EN34    ", 1, 1000, 0, 1, 1},
};
static const jt65slot_vec_t slot_vec_jt65 = {4, slot_cand_jt65, slot_one_jt65, 1, slot_cb_jt65};
static const jt65slot_cand_t slot_cand_ooo[] = {
    {1500.0f, 1.00617063f, 16.98967361f, -1.0f},
};
static const jt65slot_one_t slot_one_ooo[] = {
    {10.42292881f, {0.1975846738f, 0.01850795001f, 0.0f, 0.0f, 0.0f}, -0.5392130017f, 0, 0.0f, 3, 0, 2, {0, 32768, -1, 0, 0, 32768, 1000, 0, 0}, 1, "                      "},
};
static const jt65slot_cb_t slot_cb_ooo[] = {
    {0.0f, 0, 0.0f, 0, 0, 0, 0.0f, "", 0, 0, 0, 0, 0},
};
static const jt65slot_vec_t slot_vec_ooo = {1, slot_cand_ooo, slot_one_ooo, 0, slot_cb_ooo};
static const jt65slot_cand_t slot_cand_weak[] = {
    {1397.460938f, -1.766120315f, 2.508713722f, 1.0f},
    {1500.0f, 1.008210421f, 3.85673666f, 1.0f},
    {3968.261719f, 6.948462486f, 2.825760841f, 1.0f},
};
static const jt65slot_one_t slot_one_weak[] = {
    {2.78306365f, {-2.802116632f, 0.6685647964f, 0.0f, 0.0f, 0.0f}, -1.994855285f, 0, 3.635000229f, 9, 0, 2, {37, 49, 40, 47, 957, 89, 1000, 3635, 3795}, 1, "                      "},
    {9.708309174f, {0.07763457298f, 0.4976479113f, 0.0f, 0.0f, 0.0f}, 0.9879684448f, 0, 3.559000254f, 4, 0, 2, {258, 45, 41, 47, 963, 86, 1000, 3559, 3694}, 1, "                      "},
    {3.00105691f, {-6.373473644f, -7.222641945f, 0.0f, 0.0f, 0.0f}, 0.1156938821f, 0, 3.229000092f, 4, 0, 1, {184, 50, 45, 48, 990, 95, 1000, 3229, 3259}, 1, "                      "},
};
static const jt65slot_cb_t slot_cb_weak[] = {
    {0.0f, 0, 0.0f, 0, 0, 0, 0.0f, "", 0, 0, 0, 0, 0},
};
static const jt65slot_vec_t slot_vec_weak = {3, slot_cand_weak, slot_one_weak, 0, slot_cb_weak};
static const jt65slot_cand_t slot_cand_dual[] = {
    {1500.0f, 1.015018225f, 15.34859085f, 1.0f},
    {2299.804688f, 1.010031581f, 20.30079269f, 1.0f},
    {3665.039062f, -0.4619873464f, 2.586144447f, 1.0f},
};
static const jt65slot_one_t slot_one_dual[] = {
    {51.92952728f, {0.01353991032f, 0.0598424077f, 0.0f, 0.0f, 0.0f}, 0.9969956279f, 1, 1000.000061f, 5, 0, 0, {0, 2, 0, 0, 0, 0, 0, 1000000, 0}, 1, "KA1ABC WB9XYZ EN34    "},
    {97.2038269f, {0.1852382123f, 0.008318126202f, 0.0f, 0.0f, 0.0f}, 1.001142979f, 1, 1000.000061f, 5, 0, 0, {0, 0, 0, 0, 0, 0, 0, 1000000, 0}, 1, "CQ KA1ABC EN34        "},
    {3.681782961f, {-4.233726978f, -5.915865421f, 0.0f, 0.0f, 0.0f}, -0.04321547598f, 0, 3.135000229f, 3, 0, 2, {252, 47, 41, 51, 955, 88, 1000, 3135, 3281}, 1, "                      "},
};
static const jt65slot_cb_t slot_cb_dual[] = {
    {15.34859085f, -18, -0.00300437212f, 1500, 0, 1, 0.0f, "KA1ABC WB9XYZ EN34    ", 1, 1000, 0, 1, 1},
    {20.30079269f, -15, 0.001142978668f, 2300, 0, 1, 0.0f, "CQ KA1ABC EN34        ", 1, 1000, 0, 1, 1},
};
static const jt65slot_vec_t slot_vec_dual = {3, slot_cand_dual, slot_one_dual, 2, slot_cb_dual};
static const jt65slot_cand_t slot_cand_noise[] = {
    {1831.054688f, 6.720450878f, 2.815117121f, 1.0f},
    {3479.003906f, -2.51026845f, 2.742048025f, 1.0f},
};
static const jt65slot_one_t slot_one_noise[] = {
    {2.953962088f, {-7.819917202f, -6.506144047f, 0.0f, 0.0f, 0.0f}, 2.85420537f, 0, 3.254000187f, 4, 0, 1, {335, 49, 42, 51, 998, 91, 1000, 3254, 3259}, 1, "                      "},
    {2.726815462f, {-0.2798761129f, 0.1700973809f, 0.0f, 0.0f, 0.0f}, -2.506717682f, 0, 3.477000237f, 4, 0, 2, {44, 46, 42, 46, 966, 88, 1000, 3477, 3596}, 1, "                      "},
};
static const jt65slot_cb_t slot_cb_noise[] = {
    {0.0f, 0, 0.0f, 0, 0, 0, 0.0f, "", 0, 0, 0, 0, 0},
};
static const jt65slot_vec_t slot_vec_noise = {2, slot_cand_noise, slot_one_noise, 0, slot_cb_noise};
static const jt65slot_cand_t slot_cand_modeb[] = {
    {1500.0f, 1.005982161f, 20.89160919f, 1.0f},
};
static const jt65slot_one_t slot_one_modeb[] = {
    {109.0427933f, {-0.01105380058f, 0.01550710201f, 0.0f, 0.0f, 0.0f}, 0.9996330142f, 1, 1000.000061f, 5, -1, 0, {0, 0, 0, 0, 0, 0, 0, 1000000, 0}, 1, "KA1ABC WB9XYZ EN34    "},
};
static const jt65slot_cb_t slot_cb_modeb[] = {
    {20.89160919f, -15, -0.0003669857979f, 1500, 0, 1, 0.0f, "KA1ABC WB9XYZ EN34    ", 1, 1000, -1, 1, 1},
};
static const jt65slot_vec_t slot_vec_modeb = {1, slot_cand_modeb, slot_one_modeb, 1, slot_cb_modeb};
static const jt65slot_cand_t slot_cand_modec[] = {
    {1500.0f, 1.005163193f, 20.47854042f, 1.0f},
    {1508.789062f, 4.45589447f, 2.590653419f, -1.0f},
    {3534.667969f, 0.7416132689f, 2.788444996f, -1.0f},
};
static const jt65slot_one_t slot_one_modec[] = {
    {106.9115067f, {-0.01036977768f, 0.02198505402f, 0.0f, 0.0f, 0.0f}, 0.9997256398f, 1, 1000.000061f, 5, -1, 0, {0, 0, 0, 0, 0, 0, 0, 1000000, 0}, 1, "KA1ABC WB9XYZ EN34    "},
    {4.68118763f, {29.75105286f, 14.70121384f, 0.0f, 0.0f, 0.0f}, -1.996374607f, 0, 5.283000469f, 4, 0, 1, {14, 50, 40, 48, 921, 90, 1000, 5283, 5733}, 1, "                      "},
    {3.28044796f, {-7.081542969f, 24.84848022f, 0.0f, 0.0f, 0.0f}, -0.008595080115f, 0, 3.520000219f, 7, 0, 1, {139, 49, 44, 49, 994, 93, 1000, 3520, 3538}, 1, "                      "},
};
static const jt65slot_cb_t slot_cb_modec[] = {
    {20.47854042f, -15, -0.0002743601799f, 1500, 0, 1, 0.0f, "KA1ABC WB9XYZ EN34    ", 1, 1000, -1, 1, 1},
};
static const jt65slot_vec_t slot_vec_modec = {3, slot_cand_modec, slot_one_modec, 1, slot_cb_modec};
