/* JTTY slot vectors from the oracle battery.
 * Segments render with the committed mixer; the
 * update arrays pin the drained callback order.
 * f1/start carry full oracle precision. */
struct jttyslot_seg {
    const char *msg;
    int profile, final, first, nf;
    float fseg, snrseg;
    int shift;
};
struct jttyslot_upd {
    long long id;
    float f1;
    double start;
    int eom, snr, term;
    const char *text;
};
static const struct jttyslot_upd jttyslot_upd_single[] = {
    { 1LL, 1500.00342f, 0.100666665, 1, 8, 1, "CQ K1ABC CQ" },
};
static const struct jttyslot_upd jttyslot_upd_two[] = {
    { 1LL, 1500.00562f, 0.100666665, 0, 9, 0, "WB9XYZ" },
    { 1LL, 1499.97290f, 0.100666665, 1, 9, 1, "WB9XYZ 599 123" },
};
static const struct jttyslot_upd jttyslot_upd_three[] = {
    { 1LL, 1499.99878f, 0.100666665, 0, 9, 0, "HELLO" },
    { 1LL, 1499.97827f, 0.100666665, 0, 9, 0, "HELLO WORL" },
    { 1LL, 1500.50000f, 0.100666665, 1, 9, 1, "HELLO WORLD" },
};
static const struct jttyslot_upd jttyslot_upd_dual[] = {
    { 1LL, 1199.70703f, 0.999999940E-1, 1, 6, 1, "CQ K1ABC CQ" },
    { 2LL, 1899.90234f, 0.123999998, 1, 6, 1, "599 123" },
};
static const struct jttyslot_upd jttyslot_upd_gap[] = {
    { 1LL, 1499.99976f, 0.100666665, 0, 6, 0, "HELLO" },
    { 1LL, 1499.99121f, 0.100666665, 1, 6, 1, "HELLO ... D" },
};
static const struct jttyslot_upd jttyslot_upd_expire[] = {
    { 1LL, 1500.00562f, 0.100666665, 0, 9, 0, "WB9XYZ" },
    { 1LL, 1500.00562f, 0.100666665, 0, 9, 2, "WB9XYZ" },
};
static const struct jttyslot_upd jttyslot_upd_noise[] = {
    { 0LL, 0.0f, 0.0, 0, 0, 0, "" },
};
static const struct jttyslot_upd jttyslot_upd_nsps240[] = {
    { 1LL, 1499.98657f, 0.100666665, 1, 8, 1, "CQ K1ABC CQ" },
};
static const struct jttyslot_upd jttyslot_upd_high[] = {
    { 1LL, 2499.75586f, 0.999999940E-1, 1, 9, 1, "CQ K1ABC CQ" },
};
static const struct jttyslot_case {
    const char *name;
    int nsps, nfa, nfb;
    float f0, ftol, smin;
    unsigned seed;
    int nout, nsegs;
    struct jttyslot_seg segs[2];
    int nupd;
    const struct jttyslot_upd *upd;
} jttyslot_cases[] = {
    { "single", 320, 200, 2800, 1500.0f, 100.0f, 4.6f,
      7u, 47200, 1,
      { { "CQ K1ABC CQ", 0, 1, 0, 1, 1500.0f, 10.0f, 1200 } }, 1, jttyslot_upd_single },
    { "two", 320, 200, 2800, 1500.0f, 100.0f, 4.6f,
      7u, 70800, 1,
      { { "WB9XYZ 599 123", 0, 1, 0, 2, 1500.0f, 10.0f, 1200 } }, 2, jttyslot_upd_two },
    { "three", 320, 200, 2800, 1500.0f, 100.0f, 4.6f,
      7u, 94400, 1,
      { { "HELLO WORLD", 0, 1, 0, 3, 1500.0f, 10.0f, 1200 } }, 3, jttyslot_upd_three },
    { "dual", 320, 200, 2800, 1500.0f, 100.0f, 4.6f,
      7u, 47200, 2,
      { { "CQ K1ABC CQ", 0, 1, 0, 1, 1200.0f, 10.0f, 1200 }, { "599 123", 0, 1, 0, 1, 1900.0f, 10.0f, 1500 } }, 2, jttyslot_upd_dual },
    { "gap", 320, 200, 2800, 1500.0f, 100.0f, 4.6f,
      7u, 94400, 2,
      { { "HELLO WORLD", 0, 1, 0, 1, 1500.0f, 10.0f, 1200 }, { "HELLO WORLD", 0, 1, 2, 1, 1500.0f, 10.0f, 38960 } }, 2, jttyslot_upd_gap },
    { "expire", 320, 200, 2800, 1500.0f, 100.0f, 4.6f,
      7u, 110000, 1,
      { { "WB9XYZ 599 123", 0, 1, 0, 1, 1500.0f, 10.0f, 1200 } }, 2, jttyslot_upd_expire },
    { "noise", 320, 200, 2800, 1500.0f, 100.0f, 4.6f,
      7u, 47200, 0,
      { { "", 0, 0, 0, 0, 0.0f, 0.0f, 0 } }, 0, jttyslot_upd_noise },
    { "nsps240", 240, 200, 2800, 1500.0f, 100.0f, 4.6f,
      7u, 35400, 1,
      { { "CQ K1ABC CQ", 0, 1, 0, 1, 1500.0f, 10.0f, 1200 } }, 1, jttyslot_upd_nsps240 },
    { "high", 320, 200, 2800, 1500.0f, 100.0f, 4.6f,
      7u, 47200, 1,
      { { "CQ K1ABC CQ", 0, 1, 0, 1, 2500.0f, 10.0f, 1200 } }, 1, jttyslot_upd_high },
};
