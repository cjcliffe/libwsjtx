typedef struct {
    const char *msg;
    float f0, snr;
    unsigned seed;
    int nsub, nfqso, ntol;
    float sync, dt, freq;
    int snr_rep, drift;
    char dec[23];
} jt9slotw_vec_t;

static const jt9slotw_vec_t jt9slotw_v_w1s = {
    "KA1ABC WB9XYZ EN34",
    1400.0f, -20.0f,
    7u,
    1, 1500, 100,
    12.50564f, 0.0f, 1401.553f,
    -20, 0,
    "KA1ABC WB9XYZ EN34    "
};
static const jt9slotw_vec_t jt9slotw_v_w1n = {
    "KA1ABC WB9XYZ EN34",
    1400.0f, -40.0f,
    9u,
    1, 1500, 100,
    4.687419f, 0.0f, 1487.193f,
    -24, 0,
    "                      "
};
static const jt9slotw_vec_t jt9slotw_v_w2s = {
    "KA1ABC WB9XYZ EN34",
    1400.0f, -20.0f,
    7u,
    2, 1500, 100,
    13.16063f, 0.0f, 1401.586f,
    -21, 0,
    "KA1ABC WB9XYZ EN34    "
};
static const jt9slotw_vec_t jt9slotw_v_w2n = {
    "KA1ABC WB9XYZ EN34",
    1400.0f, -40.0f,
    9u,
    2, 1500, 100,
    4.31754f, 0.0f, 1516.374f,
    -22, 0,
    "                      "
};
static const jt9slotw_vec_t jt9slotw_v_w3s = {
    "KA1ABC WB9XYZ EN34",
    1400.0f, -20.0f,
    7u,
    3, 1500, 100,
    12.92636f, 0.0f, 1401.604f,
    -20, 0,
    "KA1ABC WB9XYZ EN34    "
};
static const jt9slotw_vec_t jt9slotw_v_w3n = {
    "KA1ABC WB9XYZ EN34",
    1400.0f, -40.0f,
    9u,
    3, 1500, 100,
    4.290461f, 0.0f, 1516.369f,
    -22, 0,
    "                      "
};
