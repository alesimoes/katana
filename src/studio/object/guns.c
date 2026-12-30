/* ---------- studio/object/guns.c: armas de fogo, barra e raquete por codigo ----------
 * O mesmo sistema de src/studio/object/arms.c: o meio do punho na origem, o cano em +Y, o topo em -Z, o punho desce para +Z. A mao da frente segura por
 * baixo em z -0.052 (studio/motion/human.c). Formas genericas: nenhuma marca nem modelo que exista. Metros. */
#define GN(sec, mat, ...) AR(sec, mat, 0, 0, AR_Q0, O, __VA_ARGS__)
#define GN_UP(a) si_qaxis(si_v(1, 0, 0), GEO_PI * (a))      /* ao longo de +Y -> para baixo (+Z), inclinado */
static void gn_box(SiModel *m, const ObLook *k, int mat, double y0, double y1, double z0, double z1, double x) {      /* caixa com a borda quebrada */
    const double z = (z0 + z1) / 2, a = fabs(z1 - z0) / 2, e = si_min(0.0012, si_min(a, x) * 0.4); const ArS s[] = {{y0, z, a - e, x - e}, {y0 + e, z, a, x}, {y1 - e, z, a, x}, {y1, z, a - e, x - e}}; ar_put(m, k, s, 4, ARM_BOX, mat, 0, 0, AR_Q0, si_v(0, 0, 0));
}
static void gn_tube(SiModel *m, const ObLook *k, int mat, double y0, double y1, double z, double r, double bore) {      /* tubo; bore: furo na boca */
    const double e = r * 0.12; const ArS s[] = {{y0, z, r - e, r - e}, {y0 + e, z, r, r}, {y1 - e, z, r, r}, {y1, z, r - e, r - e}, {y1, z, bore, bore}, {y1 - 0.03, z, bore, bore}}; ar_put(m, k, s, bore > 0 ? 6 : 4, ARM_OVAL, mat, 0, 0, AR_Q0, si_v(0, 0, 0));
}
static void gn_trigger(SiModel *m, const ObLook *k, double y, double z, double r) {      /* guarda-mato e gatilho, na frente do punho */
    ArS s[17]; for (int i = 0; i < 17; i++) { const double t = GEO_PI * i / 16; s[i] = (ArS){y - r * 1.15 * cos(t), z + r * 0.95 * pow(sin(t), 0.6), .0016, .0042}; } ar_put(m, k, s, 17, ARM_BOX, ARM_GUNMETAL, 3, 0, AR_Q0, si_v(0, 0, 0));
    ArS g[9]; for (int i = 0; i < 9; i++) { const double t = i / 8.0; g[i] = (ArS){y - 0.004 + 0.006 * t * t, z + r * 0.78 * t, .0022 - .0008 * t, .0032}; } ar_put(m, k, g, 9, ARM_BOX, ARM_GUNMETAL, 3, 0, AR_Q0, si_v(0, 0, 0));
}
static void gn_grip(SiModel *m, const ObLook *k, int mat, double top, double len, double a, double b) {      /* punho: secao oval, cheio no meio, inclinado para tras */
    const ArS s[] = {{0, 0, a * 1.02, b * 0.92}, {len * .2, .0005, a, b}, {len * .5, -.0010, a * 1.03, b * 1.03}, {len * .8, 0, a * 1.02, b}, {len - .002, .0010, a * 1.10, b * 1.02}, {len, .0010, a * 1.04, b * .94}}; ar_put(m, k, s, 6, ARM_OVAL, mat, 1, 0, GN_UP(.57), si_v(0, .009, top));
}
static void gn_pistol(SiModel *m, const ObLook *k) {
    gn_grip(m, k, ARM_POLYMER, -.030, .098, .0205, .0148); gn_box(m, k, ARM_POLYMER, -.036, .122, -.043, -.026, .0118); gn_box(m, k, ARM_GUNMETAL, -.046, .134, -.068, -.0425, .0126); gn_tube(m, k, ARM_STEEL, .10, .1365, -.057, .0072, .0046);
    for (int i = 0; i < 7; i++) gn_box(m, k, ARM_GUNMETAL, -.041 + .0045 * i, -.0388 + .0045 * i, -.0655, -.0455, .0133);      /* ranhuras para puxar */
    gn_box(m, k, ARM_GUNMETAL, .124, .129, -.0715, -.067, .0015); gn_box(m, k, ARM_GUNMETAL, -.040, -.035, -.0715, -.067, .0060); gn_trigger(m, k, .046, -.027, .021); gn_box(m, k, ARM_GUNMETAL, .012, .020, -.049, -.045, .0135);
    { const ArS s[] = {{.096, .001, .0205, .0140}, {.0985, .001, .0220, .0146}, {.103, .001, .0215, .0142}}; ar_put(m, k, s, 3, ARM_OVAL, ARM_GUNMETAL, 0, 0, GN_UP(.57), si_v(0, .009, -.030)); }      /* fundo do carregador */
}
static void gn_revolver(SiModel *m, const ObLook *k) {
    { ArS s[13]; for (int i = 0; i < 13; i++) { const double t = i / 12.0; s[i] = (ArS){.012 - .010 * sin(t * GEO_PI * .8) - .034 * t * t, -.030 + .100 * t, ob_mix(.0165, .0215, t * t), .0138 + .0022 * sin(t * GEO_PI)}; } ar_put(m, k, s, 13, ARM_OVAL, ARM_DARKWOOD, 3, 0, AR_Q0, si_v(0, 0, 0)); }
    gn_box(m, k, ARM_GUNMETAL, -.018, .020, -.066, -.022, .0088); gn_box(m, k, ARM_GUNMETAL, .015, .070, -.071, -.0655, .0078); gn_box(m, k, ARM_GUNMETAL, .060, .074, -.070, -.026, .0085); gn_box(m, k, ARM_GUNMETAL, .010, .070, -.031, -.024, .0085);
    { ArS s[] = {{.0205, -.047, .0165, .0165}, {.0225, -.047, .0185, .0185}, {.052, -.047, .0185, .0185}, {.0585, -.047, .0170, .0170}}; ar_put(m, k, s, 4, ARM_OVAL, ARM_GUNMETAL, 0, 0, AR_Q0, si_v(0, 0, 0)); for (int i = 0; i < 6; i++) { const double t = GEO_PI * (i + .5) / 3; const ArS f[] = {{.036, 0, .0012, .0020}, {.040, 0, .0024, .0040}, {.0588, 0, .0026, .0042}}; ar_put(m, k, f, 3, ARM_OVAL, ARM_IRON, 1, 0, AR_Q0, si_v(.0178 * cos(t), 0, -.047 + .0178 * sin(t))); } }      /* tambor com seis canais */
    gn_tube(m, k, ARM_GUNMETAL, .068, .176, -.058, .0088, .0048); gn_box(m, k, ARM_GUNMETAL, .072, .150, -.050, -.040, .0050); gn_box(m, k, ARM_GUNMETAL, .160, .174, -.0725, -.065, .0016);
    { ArS s[9]; for (int i = 0; i < 9; i++) { const double t = i / 8.0; s[i] = (ArS){-.016 - .014 * t, -.060 - .016 * sin(t * 2.2), .0040 - .0012 * t, .0036}; } ar_put(m, k, s, 9, ARM_BOX, ARM_STEEL, 3, 0, AR_Q0, si_v(0, 0, 0)); } gn_trigger(m, k, .044, -.026, .020);
}
static void gn_mag(SiModel *m, const ObLook *k, double y, double z, double len, double a, double b, double curve) {      /* carregador, para baixo, com a curva para a frente */
    ArS s[13]; for (int i = 0; i < 13; i++) { const double t = i / 12.0; s[i] = (ArS){y + curve * t * t, z + len * t, a * (i == 12 ? 1.08 : 1), b * (i == 12 ? 1.08 : 1)}; } ar_put(m, k, s, 13, ARM_BOX, ARM_GUNMETAL, 3, 0, AR_Q0, si_v(0, 0, 0));
}
static void gn_rail(SiModel *m, const ObLook *k, double y0, double y1, double z) { for (double y = y0; y < y1; y += .0105) gn_box(m, k, ARM_GUNMETAL, y, y + .0055, z - .0045, z, .0100); }
static void gn_rifle(SiModel *m, const ObLook *k) {
    const SiV O = {0, 0, 0}; gn_grip(m, k, ARM_POLYMER, -.030, .100, .0190, .0140); gn_box(m, k, ARM_POLYMER, -.055, .135, -.052, -.024, .0150); gn_box(m, k, ARM_GUNMETAL, -.060, .165, -.083, -.050, .0165); gn_trigger(m, k, .042, -.026, .021); gn_mag(m, k, .098, -.028, .165, .0290, .0120, .032);
    GN(ARM_OVAL, ARM_POLYMER, {.160, -.058, .0190, .0190}, {.166, -.058, .0265, .0225}, {.20, -.056, .0262, .0222}, {.35, -.056, .0245, .0215}, {.360, -.058, .0225, .0200}, {.362, -.060, .0140, .0140}); for (int i = 0; i < 8; i++) for (int e = -1; e < 2; e += 2) { const ArS s[] = {{.180 + .021 * i, -.066, .0040, .0010}, {.192 + .021 * i, -.066, .0040, .0010}}; ar_put(m, k, s, 2, ARM_OVAL, ARM_GUNMETAL, 0, 0, AR_Q0, si_v(e * .0205, 0, 0)); }
    gn_tube(m, k, ARM_GUNMETAL, .355, .500, -.066, .0078, 0); gn_tube(m, k, ARM_GUNMETAL, .490, .535, -.066, .0112, .0045); gn_rail(m, k, -.050, .160, -.083); gn_box(m, k, ARM_GUNMETAL, .395, .412, -.106, -.066, .0035); gn_tube(m, k, ARM_GUNMETAL, .388, .420, -.072, .0115, 0); gn_box(m, k, ARM_GUNMETAL, -.030, -.012, -.108, -.086, .0085);
    gn_tube(m, k, ARM_GUNMETAL, -.160, -.055, -.062, .0145, 0); GN(ARM_BOX, ARM_POLYMER, {-.300, -.046, .0560, .0165}, {-.296, -.046, .0580, .0180}, {-.240, -.050, .0460, .0185}, {-.180, -.058, .0260, .0190}, {-.110, -.062, .0200, .0185}, {-.100, -.062, .0170, .0165}); GN(ARM_BOX, ARM_RUBBER, {-.312, -.046, .0550, .0160}, {-.308, -.046, .0580, .0182}, {-.300, -.046, .0580, .0182}, {-.299, -.046, .0520, .0150});
}
static void gn_shotgun(SiModel *m, const ObLook *k) {
    const SiV O = {0, 0, 0}; gn_grip(m, k, ARM_DARKWOOD, -.034, .092, .0195, .0145); gn_box(m, k, ARM_GUNMETAL, -.060, .155, -.084, -.028, .0170); gn_trigger(m, k, .042, -.030, .021); gn_tube(m, k, ARM_GUNMETAL, .150, .600, -.074, .0112, .0085); gn_tube(m, k, ARM_GUNMETAL, .150, .500, -.049, .0118, 0); gn_box(m, k, ARM_BRASS, .590, .594, -.089, -.084, .0014); gn_box(m, k, ARM_GUNMETAL, .478, .490, -.078, -.044, .0130);
    AR(ARM_OVAL, ARM_DARKWOOD, 1, 0, AR_Q0, O, {.195, -.050, .0190, .0190}, {.200, -.050, .0215, .0215}, {.225, -.051, .0235, .0235}, {.310, -.051, .0235, .0235}, {.335, -.050, .0215, .0215}, {.340, -.050, .0185, .0185}); for (int i = 0; i < 9; i++) gn_tube(m, k, ARM_DARKWOOD, .222 + .0105 * i, .2275 + .0105 * i, -.051, .0242, 0);
    AR(ARM_OVAL, ARM_DARKWOOD, 1, 0, AR_Q0, O, {-.325, -.030, .0600, .0190}, {-.30, -.032, .0600, .0215}, {-.22, -.042, .0440, .0210}, {-.12, -.056, .0260, .0185}, {-.055, -.058, .0250, .0165}); GN(ARM_OVAL, ARM_RUBBER, {-.342, -.029, .0580, .0190}, {-.338, -.029, .0605, .0208}, {-.324, -.030, .0605, .0208}, {-.323, -.030, .0560, .0180});
}
static void gn_machinegun(SiModel *m, const ObLook *k) {
    const SiV O = {0, 0, 0}; gn_grip(m, k, ARM_POLYMER, -.032, .100, .0195, .0145); gn_box(m, k, ARM_GUNMETAL, -.075, .190, -.096, -.030, .0205); gn_box(m, k, ARM_GUNMETAL, -.060, .125, -.106, -.094, .0180); gn_trigger(m, k, .043, -.031, .021); gn_box(m, k, ARM_POLYMER, .070, .165, -.034, .098, .0380); gn_box(m, k, ARM_GUNMETAL, .066, .169, -.040, -.032, .0400);
    GN(ARM_OVAL, ARM_POLYMER, {.185, -.056, .0200, .0190}, {.192, -.055, .0265, .0225}, {.340, -.055, .0255, .0220}, {.350, -.056, .0205, .0190}); gn_tube(m, k, ARM_GUNMETAL, .180, .625, -.080, .0118, 0); for (int i = 0; i < 10; i++) gn_tube(m, k, ARM_GUNMETAL, .365 + .016 * i, .372 + .016 * i, -.080, .0165, 0); gn_tube(m, k, ARM_GUNMETAL, .610, .665, -.080, .0150, .0055); gn_tube(m, k, ARM_GUNMETAL, .345, .540, -.055, .0070, 0); gn_box(m, k, ARM_GUNMETAL, .572, .586, -.122, -.080, .0035);
    for (int e = -1; e < 2; e += 2) { const ArS s[] = {{0, 0, .0042, .0042}, {.215, 0, .0042, .0042}, {.220, 0, .0090, .0110}, {.232, 0, .0090, .0110}}; ar_put(m, k, s, 4, ARM_OVAL, ARM_GUNMETAL, 0, 0, si_qmul(si_qaxis(si_v(0, 0, 1), GEO_PI + e * .035), AR_Q0), si_v(e * .017, .560, -.048)); }      /* bipe dobrado */
    { ArS s[15]; for (int i = 0; i < 15; i++) { const double t = GEO_PI * i / 14; s[i] = (ArS){.150 - .055 * cos(t), -.104 - .034 * pow(sin(t), .6), .0040, .0065}; } ar_put(m, k, s, 15, ARM_OVAL, ARM_POLYMER, 3, 0, AR_Q0, O); }      /* alca */
    GN(ARM_BOX, ARM_POLYMER, {-.330, -.046, .0600, .0180}, {-.325, -.046, .0620, .0200}, {-.26, -.050, .0500, .0205}, {-.17, -.060, .0320, .0200}, {-.080, -.064, .0290, .0195}, {-.074, -.064, .0260, .0170}); GN(ARM_BOX, ARM_RUBBER, {-.342, -.046, .0590, .0180}, {-.338, -.046, .0620, .0202}, {-.329, -.046, .0620, .0202}, {-.328, -.046, .0560, .0170});
}
/* ---- barra de musculacao e raquete: o mesmo sistema. A barra corre em +Y e a mao direita segura na origem; mid: onde fica o meio dela ---- */
static void gn_barbell(SiModel *m, const ObLook *k, double mid) {
    const SiV O = {0, mid, 0}; for (int e = -1; e < 2; e += 2) { const SiQ q = e > 0 ? AR_Q0 : si_qaxis(si_v(0, 0, 1), GEO_PI);
        AR(ARM_OVAL, ARM_STEEL, 0, 0, q, O, {0, 0, .0140, .0140}, {.655, 0, .0140, .0140}); AR(ARM_OVAL, ARM_STEEL, 0, 0, q, O, {.655, 0, .0300, .0300}, {.675, 0, .0300, .0300}, {.675, 0, .0250, .0250}, {.985, 0, .0250, .0250}, {.990, 0, .0225, .0225});
        AR(ARM_OVAL, ARM_RUBBER, 0, 0, q, O, {.680, 0, .2150, .2150}, {.684, 0, .2250, .2250}, {.726, 0, .2250, .2250}, {.730, 0, .2150, .2150}, {.730, 0, .1700, .1700}, {.724, 0, .1600, .1600}, {.724, 0, .0600, .0600}, {.730, 0, .0550, .0550}); AR(ARM_OVAL, ARM_RUBBER, 0, 0, q, O, {.734, 0, .1600, .1600}, {.737, 0, .1680, .1680}, {.764, 0, .1680, .1680}, {.767, 0, .1600, .1600}); AR(ARM_OVAL, ARM_IRON, 0, 0, q, O, {.770, 0, .0360, .0360}, {.800, 0, .0360, .0360}); }
}
static void gn_racket(SiModel *m, const ObLook *k) {
    const SiV O = {0, 0, 0}; AR(ARM_OVAL, ARM_LEATHER, 1, 0, AR_Q0, O, {-.095, 0, .0195, .0175}, {-.085, 0, .0175, .0155}, {.09, 0, .0165, .0148}, {.110, 0, .0150, .0135}); for (int e = -1; e < 2; e += 2) { ArS s[7]; for (int i = 0; i < 7; i++) { const double t = i / 6.0; s[i] = (ArS){.105 + .135 * t, e * (.004 + .064 * t * t), .0065, .0095}; } ar_put(m, k, s, 7, ARM_OVAL, ARM_GUNMETAL, 3, 0, AR_Q0, O); }
    { ArS s[33]; for (int i = 0; i < 33; i++) { const double t = -GEO_PI / 2 + 2 * GEO_PI * i / 32; s[i] = (ArS){.385 + .172 * sin(t), .132 * cos(t), .0060, .0105}; } ar_put(m, k, s, 33, ARM_OVAL, ARM_GUNMETAL, 3, 0, AR_Q0, O); }
    for (int i = -7; i < 8; i++) { const double z = i * .0165, h = .170 * sqrt(si_max(0, 1 - pow(z / .131, 2))); if (h < .02) continue; const ArS s[] = {{.385 - h, z, .0008, .0008}, {.385 + h, z, .0008, .0008}}; ar_put(m, k, s, 2, ARM_OVAL, ARM_CORD, 0, 0, AR_Q0, O); } for (int i = -9; i < 10; i++) { const double y = i * .0175, h = .130 * sqrt(si_max(0, 1 - pow(y / .171, 2))); if (h < .02) continue; const ArS s[] = {{-h, 0, .0008, .0008}, {h, 0, .0008, .0008}}; ar_put(m, k, s, 2, ARM_OVAL, ARM_CORD, 0, 0, AR_X90, si_v(.0012, .385 + y, 0)); }
}
#undef GN
