typedef struct {
    float freq, dt, sync, flip;
} jt65vsearch_cand_t;

typedef struct {
    const char *name, *msg;
    char kind;
    float f0, snr;
    unsigned seed;
    int modemode, nfa, nfb, nrobust, bvhf;
    float thresh;
    int ncand;
    jt65vsearch_cand_t cand[4];
} jt65vsearch_case_t;

static const jt65vsearch_case_t jt65vsearch_cases[9] = {
    { "b", "K1ABC W9XYZ EN37", 'j',
      1500.0f, -15.0f, 1110u, 2, 200, 4000, 0, 1,
      2.5f, 1,
      { { 1500.0f, 1.004455f, 19.555603f, 1.0f } } },
    { "c", "K1ABC W9XYZ EN37", 'j',
      1500.0f, -15.0f, 1111u, 4, 200, 4000, 0, 1,
      2.5f, 1,
      { { 1500.0f, 1.003477f, 19.437931f, 1.0f } } },
    { "b_weak", "K1ABC W9XYZ EN37", 'j',
      1500.0f, -22.0f, 1112u, 2, 200, 4000, 0, 1,
      2.5f, 1,
      { { 1500.0f, 1.014469f, 12.591536f, 1.0f } } },
    { "noise", 0, 'n',
      0.0f, 0.0f, 1109u, 2, 200, 4000, 0, 1,
      2.5f, 1,
      { { 1549.80469f, -0.09358f, 0.964569f, -1.0f } } },
    { "rrr", "RRR", 'j',
      1500.0f, -15.0f, 1102u, 2, 200, 4000, 0, 1,
      2.5f, 1,
      { { 1500.0f, 3.252601f, 12.631382f, -1.0f } } },
    { "b_hf", "K1ABC W9XYZ EN37", 'j',
      1500.0f, -15.0f, 1110u, 2, 200, 4000, 0, 0,
      2.5f, 2,
      { { 1500.0f, 1.004722f, 16.993816f, 1.0f }, { 2972.16797f, 3.249949f, 2.502223f, -1.0f } } },
    { "b_t1", "K1ABC W9XYZ EN37", 'j',
      1500.0f, -15.0f, 1110u, 2, 200, 4000, 0, 1,
      1.0f, 1,
      { { 1500.0f, 1.004455f, 19.555603f, 1.0f } } },
    { "narrow", "K1ABC W9XYZ EN37", 'j',
      1500.0f, -15.0f, 1110u, 2, 1400, 1600, 0, 1,
      2.5f, 1,
      { { 1500.0f, 1.004455f, 19.553383f, 1.0f } } },
    { "noise_t100", 0, 'n',
      0.0f, 0.0f, 1109u, 2, 200, 4000, 0, 1,
      100.0f, 0,
      { { 0.0f, 0.0f, 0.0f, 0.0f } } },
};
