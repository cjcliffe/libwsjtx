/* MSK144 slot vectors from the oracle battery.
 * Columns: fixtures, positions, block counts, step,
 * UTC, time base, tolerance, frequency, depth, calls,
 * flags, block count, report lines. Empty lines print
 * nothing. */
static const struct mskslot_case {
    int fx1;
    int pos1;
    int nb1;
    int fx2;
    int pos2;
    int nb2;
    int step;
    int nutc0;
    float tsec0;
    int ntol;
    int nrxfreq;
    int ndepth;
    const char *mycall;
    const char *hiscall;
    int bshmsg;
    int btrain;
    int bswl;
    int nblocks;
    char lines[16][62];
} mskslot_cases[] = {
    { 0, 1, 12, 0, 1, 0, 3584, 120000, 0.0f, 100, 1500, 2,
      "KA1ABC", "WB9XYZ", 1, 0, 0, 12,
      {
        "",
        "",
        "120000   0  1.1 1500 &  KA1ABC WB9XYZ EN37                   ",
        "",
        "",
        "",
        "",
        "",
        "",
        "",
        "",
        "",
      } },
    { 1, 1, 12, 1, 1, 0, 3584, 120000, 0.0f, 100, 1500, 2,
      "KA1ABC", "WB9XYZ", 0, 0, 1, 12,
      {
        "",
        "",
        "120000   0  1.1 1500 &  <KA1ABC WB9XYZ> R-03                 ",
        "",
        "",
        "",
        "",
        "",
        "",
        "",
        "",
        "",
      } },
    { 0, 1, 8, 1, 1, 8, 3584, 120000, 0.0f, 100, 1500, 2,
      "AA1AA", "BB2BB", 0, 0, 1, 16,
      {
        "",
        "",
        "120000   0  1.1 1500 &  KA1ABC WB9XYZ EN37                   ",
        "",
        "",
        "",
        "",
        "",
        "",
        "",
        "",
        "120000   0  3.5 1500 &  <KA1ABC WB9XYZ> R-03                 ",
        "",
        "",
        "",
        "",
      } },
    { 2, 1, 4, 2, 1, 0, 3584, 120000, 0.0f, 100, 1500, 2,
      "KA1ABC", "WB9XYZ", 1, 0, 1, 4,
      {
        "",
        "",
        "",
        "",
      } },
    { 3, 1, 2, 3, 1, 0, 3584, 120000, 0.0f, 100, 1500, 2,
      "KA1ABC", "WB9XYZ", 1, 0, 1, 2,
      {
        "",
        "",
      } },
    { 4, 1, 8, 4, 1, 0, 3584, 120000, 0.0f, 100, 1500, 3,
      "KA1ABC", "WB9XYZ", 1, 0, 0, 8,
      {
        "",
        "",
        "120000   0  1.1 1500 &  KA1ABC WB9XYZ EN37                   ",
        "",
        "",
        "",
        "",
        "",
      } },
    { 4, 1, 8, 4, 1, 0, 3584, 120000, 0.0f, 100, 1500, 1,
      "KA1ABC", "WB9XYZ", 1, 0, 0, 8,
      {
        "",
        "",
        "120000   0  1.1 1500 &  KA1ABC WB9XYZ EN37                   ",
        "",
        "",
        "",
        "",
        "",
      } },
    { 0, 7169, 2, 0, 1, 0, 3584, 120000, 0.0f, 100, 1500, 2,
      "KA1ABC", "WB9XYZ", 1, 1, 0, 2,
      {
        "120000   0  0.5 1500 ^  KA1ABC WB9XYZ EN37                   ",
        "",
      } },
    { 1, 1, 8, 1, 1, 0, 3584, 120000, 0.0f, 100, 1500, 2,
      "AA1AA", "BB2BB", 1, 0, 0, 8,
      {
        "",
        "",
        "",
        "",
        "",
        "",
        "",
        "",
      } },
    { 5, 1, 12, 5, 1, 0, 3584, 120000, 0.0f, 100, 1500, 2,
      "KA1ABC", "WB9XYZ", 1, 0, 0, 12,
      {
        "",
        "",
        "120000   0  1.1 1500 &  KA1ABC WB9XYZ EN37                   ",
        "",
        "",
        "",
        "",
        "",
        "",
        "",
        "",
        "",
      } },
    { 6, 1, 12, 6, 1, 0, 3584, 120000, 0.0f, 100, 1500, 2,
      "KA1ABC", "WB9XYZ", 0, 0, 1, 12,
      {
        "",
        "",
        "120000   0  1.1 1500 &  <KA1ABC WB9XYZ> R-03                 ",
        "",
        "",
        "",
        "",
        "",
        "",
        "",
        "",
        "",
      } },
    { 7, 1, 8, 7, 1, 0, 3584, 120000, 0.0f, 100, 1500, 3,
      "KA1ABC", "WB9XYZ", 1, 0, 0, 8,
      {
        "",
        "",
        "",
        "120000   4  1.1 1500 &  KA1ABC WB9XYZ EN37                   ",
        "",
        "",
        "",
        "",
      } },
    { 7, 1, 8, 7, 1, 0, 3584, 120000, 0.0f, 100, 1500, 1,
      "KA1ABC", "WB9XYZ", 1, 0, 0, 8,
      {
        "",
        "",
        "",
        "",
        "",
        "",
        "",
        "",
      } },
};
