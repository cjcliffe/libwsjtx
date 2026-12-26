typedef struct {
    float fpk;
    int nlim[2];
    char msg[2][23];
} jt9decode_row_t;

typedef struct {
    const char *msg, *msg2;
    float f0, snr, xdt, f02, snr2;
    unsigned seed;
    jt9decode_row_t row[2];
} jt9decode_vec_t;

static const jt9decode_vec_t jt9decode_v_strong = {
    "KA1ABC WB9XYZ EN34", NULL,
    1400.0f, -20.0f, 0.0f, 0.0f, 0.0f,
    7u,
    {
        { 1400.0f, { 1, 1 },
            { "KA1ABC WB9XYZ EN34    ", "KA1ABC WB9XYZ EN34    " } },
        { 1500.0f, { 5000, 30000 },
            { "                      ", "                      " } },
    }
};
static const jt9decode_vec_t jt9decode_v_weak = {
    "KA1ABC WB9XYZ EN34", NULL,
    1500.0f, -26.0f, 0.0f, 0.0f, 0.0f,
    8u,
    {
        { 1500.0f, { 5000, 30000 },
            { "                      ", "                      " } },
        { 1400.0f, { 5000, 30000 },
            { "                      ", "                      " } },
    }
};
static const jt9decode_vec_t jt9decode_v_noisy = {
    "KA1ABC WB9XYZ EN34", NULL,
    1400.0f, -40.0f, 0.0f, 0.0f, 0.0f,
    9u,
    {
        { 1400.0f, { 5000, 30000 },
            { "                      ", "                      " } },
        { 2100.0f, { 5000, 30000 },
            { "                      ", "                      " } },
    }
};
static const jt9decode_vec_t jt9decode_v_xdt = {
    "CQ WB9XYZ EN34", NULL,
    1600.0f, -22.0f, 1.5f, 0.0f, 0.0f,
    10u,
    {
        { 1600.0f, { 1, 1 },
            { "CQ WB9XYZ EN34        ", "CQ WB9XYZ EN34        " } },
        { 1500.0f, { 5000, 30000 },
            { "                      ", "                      " } },
    }
};
static const jt9decode_vec_t jt9decode_v_dual = {
    "KA1ABC WB9XYZ EN34", "CQ WB9XYZ EN34",
    1400.0f, -20.0f, 0.0f, 2100.0f, -22.0f,
    11u,
    {
        { 1400.0f, { 1, 1 },
            { "KA1ABC WB9XYZ EN34    ", "KA1ABC WB9XYZ EN34    " } },
        { 2100.0f, { 44, 44 },
            { "CQ WB9XYZ EN34        ", "CQ WB9XYZ EN34        " } },
    }
};
