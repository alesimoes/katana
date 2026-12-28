/* ---------- studio/mat/gen.c: geradores de padrao, todos periodicos no quadrado 0..1 (a textura repete sem emenda por construcao) ----------
 * Cada operacao do grafo tem prep (le os parametros uma vez, na thread que entrou) e row (enche as linhas y0..y1, em paralelo).
 * Coordenadas: u para a direita, v para baixo. Duas entradas opcionais (a, b) entortam o padrao: u += warp*(a-0.5), v += warp*(b-0.5). */
#define MTL_IN 6
typedef struct { char k[16], v[48]; } MtlKv;
typedef struct { char name[24], op[16]; int in[MTL_IN], nin; float cst[MTL_IN][3]; int cch[MTL_IN]; MtlKv kv[14]; int nkv, line; char *text; } MtlNode;      /* in: no anterior, ou -1 = constante em cst */
typedef struct MtlJob { const MtlNode *n; const MtlBuf *in[MTL_IN]; int nin; MtlBuf *o; int w, h; uint32_t seed; double k[16]; int i[10]; float *aux, *aux2; const uint8_t *img; } MtlJob;

static const char *mtl_ks(const MtlNode *n, const char *k, const char *d) { for (int i = 0; i < n->nkv; i++) if (!strcmp(n->kv[i].k, k)) return n->kv[i].v; return d; }
static double mtl_kf(const MtlNode *n, const char *k, double d, double lo, double hi) {
    const char *s = mtl_ks(n, k, NULL); if (!s) return d;
    char *e; const double v = strtod(s, &e);
    if (e == s || *e) { mtl_fail("line %d of the graph: %s=%s is not a number", n->line, k, s); mtl_next("write %s=%g", k, d); return d; }
    if (!(v >= lo && v <= hi)) { mtl_fail("line %d of the graph: %s=%s is outside %g to %g", n->line, k, s, lo, hi); mtl_next("write %s=%g", k, d); return d; }
    return v;
}
static int mtl_ki(const MtlNode *n, const char *k, int d, int lo, int hi) { return (int)floor(mtl_kf(n, k, d, lo, hi) + 0.5); }
static int mtl_kopt(const MtlNode *n, const char *k, const char *opts, int d) {      /* posicao da escolha em "a|b|c" */
    const char *s = mtl_ks(n, k, NULL); if (!s) return d;
    int i = 0; const size_t l = strlen(s);
    for (const char *p = opts; *p; i++) { const size_t m = strcspn(p, "|"); if (m == l && !memcmp(p, s, l)) return i; p += m; if (*p) p++; }
    mtl_fail("line %d of the graph: %s=%s is unknown", n->line, k, s); mtl_next("use one of %s=%s", k, opts);
    return d;
}
/* repeticoes por lado: scale=8 ou sx=4 sy=16 (sempre inteiras: e o que faz a borda casar) */
static void mtl_scale(MtlJob *j, int d) {
    const int s = mtl_ki(j->n, "scale", d, 1, 2048);
    j->i[0] = mtl_ki(j->n, "sx", s, 1, 2048); j->i[1] = mtl_ki(j->n, "sy", s, 1, 2048);
    j->k[15] = mtl_kf(j->n, "warp", 0.05, -2, 2);
}
static inline void mtl_uv(const MtlJob *j, int x, int y, double *u, double *v) {
    *u = (x + 0.5) / j->w; *v = (y + 0.5) / j->h;
    if (j->nin) { const size_t i = (size_t)y * (size_t)j->w + (size_t)x; *u += j->k[15] * (mtl_at(j->in[0], i, 0) - 0.5); if (j->nin > 1) *v += j->k[15] * (mtl_at(j->in[1], i, 0) - 0.5); }
}
#define MTL_EACH(j) for (int y = y0; y < y1; y++) for (int x = 0; x < (j)->w; x++)
#define MTL_OUT(j) (j)->o->p[((size_t)y * (size_t)(j)->w + (size_t)x) * (size_t)(j)->o->ch]

/* ruido de gradiente com periodo px, py; perto de -1..1 */
static float mtl_perlin(double x, double y, int px, int py, uint32_t s) {
    const double fx = floor(x), fy = floor(y); const float a = (float)(x - fx), b = (float)(y - fy);
    const int x0 = mtl_mod((int)fx, px), y0 = mtl_mod((int)fy, py), x1 = x0 + 1 < px ? x0 + 1 : 0, y1 = y0 + 1 < py ? y0 + 1 : 0;
    static const float G[16][2] = { {1,0},{.9238795f,.3826834f},{.7071068f,.7071068f},{.3826834f,.9238795f},{0,1},{-.3826834f,.9238795f},{-.7071068f,.7071068f},{-.9238795f,.3826834f},
                                    {-1,0},{-.9238795f,-.3826834f},{-.7071068f,-.7071068f},{-.3826834f,-.9238795f},{0,-1},{.3826834f,-.9238795f},{.7071068f,-.7071068f},{.9238795f,-.3826834f} };
#define MTL_G(ix, iy, dx, dy) (G[mtl_h((uint32_t)(ix), (uint32_t)(iy), s) & 15][0] * (dx) + G[mtl_h((uint32_t)(ix), (uint32_t)(iy), s) & 15][1] * (dy))
    const float n00 = MTL_G(x0, y0, a, b), n10 = MTL_G(x1, y0, a - 1, b), n01 = MTL_G(x0, y1, a, b - 1), n11 = MTL_G(x1, y1, a - 1, b - 1);
#undef MTL_G
    const float p = a * a * a * (a * (a * 6 - 15) + 10), q = b * b * b * (b * (b * 6 - 15) + 10);
    return ((n00 + (n10 - n00) * p) * (1 - q) + (n01 + (n11 - n01) * p) * q) * 1.5f;
}
/* soma de oitavas; tipo 0 fbm, 1 cristas (ridged), 2 bolhas (billow) */
static float mtl_fbm(double u, double v, int sx, int sy, int oct, double gain, int type, uint32_t s) {
    double a = 1, t = 0, n = 0;
    for (int o = 0; o < oct; o++) {
        float p = mtl_perlin(u * sx, v * sy, sx, sy, s + (uint32_t)o * 101u);
        p = type == 1 ? 1 - 2 * fabsf(p) : type == 2 ? 2 * fabsf(p) - 1 : p;
        t += a * p; n += a; a *= gain; sx *= 2; sy *= 2;
    }
    return mtl_sat((float)(0.5 + 0.5 * t / n * (type ? 1 : 1.25)));
}
static void op_noise_prep(MtlJob *j) { mtl_scale(j, 8); j->i[2] = mtl_ki(j->n, "octaves", 5, 1, 12); j->k[0] = mtl_kf(j->n, "gain", 0.5, 0.05, 1); j->i[3] = mtl_kopt(j->n, "type", "fbm|ridged|billow", 0); j->seed = mtl_h((uint32_t)j->i[0], (uint32_t)j->i[1], j->seed); }
static void op_noise_row(MtlJob *j, int y0, int y1) {
    /* oitava mais fina que dois pontos so viraria chiado: fica de fora */
    int o = j->i[2]; while (o > 1 && (j->i[0] << (o - 1) > j->w / 2 || j->i[1] << (o - 1) > j->h / 2)) o--;
    MTL_EACH(j) { double u, v; mtl_uv(j, x, y, &u, &v); MTL_OUT(j) = mtl_fbm(u, v, j->i[0], j->i[1], o, j->k[0], j->i[3], j->seed); }
}
static void op_white_prep(MtlJob *j) { (void)j; }
static void op_white_row(MtlJob *j, int y0, int y1) { MTL_EACH(j) MTL_OUT(j) = mtl_r((uint32_t)x, (uint32_t)y, j->seed); }

/* celulas (Worley/Voronoi): f1 distancia ao centro, edge distancia ate a divisa, id sorteio por celula, cone 1 no centro */
static void op_cells_prep(MtlJob *j) { mtl_scale(j, 8); j->k[0] = mtl_kf(j->n, "jitter", 1, 0, 1); j->i[2] = mtl_kopt(j->n, "out", "f1|edge|id|cone", 0); }
static void op_cells_row(MtlJob *j, int y0, int y1) {
    const int sx = j->i[0], sy = j->i[1]; const double jt = j->k[0];      /* distancia medida em celulas: sx != sy da celulas esticadas (casca de arvore) */
    MTL_EACH(j) {
        double u, v; mtl_uv(j, x, y, &u, &v); u *= sx; v *= sy;
        const int cx = (int)floor(u), cy = (int)floor(v); const double fu = u - cx, fv = v - cy;
        double best = 1e9, bx = 0, by = 0; int gx = 0, gy = 0;
        for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++) {
            const uint32_t h = mtl_h((uint32_t)mtl_mod(cx + dx, sx), (uint32_t)mtl_mod(cy + dy, sy), j->seed);
            const double px = dx + 0.5 + jt * ((h & 0xFFFF) / 65536.0 - 0.5) - fu, py = dy + 0.5 + jt * ((h >> 16) / 65536.0 - 0.5) - fv, d = px * px + py * py;
            if (d < best) { best = d; bx = px; by = py; gx = dx; gy = dy; }
        }
        float r;
        if (j->i[2] == 2) r = mtl_r((uint32_t)mtl_mod(cx + gx, sx), (uint32_t)mtl_mod(cy + gy, sy), j->seed ^ 0x5bd1e995u);
        else if (j->i[2] == 1) {
            double e = 1e9;
            for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++) {
                const uint32_t h = mtl_h((uint32_t)mtl_mod(cx + gx + dx, sx), (uint32_t)mtl_mod(cy + gy + dy, sy), j->seed);
                const double px = gx + dx + 0.5 + jt * ((h & 0xFFFF) / 65536.0 - 0.5) - fu, py = gy + dy + 0.5 + jt * ((h >> 16) / 65536.0 - 0.5) - fv, qx = px - bx, qy = py - by, l = sqrt(qx * qx + qy * qy);
                if (l > 1e-6) { const double d = ((px + bx) * qx + (py + by) * qy) * 0.5 / l; if (d < e) e = d; }
            }
            r = mtl_sat((float)(e * 2));
        } else r = j->i[2] == 3 ? mtl_sat((float)(1 - sqrt(best) * 1.4)) : mtl_sat((float)sqrt(best));
        MTL_OUT(j) = r;
    }
}

/* tijolos, tabuas e ladrilhos: distancia ate a junta em fracao do lado da textura */
static void op_bricks_prep(MtlJob *j) {
    mtl_scale(j, 4); j->i[0] = mtl_ki(j->n, "cols", 4, 1, 512); j->i[1] = mtl_ki(j->n, "rows", 8, 1, 512);
    j->k[0] = mtl_kf(j->n, "gap", 0.01, 0, 0.5); j->k[1] = mtl_kf(j->n, "bevel", 0.01, 0, 0.5); j->k[2] = mtl_kf(j->n, "round", 0, 0, 0.5);
    j->i[2] = mtl_kopt(j->n, "out", "height|id|u|v", 0); j->i[4] = mtl_kopt(j->n, "dir", "h|v", 0); const char *s = mtl_ks(j->n, "shift", "0.5"); j->i[3] = !strcmp(s, "random"); j->k[3] = j->i[3] ? 0 : mtl_kf(j->n, "shift", 0.5, 0, 1);
    if (!j->i[3]) { const double t = j->k[3] * j->i[1]; if (fabs(t - floor(t + 0.5)) > 1e-6) { mtl_fail("line %d of the graph: rows=%d with shift=%g does not repeat (rows*shift must be whole)", j->n->line, j->i[1], j->k[3]); mtl_next("write rows=%d", j->i[1] + 1); } }
}
static void op_bricks_row(MtlJob *j, int y0, int y1) {
    const int nc = j->i[0], nr = j->i[1];
    MTL_EACH(j) {
        double u, v; mtl_uv(j, x, y, &u, &v);
        if (j->i[4]) { const double t = u; u = v; v = t; }      /* dir=v: fileiras em pe (tabuas) */
        const double fy = v * nr; const int r = (int)floor(fy), rr = mtl_mod(r, nr);
        const double fx = u * nc + (j->i[3] ? mtl_r((uint32_t)rr, 77, j->seed) : j->k[3] * r); const int c = (int)floor(fx);
        const double a = fx - c, b = fy - r, dx = fmin(a, 1 - a) / nc, dy = fmin(b, 1 - b) / nr, rd = j->k[2] + 1e-9, g = j->k[0] * 0.5;
        /* canto arredondado: distancia de retangulo com raio */
        const double qx = rd - (dx - g), qy = rd - (dy - g), d = rd - sqrt((qx > 0 ? qx * qx : 0) + (qy > 0 ? qy * qy : 0)) + (qx < 0 && qy < 0 ? fmin(-qx, -qy) : 0);
        const float id = mtl_r((uint32_t)mtl_mod(c, nc), (uint32_t)rr, j->seed);
        MTL_OUT(j) = j->i[2] == 0 ? (float)mtl_smooth(0, j->k[1] + 1e-9, d) : j->i[2] == 1 ? id : j->i[2] == 2 ? (float)a : (float)b;
    }
}

/* tecido: fios de verdade passando por cima e por baixo. O fio tem secao redonda e sobe ou desce conforme o ligamento */
static int mtl_over(int pat, int i, int k) {      /* 1 = o fio vertical (urdume) passa por cima no cruzamento (i, k) */
    switch (pat) { case 0: return (i + k) & 1; case 1: return mtl_mod(i - k, 4) < 2; case 2: return mtl_mod(i - k, 4) != 0; default: return mtl_mod(i * 2 - k, 5) != 0; }
}
static void op_weave_prep(MtlJob *j) {
    mtl_scale(j, 32); j->i[2] = mtl_kopt(j->n, "pattern", "plain|twill|denim|satin", 0); j->i[3] = mtl_kopt(j->n, "out", "height|id|warp|along", 0);
    j->k[0] = mtl_kf(j->n, "width", 0.9, 0.2, 1); j->k[1] = mtl_kf(j->n, "twist", 0, 0, 1); j->k[2] = mtl_kf(j->n, "wave", 0.5, 0, 1);
    const int m = j->i[2] == 0 ? 2 : j->i[2] == 3 ? 5 : 4;
    if (j->i[0] % m || j->i[1] % m) { mtl_fail("line %d of the graph: this weave repeats every %d threads, so sx and sy must be multiples of %d", j->n->line, m, m); mtl_next("write scale=%d", (j->i[0] / m + 1) * m); }
}
static double mtl_bend(int pat, double t, int fix, int warp) {      /* altura do eixo do fio (-1..1), suave entre os cruzamentos */
    const double c = t - 0.5; const int a = (int)floor(c); const double f = c - a, s = f * f * (3 - 2 * f);
    const int p = warp ? mtl_over(pat, fix, a) : !mtl_over(pat, a, fix), q = warp ? mtl_over(pat, fix, a + 1) : !mtl_over(pat, a + 1, fix);
    return (p ? 1 : -1) * (1 - s) + (q ? 1 : -1) * s;
}
static void op_weave_row(MtlJob *j, int y0, int y1) {
    const int sx = j->i[0], sy = j->i[1], pat = j->i[2];
    MTL_EACH(j) {
        double u, v; mtl_uv(j, x, y, &u, &v); u *= sx; v *= sy;
        const int cu = (int)floor(u), cv = (int)floor(v); const double a = (u - cu - 0.5) * 2 / j->k[0], b = (v - cv - 0.5) * 2 / j->k[0];
        double hw = -9, ht = -9; const double bw = j->k[2];
        if (fabs(a) < 1) hw = (1 - bw) * 0 + sqrt(1 - a * a) * (1 - 0.35 * bw) + bw * mtl_bend(pat, v, cu, 1) * 0.65;
        if (fabs(b) < 1) ht = sqrt(1 - b * b) * (1 - 0.35 * bw) + bw * mtl_bend(pat, u, cv, 0) * 0.65;
        const int w = hw >= ht; double h = w ? hw : ht;
        if (h > -8 && j->k[1] > 0) { const double t = w ? v * 2 + a * 0.6 : u * 2 + b * 0.6; h += j->k[1] * 0.18 * sin(t * 2 * MTL_PI); }      /* torcao: 2 voltas por cruzamento */
        float r;
        if (j->i[3] == 0) r = h < -8 ? 0 : mtl_sat((float)(0.35 + 0.4 * h));
        else if (j->i[3] == 1) r = mtl_r((uint32_t)(w ? mtl_mod(cu, sx) : mtl_mod(cv, sy)), w, j->seed);
        else if (j->i[3] == 2) r = (float)w; else r = (float)(w ? v - cv : u - cu);
        MTL_OUT(j) = r;
    }
}
/* malha de trico: cada ponto e um V de dois fios inclinados, coluna sobre coluna */
static void op_knit_prep(MtlJob *j) { mtl_scale(j, 16); j->i[2] = mtl_kopt(j->n, "out", "height|id|fiber", 0); }
static void op_knit_row(MtlJob *j, int y0, int y1) {
    const int sx = j->i[0], sy = j->i[1];
    MTL_EACH(j) {
        double u, v; mtl_uv(j, x, y, &u, &v); u *= sx; v *= sy;
        const int cu = (int)floor(u); const double fu = u - cu, m = fabs(fu - 0.5) * 2;      /* 0 no meio do V, 1 na divisa das colunas */
        double best = 0, fib = 0; int id = 0;
        for (int k = -1; k <= 2; k++) {
            const int c = (int)floor(v) + k; const double t = v - c - 0.5 + m * 0.9 - 0.45;      /* a perna sobe para fora */
            const double e = (m - 0.5) / 0.52, g = t / 0.62, d = 1 - e * e - g * g;
            if (d > 0) { const double h = sqrt(d) * (0.8 + 0.2 * mtl_smooth(-0.6, 0.6, g)); if (h > best) { best = h; id = c; fib = sin((t * 3 + e * 1.5) * 2 * MTL_PI); } }
        }
        MTL_OUT(j) = j->i[2] == 0 ? mtl_sat((float)best) : j->i[2] == 1 ? mtl_r((uint32_t)mtl_mod(cu, sx), (uint32_t)mtl_mod(id, sy), j->seed) : best > 0 ? (float)(0.5 + 0.5 * fib) : 0.5f;
    }
}

/* corte plano de um tronco: os aneis sao cilindros com o eixo quase paralelo ao plano (eixo ao longo de v). As linhas em "catedral"
 * aparecem sozinhas porque a profundidade do eixo varia ao longo da tabua. boards > 1: cada tabua e um corte diferente */
static void op_wood_prep(MtlJob *j) {
    mtl_scale(j, 1); j->i[2] = mtl_ki(j->n, "boards", 1, 1, 64); j->k[0] = mtl_kf(j->n, "rings", 14, 1, 300); j->k[1] = mtl_kf(j->n, "wobble", 0.5, 0, 4);
    j->i[3] = mtl_kopt(j->n, "out", "ring|late|id|u", 0); j->k[2] = mtl_kf(j->n, "depth", 0.5, 0, 4);
}
static void op_wood_row(MtlJob *j, int y0, int y1) {
    const int nb = j->i[2];
    MTL_EACH(j) {
        double u, v; mtl_uv(j, x, y, &u, &v);
        const double fu = u * nb; const int c = (int)floor(fu), b = mtl_mod(c, nb); const uint32_t s = j->seed + (uint32_t)b * 7919u; const double a = fu - c;
        /* uma tabua so: o seno fecha a volta; varias: cada uma e cortada em outra distancia do miolo */
        const double off = mtl_r((uint32_t)b, 3, j->seed) * 1.6 - 0.3, sx = nb == 1 ? sin(MTL_PI * (a - 0.4)) : (a - off) * (0.7 + 0.6 * mtl_r((uint32_t)b, 4, j->seed));
        const double z = j->k[2] * (0.55 + 0.9 * mtl_perlin(v * 2, 0.37, 2, 1, s)) + 0.05;
        double r = sqrt(sx * sx + z * z) * j->k[0];
        r += j->k[1] * (mtl_perlin(u * 3 * nb, v * 3, 3 * nb, 3, s + 5) + 0.35 * mtl_perlin(u * 16 * nb, v * 5, 16 * nb, 5, s + 9));
        const double q = floor(r), f = r - q; float o;
        const double w = 0.75 + 0.5 * mtl_r((uint32_t)(int)q, 1, s);      /* cada ano, uma largura de lenho tardio */
        if (j->i[3] == 0) o = (float)(pow(f, 1.6) * (1 - mtl_smooth(0.93, 1, f)));
        else if (j->i[3] == 1) o = (float)(mtl_smooth(1 - 0.35 * w, 0.9, f) * (1 - mtl_smooth(0.94, 1, f)));
        else o = j->i[3] == 2 ? mtl_r((uint32_t)b, 0, j->seed) : (float)a;
        MTL_OUT(j) = o;
    }
}

static void op_wave_prep(MtlJob *j) { mtl_scale(j, 8); j->i[0] = mtl_ki(j->n, "fx", 0, -512, 512); j->i[1] = mtl_ki(j->n, "fy", 0, -512, 512); if (!j->i[0] && !j->i[1]) j->i[0] = mtl_ki(j->n, "scale", 8, 1, 512); j->i[2] = mtl_kopt(j->n, "shape", "sin|saw|tri|round", 0); }
static void op_wave_row(MtlJob *j, int y0, int y1) {
    MTL_EACH(j) { double u, v; mtl_uv(j, x, y, &u, &v); const double t = u * j->i[0] + v * j->i[1], f = t - floor(t), z = 2 * f - 1;
        MTL_OUT(j) = (float)(j->i[2] == 0 ? 0.5 + 0.5 * sin(2 * MTL_PI * t) : j->i[2] == 1 ? f : j->i[2] == 2 ? 1 - fabs(z) : sqrt(1 - z * z)); }
}
static void op_uv_prep(MtlJob *j) { j->i[0] = mtl_kopt(j->n, "axis", "u|v", 0); }
static void op_uv_row(MtlJob *j, int y0, int y1) { MTL_EACH(j) MTL_OUT(j) = (float)(j->i[0] ? (y + 0.5) / j->h : (x + 0.5) / j->w); }

/* fios e formas espalhados: tudo e achado antes, em pontos da imagem, e cada bloco de linhas desenha o que cruza com ele. Ganha o mais alto.
 * strands: tiras curvas (pelo, cabelo, risco, fibra, poro de madeira). Entrada opcional: campo que gira a direcao por onde o fio passa. */
#define MTL_SEG 8
typedef struct { float x[MTL_SEG + 1], y[MTL_SEG + 1], y0, y1, wd, lay, id; } MtlStrand;
static void op_strands_prep(MtlJob *j) {
    const MtlNode *n = j->n; const int cnt = mtl_ki(n, "count", 4000, 1, 200000);
    const double len = mtl_kf(n, "length", 0.1, 0.0005, 2), wd = mtl_kf(n, "width", 0.004, 0.0002, 0.5), ang = mtl_kf(n, "angle", 90, -360, 360), sp = mtl_kf(n, "spread", 10, 0, 360), curl = mtl_kf(n, "curl", 0, 0, 720), turn = mtl_kf(n, "turn", 90, 0, 720);
    j->i[0] = mtl_kopt(n, "out", "height|id|along|mask|across", 0); j->k[0] = mtl_kf(n, "taper", 0.8, 0, 1); j->k[1] = mtl_kf(n, "layers", 0.6, 0, 1); j->i[2] = mtl_kopt(n, "wrapy", "yes|no", 0); j->i[1] = cnt;
    if (g_mtl_err[0]) return;
    MtlStrand *s = mtl_alloc((size_t)cnt * sizeof *s); j->aux = (float *)s; j->aux2 = mtl_alloc((size_t)j->w * (size_t)j->h * sizeof(float));
    for (int i = 0; i < cnt; i++) {
        const uint32_t q = (uint32_t)i; double u = mtl_r(q, 0, j->seed), v = j->i[2] ? 0.98 : mtl_r(q, 1, j->seed); const double l = len * (0.6 + 0.8 * mtl_r(q, 3, j->seed)) / MTL_SEG;
        double a = ang + sp * (mtl_r(q, 2, j->seed) + mtl_r(q, 12, j->seed) - 1); const double da = curl * (mtl_r(q, 4, j->seed) * 2 - 1) / MTL_SEG;
        s[i].wd = (float)(wd * 0.5 * (0.6 + 0.8 * mtl_r(q, 5, j->seed)) * j->w); s[i].lay = mtl_r(q, 6, j->seed); s[i].id = mtl_r(q, 7, j->seed); s[i].y0 = 1e9f; s[i].y1 = -1e9f;
        for (int k = 0; k <= MTL_SEG; k++) {
            s[i].x[k] = (float)(u * j->w); s[i].y[k] = (float)(v * j->h); if (s[i].y[k] < s[i].y0) s[i].y0 = s[i].y[k]; if (s[i].y[k] > s[i].y1) s[i].y1 = s[i].y[k];
            const double t = (a + (j->nin ? turn * (mtl_bil(j->in[0], u * j->in[0]->w, v * j->in[0]->h, 0) - 0.5) : 0)) * MTL_PI / 180;
            u += cos(t) * l; v += sin(t) * l; a += da;
        }
        s[i].y0 -= s[i].wd + 1; s[i].y1 += s[i].wd + 1;
    }
}
static void op_strands_row(MtlJob *j, int y0, int y1) {
    const MtlStrand *S = (const MtlStrand *)j->aux; const int w = j->w, h = j->h, out = j->i[0];
    for (int i = 0; i < j->i[1]; i++) {
        const MtlStrand *s = S + i;
        for (int r = (int)floor(s->y0 / h); r <= (int)floor(s->y1 / h); r++) {
            if (j->i[2] && r) continue;
            if (s->y1 < y0 + r * h || s->y0 > y1 + r * h) continue;
            for (int k = 0; k < MTL_SEG; k++) {
                const float ax = s->x[k], ay = s->y[k] - (float)(r * h), bx = s->x[k + 1], by = s->y[k + 1] - (float)(r * h), dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy + 1e-9f, R = s->wd + 0.5f;
                int ya = (int)floorf(fminf(ay, by) - R), yb = (int)ceilf(fmaxf(ay, by) + R), xa = (int)floorf(fminf(ax, bx) - R), xb = (int)ceilf(fmaxf(ax, bx) + R);
                if (ya < y0) ya = y0;
                if (yb >= y1) yb = y1 - 1;
                for (int y = ya; y <= yb; y++) for (int x = xa; x <= xb; x++) {
                    const float px = (float)x + 0.5f - ax, py = (float)y + 0.5f - ay; float t = (px * dx + py * dy) / l2; t = t < 0 ? 0 : t > 1 ? 1 : t;
                    const float ex = px - t * dx, ey = py - t * dy, d = sqrtf(ex * ex + ey * ey), al = ((float)k + t) / MTL_SEG, ww = s->wd * (1 - (float)j->k[0] * al * al);
                    if (d >= ww + 0.5f) continue;
                    const float ac = d / (ww + 0.5f), pr = sqrtf(1 - ac * ac), L = (float)j->k[1];
                    const float z = 0.02f + 0.98f * (L * s->lay + (1 - L) * (0.7f * pr + 0.3f * al)); const size_t q = (size_t)y * (size_t)w + (size_t)mtl_mod(x, w);
                    if (z <= j->aux2[q]) continue;
                    j->aux2[q] = z;
                    j->o->p[q] = out == 0 ? z : out == 1 ? s->id : out == 2 ? al : out == 3 ? mtl_sat(ww + 0.5f - d) : pr;
                }
            }
        }
    }
}
/* scatter: formas soltas com giro e tamanho sorteados: pebble, leaf, chip, disc, blade */
typedef struct { float x, y, r, c, s, lay, id, asp; uint32_t h; } MtlStamp;
static void op_scatter_prep(MtlJob *j) {
    const MtlNode *n = j->n; const int cnt = mtl_ki(n, "count", 400, 1, 100000); const double sz = mtl_kf(n, "size", 0.05, 0.001, 0.9), var = mtl_kf(n, "vary", 0.5, 0, 1), sp = mtl_kf(n, "spread", 360, 0, 360), ang = mtl_kf(n, "angle", 0, -360, 360), asp = mtl_kf(n, "aspect", 0, 0, 1);
    j->i[0] = mtl_kopt(n, "out", "height|id|mask|vein|along", 0); j->i[2] = mtl_kopt(n, "shape", "pebble|leaf|chip|disc|blade", 0); j->i[1] = cnt; j->k[1] = mtl_kf(n, "layers", 0.6, 0, 1);
    if (g_mtl_err[0]) return;
    MtlStamp *s = mtl_alloc((size_t)cnt * sizeof *s); j->aux = (float *)s; j->aux2 = mtl_alloc((size_t)j->w * (size_t)j->h * sizeof(float));
    static const float ASP[5] = { 0.75f, 0.45f, 0.6f, 1, 0.12f };
    for (int i = 0; i < cnt; i++) {
        const uint32_t q = (uint32_t)i; const double a = (ang + sp * (mtl_r(q, 2, j->seed) - 0.5)) * MTL_PI / 180;
        s[i] = (MtlStamp){ mtl_r(q, 0, j->seed) * (float)j->w, mtl_r(q, 1, j->seed) * (float)j->h, (float)(sz * 0.5 * (1 - var * mtl_r(q, 3, j->seed)) * j->w), (float)cos(a), (float)sin(a), mtl_r(q, 6, j->seed), mtl_r(q, 7, j->seed),
                           (asp > 0 ? (float)asp : ASP[j->i[2]]) * (0.8f + 0.4f * mtl_r(q, 8, j->seed)), mtl_h(q, 9, j->seed) };
    }
}
static void op_scatter_row(MtlJob *j, int y0, int y1) {
    const MtlStamp *S = (const MtlStamp *)j->aux; const int w = j->w, h = j->h, out = j->i[0], shp = j->i[2];
    for (int i = 0; i < j->i[1]; i++) {
        const MtlStamp *s = S + i; const float R = s->r + 1;
        for (int k = -1; k <= 1; k++) {
            const float cy = s->y + (float)(k * h); int ya = (int)floorf(cy - R), yb = (int)ceilf(cy + R);
            if (ya < y0) ya = y0;
            if (yb >= y1) yb = y1 - 1;
            for (int y = ya; y <= yb; y++) for (int x = (int)floorf(s->x - R); x <= (int)ceilf(s->x + R); x++) {
                const float dx = ((float)x + 0.5f - s->x) / s->r, dy = ((float)y + 0.5f - cy) / s->r, a = dx * s->c + dy * s->s, b = (dy * s->c - dx * s->s) / s->asp; float e, ht, vn = 0;      /* e: 1 no meio, 0 na beira */
                if (fabsf(a) >= 1) continue;
                if (shp == 0 || shp == 2) {      /* contorno irregular: raio que varia com o angulo; chip tem lados retos */
                    const float t = atan2f(b, a), p1 = (float)(s->h & 255) / 40.7f, p2 = (float)(s->h >> 8 & 255) / 40.7f; float rr = sqrtf(a * a + b * b);
                    if (shp == 0) rr /= 0.86f + 0.07f * sinf(2 * t + p1) + 0.07f * sinf(3 * t + p2);
                    else { rr = 0; for (int q = 0; q < 6; q++) { const float g = (float)q * 1.0472f + 0.6f * (float)((s->h >> (q * 4)) & 15) / 15; const float c = (a * cosf(g) + b * sinf(g)) / (0.62f + 0.22f * (float)((s->h >> (q * 3 + 5)) & 7) / 7); if (c > rr) rr = c; } }
                    if (rr >= 1) continue;
                    e = 1 - rr; ht = shp == 0 ? sqrtf(1 - rr * rr) : fminf(1, e * 3.5f) * (0.8f + 0.2f * a);
                } else if (shp == 1) {      /* folha: larga perto da base, ponta fina, nervura central e laterais */
                    const float t = (a + 1) * 0.5f, wd = powf(sinf((float)MTL_PI * powf(t, 0.75f)), 0.9f), c = fabsf(b); if (c >= wd) continue;
                    e = (wd - c); const float side = fabsf(sinf((t * 9 - c * 2.2f) * (float)MTL_PI)); vn = mtl_sat(1 - c * 18) + (c > 0.03f ? 0.5f * mtl_sat((1 - side * 7)) * mtl_sat(e * 4) : 0); vn = mtl_sat(vn);
                    ht = 0.55f + 0.35f * c + 0.1f * t - 0.12f * vn;
                } else if (shp == 3) { const float rr = sqrtf(a * a + b * b); if (rr >= 1) continue; e = 1 - rr; ht = mtl_sat(e * 4); }
                else { const float t = (a + 1) * 0.5f, wd = 1 - t * t; if (fabsf(b) >= wd) continue; e = wd - fabsf(b); ht = 0.4f + 0.4f * t + 0.2f * (1 - fabsf(b) / (wd + 1e-6f)); vn = mtl_sat(1 - fabsf(b) * 4); }
                const float z = 0.02f + 0.98f * ((float)j->k[1] * s->lay + (1 - (float)j->k[1]) * ht); const size_t q = (size_t)y * (size_t)w + (size_t)mtl_mod(x, w);
                if (z <= j->aux2[q]) continue;
                j->aux2[q] = z; j->o->p[q] = out == 0 ? z : out == 1 ? s->id : out == 2 ? mtl_sat(e * s->r * s->asp) : out == 3 ? vn : (a + 1) * 0.5f;
            }
        }
    }
}
