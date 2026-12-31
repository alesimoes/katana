/* ---------- studio/horse/coat.c: pelagem, marcas brancas e texturas ----------
 * A cor e uma funcao do lugar no corpo em repouso, entao nao ha emenda entre os recortes da textura. Cores em sRGB, como na imagem. */
typedef struct { const char *name, *words; float body[3], low[3], point[3], mane[3], hoof[3]; float legs, dapple, sooty, muzzle; int pattern; } HzCoat;      /* point: extremidades (pernas, orelhas); legs: ate onde sobem, 0 = nao tem; pattern: 1 malhado, 2 pintado na garupa */
#define C3(h) {((h) >> 16) / 255.f, ((h) >> 8 & 255) / 255.f, ((h) & 255) / 255.f}
static const HzCoat HZ_COATS[] = {
    {"bay", "castanho|baio-escuro|zaino", C3(0x74401F), C3(0x9A6235), C3(0x17110E), C3(0x14100E), C3(0x2C2723), 0.62f, 0.10f, 0.35f, 0.75f, 0},
    {"dark_bay", "castanho-escuro|marrom-escuro", C3(0x3E2417), C3(0x6B4024), C3(0x120E0C), C3(0x100D0C), C3(0x2A2522), 0.70f, 0.08f, 0.55f, 0.65f, 0},
    {"chestnut", "alazao|alaza|ruivo|ruiva|avermelhado|vermelho|vermelha|marrom|brown|sorrel", C3(0x8A4420), C3(0xA9683A), C3(0x7C3B1B), C3(0x7E3F1E), C3(0x6B5A48), 0, 0.06f, 0.25f, 0.30f, 0},
    {"black", "preto|preta|negro|negra|murzelo|murzela", C3(0x1B1816), C3(0x2A231F), C3(0x110F0E), C3(0x0E0D0D), C3(0x24211F), 0.6f, 0.05f, 0.1f, 0.2f, 0},
    {"gray", "tordilho|tordilha|cinza|rodado|grey", C3(0xA7A6A3), C3(0xC4C2BD), C3(0x4B4947), C3(0x6E6C6A), C3(0x37332F), 0.55f, 0.75f, 0.15f, 0.8f, 0},
    {"white", "branco|branca", C3(0xDEDAD1), C3(0xE6E2DA), C3(0xD4CEC4), C3(0xE6E2D8), C3(0x7A6D5C), 0, 0.02f, 0.05f, 0.7f, 0},
    {"palomino", "palomino|palomina|dourado|dourada|amarilho|amarilha|loiro|loira|golden", C3(0xB98343), C3(0xD0A468), C3(0xC08E50), C3(0xE4D9BF), C3(0x6B5A48), 0, 0.06f, 0.2f, 0.35f, 0},
    {"buckskin", "baio|baia|bege|areia", C3(0xB58E57), C3(0xC9A872), C3(0x1C1613), C3(0x16110F), C3(0x2C2723), 0.6f, 0.12f, 0.35f, 0.75f, 0},
    {"dun", "lobuno|lobuna|gateado|gateada|rato", C3(0x8E7B66), C3(0xA6947E), C3(0x2A221D), C3(0x231C19), C3(0x2C2723), 0.58f, 0.04f, 0.2f, 0.7f, 0},
    {"pinto", "malhado|malhada|pampa|manchado|manchada|paint|spotted", C3(0x6E3A1D), C3(0x8A5530), C3(0x6E3A1D), C3(0x2A1A12), C3(0x6B5A48), 0, 0.03f, 0.2f, 0.4f, 1},
    {"appaloosa", "appaloosa|pintado|pintada|pintas", C3(0x7A4526), C3(0x935C38), C3(0x4A2A19), C3(0x2E1C14), C3(0x5A4C40), 0.4f, 0.03f, 0.25f, 0.5f, 2} };
#undef C3
#define HZ_NCOAT ((int)(sizeof HZ_COATS / sizeof *HZ_COATS))
static uint32_t hz_h3(int x, int y, int z) { uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)z * 2147483647u + 0x9E3779B9u; h = (h ^ h >> 13) * 1274126177u; return h ^ h >> 16; }
static double hz_n1(double x, double y, double z) {      /* ruido de valor, 0 a 1 */
    const int i = (int)floor(x), j = (int)floor(y), k = (int)floor(z); double u = x - i, v = y - j, w = z - k, s = 0; u = u * u * (3 - 2 * u); v = v * v * (3 - 2 * v); w = w * w * (3 - 2 * w);
    for (int q = 0; q < 8; q++) s += (hz_h3(i + (q & 1), j + (q >> 1 & 1), k + (q >> 2)) & 0xFFFF) / 65535.0 * (q & 1 ? u : 1 - u) * (q & 2 ? v : 1 - v) * (q & 4 ? w : 1 - w); return s;
}
static double hz_fbm(GV3 p, double k, int o) { double s = 0, a = 0.5, t = 0; for (int i = 0; i < o; i++) { s += a * hz_n1(p.x * k, p.y * k, p.z * k); t += a; a *= 0.5; k *= 2.03; } return s / t; }
static double hz_cell(GV3 p, double k, double *id) {      /* distancia ao centro da celula mais perto e a da segunda (Worley) */
    p = gv_mul(p, k); const int i = (int)floor(p.x), j = (int)floor(p.y), q = (int)floor(p.z); double a = 9, b = 9; *id = 0; for (int x = -1; x < 2; x++) for (int y = -1; y < 2; y++) for (int z = -1; z < 2; z++) { const uint32_t h = hz_h3(i + x, j + y, q + z); const double dx = i + x + (h & 1023) / 1023.0 - p.x, dy = j + y + (h >> 10 & 1023) / 1023.0 - p.y, dz = q + z + (h >> 20 & 1023) / 1023.0 - p.z, d = sqrt(dx * dx + dy * dy + dz * dz); if (d < a) { b = a; a = d; *id = (h >> 5 & 255) / 255.0; } else if (d < b) b = d; } return a < b ? a / (b + 1e-9) : 1;
}
static void hz_mixc(double *c, const float *b, double t) { t = geo_clamp(t, 0, 1); for (int k = 0; k < 3; k++) c[k] += (b[k] - c[k]) * t; }
/* para onde o pelo deita */
static GV3 hz_flow(const HzField *f, GV3 p, GV3 n) {
    GV3 d; const double k = f->head, y = (p.y - HZ_HY) / k, z = (p.z - HZ_HZ) / k, s = -HZ_HA * y + HZ_HB * z; if (z > -0.03 && p.y > 1.3 && s > 0.0) d = gv(0, -HZ_HA * 0.6 - 0.2, HZ_HB * 0.3 - 0.5); else if (p.y < 0.85) d = gv(0, -1, -0.12); else if (p.z > 0.55) d = gv(0, -0.75, -0.75); else d = gv(0, -0.40 - 0.5 * hz_step(1.2, 0.85, p.y), -1);
    d = gv_mad(d, n, -gv_dot(d, n)); return gv_len(d) < 1e-3 ? gv_perp(n) : gv_norm(d);
}
typedef struct { const HzCoat *coat; float body[3], hair[3]; int own, hairown, face; double socks[4]; unsigned seed; } HzLook;      /* own: a cor do corpo veio do pedido; face: 0 nada, 1 estrela, 2 faixa, 3 frente aberta, 4 estrela e focinho; socks: altura do branco em cada pata (dianteiras E, D, traseiras E, D) */
/* cor, rugosidade do ponto p (corpo de referencia) */
static void hz_color(const HzField *f, const HzLook *l, GV3 p, GV3 n, double *c, double *rough) {
    const HzCoat *k = l->coat; const float *body = l->own ? l->body : k->body; for (int i = 0; i < 3; i++) c[i] = body[i]; *rough = 0.62; const GV3 q = gv_add(p, gv(l->seed % 97 * 3.1, l->seed % 89 * 2.3, l->seed % 83 * 1.7)); float low[3]; for (int i = 0; i < 3; i++) low[i] = l->own ? (float)fmin(1, body[i] * 1.22 + 0.02) : k->low[i];
    const double hs = -HZ_HA * (p.y - HZ_HY) / f->head + HZ_HB * (p.z - HZ_HZ) / f->head, hh = HZ_HB * (p.y - HZ_HY) / f->head + HZ_HA * (p.z - HZ_HZ) / f->head, big = hz_fbm(q, 3.1, 3), mid = hz_fbm(q, 14, 3); const int ear = p.y > 2.03 && p.z > 0.98, hd = (p.y > 1.38 && p.z > 1.0 && hs > -0.06) || ear; const double hf = ear ? 1 : hz_step(0.94, 1.10, p.z) * hz_step(1.40, 1.55, p.y);      /* hf: cabeca, sem linha na passagem */
    /* barriga, virilha e axila mais claras; dorso mais escuro */
    const double under = hz_step(0.55, 0.88, p.y) * hz_step(1.16, 0.90, p.y + 0.10 * (big - 0.5)) * hz_step(0.4, -0.5, n.y); hz_mixc(c, low, 0.75 * under + 0.35 * hz_step(0.60, 0.40, big)); const double top = hz_step(1.25, 1.60, p.y) * (1 - 0.7 * hf) * k->sooty; for (int i = 0; i < 3; i++) c[i] *= 1 - 0.45 * top * (0.6 + 0.8 * (mid - 0.3)); for (int i = 0; i < 3; i++) c[i] *= 0.93 + 0.14 * mid;
    if (k->dapple > 0.02 && !hd) { double id; const double e = hz_cell(gv_add(q, gv_mul(gv(mid, big, mid), 0.03)), 17, &id), w = k->dapple * hz_step(0.75, 1.0, p.y) * hz_step(0.95, 0.6, fabs(p.z) * 0.8) * (0.5 + 0.8 * big); const double dk = hz_step(0.30, 1.0, e); for (int i = 0; i < 3; i++) c[i] = c[i] * (1 + w * (0.10 - 0.36 * dk)); }
    if (k->pattern == 2 && p.z < 0.1 && !hd) { static const float W[3] = {0.88f, 0.86f, 0.82f}; const double w = hz_step(0.05, -0.30, p.z + 0.35 * (big - 0.5)) * hz_step(0.95, 1.15, p.y); double id; const double e = hz_cell(q, 13, &id); hz_mixc(c, W, w * hz_step(0.42, 0.55, e + 0.2 * id)); }
    if (k->legs > 0 && p.y < 0.98) { const double r = k->legs + 0.12 * (big - 0.5) + 0.05 * (mid - 0.5); hz_mixc(c, k->point, hz_step(r + 0.10, r - 0.12, p.y)); }
    if (hd) { hz_mixc(c, k->point, k->legs > 0 && ear ? 0.85 * hz_step(2.12, 2.20, p.y + 0.02 * (mid - 0.5)) : 0); const double mz = hz_step(0.44, 0.585, hs + 0.05 * (mid - 0.5)); static const float D[3] = {0.13f, 0.115f, 0.11f}; hz_mixc(c, D, k->muzzle * mz); *rough = 0.62 - 0.12 * mz; }
    if (k->name[0] == 'd' && k->name[1] == 'u' && p.y > 1.4 && !hd && p.z < 0.5) hz_mixc(c, k->point, 0.85 * hz_step(0.026, 0.014, fabs(p.x) + 0.01 * (mid - 0.5)));      /* listra do dorso */
    /* branco: manchas do malhado, cara e calcados */
    static const float W[3] = {0.90f, 0.885f, 0.855f}, PK[3] = {0.71f, 0.53f, 0.49f}; double wh = 0; const double ed = 0.055 * (mid - 0.5);
    if (k->pattern == 1) wh = hz_step(0.485, 0.505, hz_fbm(gv_add(q, gv(0.3, 0.1, 0)), 2.1, 3) + 0.10 * hz_step(0.8, 0.4, p.y)) * (1 - hf);
    if (hd && l->face && hh > -0.02) { const double x = fabs(p.x) + ed * 0.5, dorsal = hz_step(0.030, 0.050, hh); double w = 0; if (l->face == 1 || l->face == 4) w = hz_step(0.030, 0.024, hypot(x, (hs - 0.17) * 0.75) + ed * 0.4); if (l->face == 2) w = hz_step(0.017, 0.012, x + 0.006 * sin(hs * 30)) * hz_step(0.10, 0.14, hs) * hz_step(0.50, 0.46, hs); if (l->face == 3) w = hz_step(0.044, 0.037, x) * hz_step(0.09, 0.13, hs); if (l->face == 4) w = fmax(w, hz_step(0.030, 0.024, hypot(x, hs - 0.565))); wh = fmax(wh, w * dorsal); }
    if (p.y < 0.75) { const double s = l->socks[(p.z < 0 ? 2 : 0) + (p.x < 0)]; if (s > 0) wh = fmax(wh, hz_step(s + 0.006, s - 0.006, p.y + ed)); } hz_mixc(c, W, wh * 0.97); if (hd && wh > 0.5 && hs > 0.53) hz_mixc(c, PK, 0.75);
    if (hd) {      /* pele nua: narina, labios, volta do olho, dentro da orelha */
        const double k2 = f->head, no = gv_dist(gv(fabs(p.x), p.y, p.z), hz_hd(f, 0.562, 0.010, 0.056)) / k2, ey = gv_dist(gv(fabs(p.x), p.y, p.z), hz_hd(f, 0.180, 0.036, 0.094)) / k2; static const float D[3] = {0.09f, 0.075f, 0.072f}; hz_mixc(c, D, hz_step(0.024, 0.010, no) * 0.9); hz_mixc(c, D, hz_step(0.040, 0.026, ey) * 0.85); if (hs > 0.50 && fabs(hh + 0.022) < 0.006) hz_mixc(c, D, 0.6); if (ear) hz_mixc(c, D, 0.45 * hz_step(0.15, 0.6, n.z) * hz_step(2.055, 2.13, p.y)); }
    if (!hd && p.y > 0.88 && p.y < 1.02 && fabs(p.x) < 0.06 && p.z < -0.45) { static const float D[3] = {0.12f, 0.10f, 0.095f}; hz_mixc(c, D, 0.5); }
    if (p.y < 0.099) {      /* casco: aneis de crescimento e coroa */
        const double s = l->socks[(p.z < 0 ? 2 : 0) + (p.x < 0)]; static const float LT[3] = {0.62f, 0.53f, 0.42f}; for (int i = 0; i < 3; i++) c[i] = k->hoof[i]; if (s > 0.12) hz_mixc(c, LT, 0.85); const double r = 0.90 + 0.14 * hz_n1(p.y * 170, 1.5, p.z < 0) + 0.10 * (hz_n1(p.x * 260, p.y * 14, p.z * 260) - 0.5); for (int i = 0; i < 3; i++) c[i] *= r * (n.y < -0.7 ? 0.6 : 1); *rough = 0.42; }
}

/* ---- imagem ---- */
typedef struct { uint8_t *base, *nrm, *orm; int size; } HzTex;
static void hz_png(CyBuf *o, const uint8_t *px, int w, int h, int ch) {
    const size_t row = (size_t)ch * w + 1; uint8_t *r = xalloc(row * h, 1); for (int y = 0; y < h; y++) { r[y * row] = y ? 2 : 0; for (size_t i = 0; i < row - 1; i++) r[y * row + 1 + i] = (uint8_t)(px[y * (row - 1) + i] - (y ? px[(y - 1) * (row - 1) + i] : 0)); }
    CyBuf z = {0}; cy_compress(&z, r, row * h, CYZ_ZLIB); free(r); uint8_t hd[13], b[4]; const char *ty[3] = {"IHDR", "IDAT", "IEND"}; for (int k = 0; k < 4; k++) { hd[k] = (uint8_t)(w >> (24 - 8 * k)); hd[4 + k] = (uint8_t)(h >> (24 - 8 * k)); } hd[8] = 8; hd[9] = ch == 4 ? 6 : 2; hd[10] = hd[11] = hd[12] = 0;
    cy_add(o, "\x89PNG\r\n\x1a\n", 8); for (int c = 0; c < 3; c++) { const uint8_t *d = c == 0 ? hd : z.p; const size_t n = c == 0 ? 13 : c == 1 ? z.n : 0; for (int k = 0; k < 4; k++) b[k] = (uint8_t)(n >> (24 - 8 * k)); cy_add(o, b, 4); const size_t at = o->n; cy_add(o, ty[c], 4); if (n) cy_add(o, d, n); const uint32_t crc = cy_crc32(0, o->p + at, n + 4, 0xEDB88320u); for (int k = 0; k < 4; k++) b[k] = (uint8_t)(crc >> (24 - 8 * k)); cy_add(o, b, 4); }
    cy_free(&z);
}
static int hz_image(SiModel *m, const uint8_t *px, int w, int h, int ch, const char *name) { CyBuf o = {0}; hz_png(&o, px, w, h, ch); return si_iadd(m, o.p, o.n, name); }
typedef struct { const HzField *f; const HzLook *l; const GeoMesh *g; const GV3 *n; int *tri, size; HzTex *t; } HzBake;
static void hz_bake_row(void *u, int y) {
    HzBake *b = (HzBake *)u; const int S = b->size; const GeoMesh *g = b->g; for (int x = 0; x < S; x++) {
        const int t = b->tri[(size_t)y * S + x]; if (t < 0) continue; const int *v = g->t[t]; const float (*q)[2] = (const float (*)[2])g->uv + 3 * t; const double X = (x + 0.5) / S, Y = (y + 0.5) / S, a = q[1][0] - q[0][0], c = q[2][0] - q[0][0], d = q[1][1] - q[0][1], e = q[2][1] - q[0][1], D = a * e - c * d; if (fabs(D) < 1e-16) continue;
        double s = ((X - q[0][0]) * e - (Y - q[0][1]) * c) / D, r = ((Y - q[0][1]) * a - (X - q[0][0]) * d) / D; const GV3 P0 = g->p[v[0]], e1 = gv_sub(g->p[v[1]], P0), e2 = gv_sub(g->p[v[2]], P0); GV3 p = gv_mad(gv_mad(P0, e1, s), e2, r); s = geo_clamp(s, 0, 1); r = geo_clamp(r, 0, 1);
        const GV3 N = gv_norm(gv_add(gv_add(gv_mul(b->n[v[0]], fmax(0, 1 - s - r)), gv_mul(b->n[v[1]], s)), gv_mul(b->n[v[2]], r))); p = gv_mad(p, N, -geo_clamp(hz_eval(b->f, p, NULL), -0.006, 0.006)); const GV3 G = hz_grad(b->f, p, 0.0025);
        const GV3 T0 = gv_mul(gv_sub(gv_mul(e1, e), gv_mul(e2, d)), 1 / D), T = gv_norm(gv_mad(T0, N, -gv_dot(T0, N))), BA0 = gv_mul(gv_sub(gv_mul(e2, a), gv_mul(e1, c)), 1 / D), BA1 = gv_cross(N, T), B = gv_dot(BA1, BA0) < 0 ? gv_mul(BA1, -1) : BA1;
        double col[3], ro; hz_color(b->f, b->l, p, G, col, &ro); GV3 nn = G; const int hoof = p.y < 0.099;
        if (!hoof) {      /* fios: riscos ao longo do pelo */
            const GV3 w = hz_flow(b->f, p, G), sd = gv_cross(G, w); const double A = gv_dot(p, sd), L = gv_dot(p, w), H = gv_dot(p, G), wob = 0.004 * hz_n1(p.x * 40, p.y * 40, p.z * 40), h0 = hz_n1((A + wob) * 330, L * 45, H * 60), h1 = hz_n1((A + wob) * 330 + 0.5, L * 45, H * 60), h2 = hz_n1((A + wob) * 700, L * 90, 7); nn = gv_norm(gv_mad(nn, sd, (h0 - h1) * 0.30)); const double m = 0.90 + 0.13 * h0 + 0.07 * h2; for (int k = 0; k < 3; k++) col[k] *= m; ro += 0.10 * (h0 - 0.5); }
        else { const double h0 = hz_n1(p.y * 170, 1.5, p.z < 0), h1 = hz_n1((p.y + 0.001) * 170, 1.5, p.z < 0); nn = gv_norm(gv_mad(nn, gv(0, 1, 0), (h0 - h1) * 0.5)); }
        const double ao1 = hz_eval(b->f, gv_mad(p, G, 0.03), NULL) / 0.03, ao2 = hz_eval(b->f, gv_mad(p, G, 0.10), NULL) / 0.10, ao = geo_clamp(0.15 + 0.55 * geo_clamp(ao1, 0, 1) + 0.40 * geo_clamp(ao2 * 1.15, 0, 1), 0.2, 1); for (int k = 0; k < 3; k++) col[k] *= 0.72 + 0.28 * ao;
        uint8_t *o = b->t->base + 3 * ((size_t)y * S + x), *z = b->t->nrm + 3 * ((size_t)y * S + x), *m = b->t->orm + 3 * ((size_t)y * S + x); const double tn[3] = {gv_dot(nn, T), -gv_dot(nn, B), fmax(0.05, gv_dot(nn, N))}; for (int k = 0; k < 3; k++) { o[k] = (uint8_t)(geo_clamp(col[k], 0, 1) * 255 + 0.5); z[k] = (uint8_t)(geo_clamp(tn[k] * 0.5 + 0.5, 0, 1) * 255 + 0.5); } m[0] = (uint8_t)(ao * 255); m[1] = (uint8_t)(geo_clamp(ro, 0.05, 1) * 255); m[2] = 0; }
}
/* pinta tudo; a borda de cada recorte cresce para a reducao de longe nao puxar o fundo */
static void hz_bake(const HzField *f, const HzLook *l, const GeoMesh *g, const GV3 *n, int S, HzTex *t) {
    t->size = S; const size_t N = (size_t)S * S; t->base = xalloc(N, 3); t->nrm = xalloc(N, 3); t->orm = xalloc(N, 3); int *tri = xalloc(N, sizeof *tri), *tr2 = xalloc(N, sizeof *tr2); for (size_t i = 0; i < N; i++) tri[i] = -1;
    for (int i = 0; i < g->nt; i++) { const float (*q)[2] = (const float (*)[2])g->uv + 3 * i; double x0 = 9, x1 = -9, y0 = 9, y1 = -9; for (int k = 0; k < 3; k++) { x0 = fmin(x0, q[k][0]); x1 = fmax(x1, q[k][0]); y0 = fmin(y0, q[k][1]); y1 = fmax(y1, q[k][1]); } const double D = (q[1][0] - q[0][0]) * (double)(q[2][1] - q[0][1]) - (q[2][0] - q[0][0]) * (double)(q[1][1] - q[0][1]); if (fabs(D) < 1e-16) continue;
        for (int y = (int)fmax(0, y0 * S - 1); y <= y1 * S + 1 && y < S; y++) for (int x = (int)fmax(0, x0 * S - 1); x <= x1 * S + 1 && x < S; x++) { const double X = (x + 0.5) / S, Y = (y + 0.5) / S, a = ((X - q[0][0]) * (q[2][1] - q[0][1]) - (Y - q[0][1]) * (q[2][0] - q[0][0])) / D, b = ((Y - q[0][1]) * (q[1][0] - q[0][0]) - (X - q[0][0]) * (q[1][1] - q[0][1])) / D; if (a >= -1e-6 && b >= -1e-6 && a + b <= 1 + 1e-6) tri[(size_t)y * S + x] = i; } }
    for (int r = 0; r < 3; r++) { memcpy(tr2, tri, N * sizeof *tri); for (int y = 1; y < S - 1; y++) for (int x = 1; x < S - 1; x++) { const size_t i = (size_t)y * S + x; if (tri[i] < 0) { const int a = tri[i - 1] >= 0 ? tri[i - 1] : tri[i + 1] >= 0 ? tri[i + 1] : tri[i - (size_t)S] >= 0 ? tri[i - (size_t)S] : tri[i + (size_t)S]; tr2[i] = a; } } int *x = tri; tri = tr2; tr2 = x; }
    double av[3] = {0, 0, 0}; size_t na = 0; HzBake b = {f, l, g, n, tri, S, t}; hz_par(hz_bake_row, &b, S); for (size_t i = 0; i < N; i += 7) if (tri[i] >= 0) { for (int k = 0; k < 3; k++) av[k] += t->base[3 * i + k]; na++; } for (size_t i = 0; i < N; i++) if (tri[i] < 0) { for (int k = 0; k < 3; k++) t->base[3 * i + k] = (uint8_t)(av[k] / (na + 1)); t->nrm[3 * i] = t->nrm[3 * i + 1] = 128; t->nrm[3 * i + 2] = 255; t->orm[3 * i] = 255; t->orm[3 * i + 1] = 158; } free(tri); free(tr2);
}
