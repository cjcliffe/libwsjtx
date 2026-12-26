typedef struct {
    float sync, dt, freq;
    int snr, drift;
    char msg[23];
} jt9slot_row_t;

typedef struct {
    const char *msg, *msg2;
    float f0, snr, xdt, f02, snr2;
    unsigned seed;
    int nfqso, ntol, nfa, nfsplit, nfb;
    int ndepth, nmode;
    int nrows;
    jt9slot_row_t row[4];
} jt9slot_vec_t;

static const jt9slot_vec_t jt9slot_v_single = {
    "KA1ABC WB9XYZ EN34", NULL,
    1400.0f, -20.0f, 0.0f, 0.0f, 0.0f,
    7u,
    1500, 20, 200, 2700, 4000,
    1, 9,
    1,
    {
        { 2.999098f, 0.036f, 1400.031f, -23, 0, "KA1ABC WB9XYZ EN34    " },
    }
};
static const jt9slot_vec_t jt9slot_v_weak1 = {
    "KA1ABC WB9XYZ EN34", NULL,
    1500.0f, -26.0f, 0.0f, 0.0f, 0.0f,
    8u,
    1500, 20, 200, 2700, 4000,
    1, 9,
    1,
    {
        { 1.155428f, 0.036f, 1499.934f, -27, 0, "KA1ABC WB9XYZ EN34    " },
    }
};
static const jt9slot_vec_t jt9slot_v_weak3 = {
    "KA1ABC WB9XYZ EN34", NULL,
    1500.0f, -26.0f, 0.0f, 0.0f, 0.0f,
    8u,
    1500, 20, 200, 2700, 4000,
    3, 9,
    1,
    {
        { 1.155428f, 0.036f, 1499.934f, -27, 0, "KA1ABC WB9XYZ EN34    " },
    }
};
static const jt9slot_vec_t jt9slot_v_mixed = {
    "KA1ABC WB9XYZ EN34", "CQ WB9XYZ EN34",
    1400.0f, -20.0f, 0.0f, 2100.0f, -22.0f,
    11u,
    1500, 20, 200, 2700, 4000,
    1, 9,
    2,
    {
        { 1.67734f, -0.036f, 1399.857f, -25, 0, "KA1ABC WB9XYZ EN34    " },
        { 1.470415f, 0.0f, 2099.973f, -27, 0, "CQ WB9XYZ EN34        " },
    }
};
static const jt9slot_vec_t jt9slot_v_narrow = {
    "KA1ABC WB9XYZ EN34", "CQ WB9XYZ EN34",
    1400.0f, -20.0f, 0.0f, 2100.0f, -22.0f,
    11u,
    1500, 20, 1900, 2700, 2300,
    1, 9,
    1,
    {
        { 1.470415f, 0.0f, 2099.973f, -27, 0, "CQ WB9XYZ EN34        " },
    }
};
static const jt9slot_vec_t jt9slot_v_xdt = {
    "CQ WB9XYZ EN34", NULL,
    1600.0f, -22.0f, 1.5f, 0.0f, 0.0f,
    10u,
    1500, 20, 200, 2700, 4000,
    1, 9,
    1,
    {
        { 1.819625f, 1.44f, 1600.061f, -25, -1, "CQ WB9XYZ EN34        " },
    }
};
