/* MSK144 short-ping vectors from the oracle battery.
 * Columns: fixture, block pos, calls, short-list flag,
 * prime flag, tolerance, center, success, message,
 * frequency, time, average count. Frequency, time, and
 * count stay out on failure: the oracle leaves them
 * unassigned and downstream never reads them. */
static const struct mskspd_case {
    int fixture;
    int pos;
    const char *mycall;
    const char *hiscall;
    int bswl;
    int prime;
    int ntol;
    float fc;
    int nsuccess;
    char msg[38];
    double fret;
    double tret;
    int navg;
} mskspd_cases[] = {
    { 0, 10753, "KA1ABC", "WB9XYZ", 0, 0, 100, 1500.0f,
      1, "<KA1ABC WB9XYZ> R-03                 ", 0.150005737E+04, 0.195166662E+00, 1 },
    { 0, 10753, "KA1ABC", "WB9XYZ", 1, 0, 100, 1500.0f,
      1, "<KA1ABC WB9XYZ> R-03                 ", 0.150005737E+04, 0.195166662E+00, 1 },
    { 0, 10753, "AA1AA", "BB2BB", 1, 0, 100, 1500.0f,
      3, "<1976> R-03                          ", 0.150005737E+04, 0.195166662E+00, 1 },
    { 0, 10753, "AA1AA", "BB2BB", 1, 1, 100, 1500.0f,
      2, "<KA1ABC WB9XYZ> R-03                 ", 0.150005737E+04, 0.195166662E+00, 1 },
    { 1, 10753, "KA1ABC", "WB9XYZ", 0, 0, 100, 1500.0f,
      1, "<KA1ABC WB9XYZ> R-03                 ", 0.150399231E+04, 0.145166665E+00, 3 },
    { 2, 10753, "KA1ABC", "WB9XYZ", 1, 0, 100, 1500.0f,
      0, "                                     ", -0.999000000E+03, -0.999000000E+03-999, 0 },
    { 3, 10753, "KA1ABC", "WB9XYZ", 0, 0, 100, 1500.0f,
      1, "<KA1ABC WB9XYZ> R-03                 ", 0.161284399E+04, 0.125166669E+00, 1 },
    { 4, 10753, "KA1ABC", "WB9XYZ", 1, 0, 100, 1500.0f,
      0, "                                     ", -0.999000000E+03, -0.999000000E+03-999, 0 },
    { 5, 1, "KA1ABC", "WB9XYZ", 1, 0, 100, 1500.0f,
      0, "                                     ", -0.999000000E+03, -0.999000000E+03-999, 0 },
    { 0, 10753, "KA1ABC", "", 1, 0, 100, 1500.0f,
      3, "<1976> R-03                          ", 0.150005737E+04, 0.195166662E+00, 1 },
};
