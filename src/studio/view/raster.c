/* ---------- estudio, ver: rasterizador na CPU (docs/studio/view.md) ----------
 * Uma passada guarda em cada ponto a profundidade e o triangulo da frente (visibility buffer); outra calcula a cor uma vez por ponto.
 * O ponto dentro do triangulo sai do raio da camera, nao da passada: assim o corte no plano da frente nao complica nada, e os raios
 * vizinhos dao o nivel da textura e a grossura das linhas. Bordas em inteiros (1/256 de ponto), regra do canto superior esquerdo:
 * dois triangulos vizinhos nunca deixam buraco nem pintam duas vezes. As linhas da imagem sao divididas entre as threads do katana;
 * cada ponto e de uma so, entao o resultado e sempre o mesmo. */
enum { VW_SHADED, VW_CLAY, VW_NORMALS, VW_UV, VW_WIRE, VW_WEIGHTS, VW_FACES, VW_NMODE };
static const char *const VW_MODES[VW_NMODE] = { "shaded", "clay", "normals", "uv", "wire", "weights", "faces" };

typedef struct {
    VwV3 eye, sx, sy, fw; int ortho, w, h; float tx, ty, cut;      /* cut: corta o que passa desta altura (0 = nada) */      /* tx, ty: meia largura e meia altura do quadro (a distancia 1, na perspectiva) */
    VwM4 vp;
} VwCam;
typedef struct { const VwScene *s; const VwGeo *g; const VwCam *c; int cull, alpha; float *z; int32_t *id; float (*cv)[4]; } VwRas;

static void vw_cam_done(VwCam *c, float zn, float zf) {
    const VwM4 v = vwm_look(c->eye, vw3_add(c->eye, c->fw), vw_v3(0, 1, 0)), p = c->ortho ? vwm_ortho(c->tx, c->ty, zn, zf) : vwm_persp(c->ty, c->tx / c->ty, zn, zf);
    c->sx = vw_v3(v.m[0], v.m[4], v.m[8]); c->sy = vw_v3(v.m[1], v.m[5], v.m[9]); c->vp = vwm_mul(&p, &v);
}
static void vw_ray(const VwCam *c, float px, float py, VwV3 *o, VwV3 *d) {
    const float x = (2 * px / (float)c->w - 1) * c->tx, y = (1 - 2 * py / (float)c->h) * c->ty; const VwV3 k = vw3_add(vw3_mul(c->sx, x), vw3_mul(c->sy, y));
    if (c->ortho) { *o = vw3_add(c->eye, k); *d = c->fw; } else { *o = c->eye; *d = vw3_add(c->fw, k); }
}
/* onde o raio cruza o plano do triangulo: b[1], b[2] e t */
static int vw_hit(const VwV3 *P, VwV3 o, VwV3 d, float *b, float *t) {
    const VwV3 e1 = vw3_sub(P[1], P[0]), e2 = vw3_sub(P[2], P[0]), q = vw3_cross(d, e2); const float det = vw3_dot(e1, q);
    if (fabsf(det) < 1e-30f) return 0;
    const VwV3 s = vw3_sub(o, P[0]), r = vw3_cross(s, e1); const float k = 1 / det;
    b[1] = vw3_dot(s, q) * k; b[2] = vw3_dot(d, r) * k; b[0] = 1 - b[1] - b[2]; *t = vw3_dot(e2, r) * k;
    return 1;
}

/* ======== texturas ======== */
static float g_vw_lin[256];
static void vw_tab(void) { if (g_vw_lin[255] > 0) return; for (int i = 0; i < 256; i++) { const float c = (float)i / 255; g_vw_lin[i] = c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); } }
static int vw_wrap(int i, int n, int m) {
    if (m == 1) return i < 0 ? 0 : i >= n ? n - 1 : i;
    if (m == 2) { const int p = 2 * n; i %= p; if (i < 0) i += p; return i < n ? i : p - 1 - i; }
    i %= n; return i < 0 ? i + n : i;
}
static void vw_bil(const VwTex *t, const VwSlot *l, int k, float u, float v, int srgb, float *o) {
    const int w = t->lw[k], h = t->lh[k]; const float x = u * (float)w - 0.5f, y = v * (float)h - 0.5f; const float fx = floorf(x), fy = floorf(y); float ax = x - fx, ay = y - fy; int ix = (int)fx, iy = (int)fy;
    if (l->nearest && k == 0) { ix = (int)floorf(x + 0.5f); iy = (int)floorf(y + 0.5f); ax = ay = 0; }
    const int x0 = vw_wrap(ix, w, l->wrap[0]), x1 = vw_wrap(ix + 1, w, l->wrap[0]), y0 = vw_wrap(iy, h, l->wrap[1]), y1 = vw_wrap(iy + 1, h, l->wrap[1]);
    const uint8_t *p = t->px[k], *a = p + ((size_t)y0 * w + x0) * 4, *b = p + ((size_t)y0 * w + x1) * 4, *c = p + ((size_t)y1 * w + x0) * 4, *d = p + ((size_t)y1 * w + x1) * 4;
    const float wa = (1 - ax) * (1 - ay), wb = ax * (1 - ay), wc = (1 - ax) * ay, wd = ax * ay;
    for (int q = 0; q < 4; q++) o[q] = srgb && q < 3 ? wa * g_vw_lin[a[q]] + wb * g_vw_lin[b[q]] + wc * g_vw_lin[c[q]] + wd * g_vw_lin[d[q]] : (wa * a[q] + wb * b[q] + wc * c[q] + wd * d[q]) / 255;
}
/* uv no ponto e nos dois vizinhos: uv[0..1], uv[2..3], uv[4..5] */
static void vw_tex(const VwScene *s, const VwSlot *l, const float *uvin, int srgb, float *o) {
    const VwTex *t = &s->tex[l->tex]; float uv[6]; memcpy(uv, uvin, sizeof uv);
    if (l->xf) for (int k = 0; k < 6; k += 2) { const float a = uv[k] * l->scl[0], b = uv[k + 1] * l->scl[1]; uv[k] = l->cs * a + l->sn * b + l->off[0]; uv[k + 1] = -l->sn * a + l->cs * b + l->off[1]; }
    const float ax = (uv[2] - uv[0]) * (float)t->w, ay = (uv[3] - uv[1]) * (float)t->h, bx = (uv[4] - uv[0]) * (float)t->w, by = (uv[5] - uv[1]) * (float)t->h;
    const float la = ax * ax + ay * ay, lb = bx * bx + by * by, m = la > lb ? la : lb; float lod = m > 1 ? 0.5f * log2f(m) : 0; if (lod > (float)(t->nl - 1)) lod = (float)(t->nl - 1);
    const float u = vw_clampf(uv[0], -1e4f, 1e4f), v = vw_clampf(uv[1], -1e4f, 1e4f); const int k = (int)lod; const float f = lod - (float)k;
    vw_bil(t, l, k, u, v, srgb, o);
    if (f > 0.01f && k + 1 < t->nl) { float e[4]; vw_bil(t, l, k + 1, u, v, srgb, e); for (int q = 0; q < 4; q++) o[q] += (e[q] - o[q]) * f; }
}
static void vw_uv3(const VwGeo *g, const VwPrim *p, const VwTri *t, int set, float bs[3][3], float *uv) {
    const float *U = p->uv[set]; const uint32_t v0 = g->inst[t->inst].v0;
    for (int r = 0; r < 3; r++) for (int c = 0; c < 2; c++) uv[r * 2 + c] = U ? bs[r][0] * U[(size_t)(t->v[0] - v0) * 2 + c] + bs[r][1] * U[(size_t)(t->v[1] - v0) * 2 + c] + bs[r][2] * U[(size_t)(t->v[2] - v0) * 2 + c] : 0;
}
static int vw_bary3(const VwGeo *g, const VwCam *c, const VwTri *t, float px, float py, float bs[3][3], float *dist, VwV3 *dir) {
    const VwV3 P[3] = { g->p[t->v[0]], g->p[t->v[1]], g->p[t->v[2]] }; VwV3 o, d; float x;
    vw_ray(c, px, py, &o, &d); if (!vw_hit(P, o, d, bs[0], dist)) return 0;
    *dir = d;
    vw_ray(c, px + 1, py, &o, &d); if (!vw_hit(P, o, d, bs[1], &x)) memcpy(bs[1], bs[0], 12);
    vw_ray(c, px, py + 1, &o, &d); if (!vw_hit(P, o, d, bs[2], &x)) memcpy(bs[2], bs[0], 12);
    return 1;
}
static float vw_alpha(const VwRas *r, const VwTri *t, float px, float py) {
    const VwPrim *p = &r->s->prim[r->g->inst[t->inst].prim]; const VwMat *m = &r->s->mat[p->mat]; float a = m->base[3], bs[3][3], x; VwV3 d;
    if (!vw_bary3(r->g, r->c, t, px, py, bs, &x, &d)) return 0;
    if (m->sb.tex >= 0 && p->uv[m->sb.uv]) { float uv[6], c[4]; vw_uv3(r->g, p, t, m->sb.uv, bs, uv); vw_tex(r->s, &m->sb, uv, 0, c); a *= c[3]; }
    if (p->col) { const uint32_t v0 = r->g->inst[t->inst].v0; a *= bs[0][0] * p->col[(size_t)(t->v[0] - v0) * 4 + 3] + bs[0][1] * p->col[(size_t)(t->v[1] - v0) * 4 + 3] + bs[0][2] * p->col[(size_t)(t->v[2] - v0) * 4 + 3]; }
    return a;
}

/* ======== passada de profundidade ======== */
typedef void (*VwPix)(void *ctx, int x, int y, float z);
/* percorre os pontos de um triangulo (em coordenadas de tela ja projetadas) dentro das linhas y0..y1 */
static void vw_scan(const float sp[3][3], int w, int y0, int y1, VwPix fn, void *ctx) {
    int64_t X[3], Y[3]; for (int i = 0; i < 3; i++) { X[i] = (int64_t)lrintf(sp[i][0] * 256); Y[i] = (int64_t)lrintf(sp[i][1] * 256); }
    int64_t area = (X[1] - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (Y[1] - Y[0]); if (!area) return;
    int a = 0, b = 1, c = 2; if (area < 0) { b = 2; c = 1; area = -area; }
    const int64_t mx = X[0] < X[1] ? (X[0] < X[2] ? X[0] : X[2]) : X[1] < X[2] ? X[1] : X[2], Mx = X[0] > X[1] ? (X[0] > X[2] ? X[0] : X[2]) : X[1] > X[2] ? X[1] : X[2];
    const int64_t my = Y[0] < Y[1] ? (Y[0] < Y[2] ? Y[0] : Y[2]) : Y[1] < Y[2] ? Y[1] : Y[2], My = Y[0] > Y[1] ? (Y[0] > Y[2] ? Y[0] : Y[2]) : Y[1] > Y[2] ? Y[1] : Y[2];
    int64_t xa = (mx + 127) >> 8, xb = (Mx - 128) >> 8, ya = (my + 127) >> 8, yb = (My - 128) >> 8;
    if (xa < 0) xa = 0;
    if (xb > w - 1) xb = w - 1;
    if (ya < y0) ya = y0;
    if (yb > y1 - 1) yb = y1 - 1;
    if (xa > xb || ya > yb) return;
    const int o[3] = {a, b, c}; int64_t A[3], B[3], E[3];      /* E[i]: borda oposta ao vertice o[i] */
    for (int i = 0; i < 3; i++) {
        const int p = o[(i + 1) % 3], q = o[(i + 2) % 3]; const int64_t dx = X[q] - X[p], dy = Y[q] - Y[p];
        A[i] = -dy; B[i] = dx; E[i] = dx * ((ya << 8) + 128 - Y[p]) - dy * ((xa << 8) + 128 - X[p]);
        if (!(dy < 0 || (dy == 0 && dx > 0))) E[i]--;      /* y para baixo, area positiva: esquerda sobe, topo vai para a direita */
        A[i] *= 256; B[i] *= 256;
    }
    const double k = 1.0 / (double)area, z0 = sp[o[0]][2], z1 = sp[o[1]][2], z2 = sp[o[2]][2];
    for (int64_t y = ya; y <= yb; y++) {
        int64_t e0 = E[0], e1 = E[1], e2 = E[2];
        for (int64_t x = xa; x <= xb; x++) {
            if ((e0 | e1 | e2) >= 0) fn(ctx, (int)x, (int)y, (float)(((double)e0 * z0 + (double)e1 * z1 + (double)e2 * z2) * k));
            e0 += A[0]; e1 += A[1]; e2 += A[2];
        }
        E[0] += B[0]; E[1] += B[1]; E[2] += B[2];
    }
}
/* projeta um triangulo e o corta no plano da frente e numa margem em volta da tela; chama vw_scan em cada pedaco. O retorno e o sinal da face: 1 frente, -1 costas, 0 fora */
static int vw_tri_scan(const VwRas *r, const VwTri *t, int y0, int y1, VwPix fn, void *ctx, int cull) {
    const VwCam *c = r->c; float in[9][4], out[9][4]; int n = 3, clip = 0;
    for (int i = 0; i < 3; i++) { memcpy(in[i], r->cv[t->v[i]], 16); const float *v = in[i]; if (v[2] < -v[3] || v[3] < 1e-6f || fabsf(v[0]) > 8 * v[3] || fabsf(v[1]) > 8 * v[3]) clip = 1; }
    if (clip) for (int pl = 0; pl < 5 && n; pl++) {
        int m = 0;
#define VW_D(v) (pl == 0 ? (v)[2] + (v)[3] : pl == 1 ? 8 * (v)[3] - (v)[0] : pl == 2 ? 8 * (v)[3] + (v)[0] : pl == 3 ? 8 * (v)[3] - (v)[1] : 8 * (v)[3] + (v)[1])
        for (int i = 0; i < n; i++) {
            const float *a = in[i], *b = in[(i + 1) % n]; const float da = VW_D(a), db = VW_D(b);
            if (da >= 0) memcpy(out[m++], a, 16);
            if ((da >= 0) != (db >= 0)) { const float k = da / (da - db); for (int q = 0; q < 4; q++) out[m][q] = a[q] + (b[q] - a[q]) * k; m++; }
        }
#undef VW_D
        n = m; memcpy(in, out, sizeof in);
    }
    if (n < 3) return 0;
    float sp[9][3]; double ar = 0;
    for (int i = 0; i < n; i++) { const float k = 1 / (in[i][3] > 1e-9f ? in[i][3] : 1e-9f); sp[i][0] = (in[i][0] * k * 0.5f + 0.5f) * (float)c->w; sp[i][1] = (0.5f - in[i][1] * k * 0.5f) * (float)c->h; sp[i][2] = in[i][2] * k; }
    for (int i = 0; i < n; i++) { const int j = (i + 1) % n; ar += (double)sp[i][0] * sp[j][1] - (double)sp[j][0] * sp[i][1]; }
    const int face = ar < 0 ? 1 : ar > 0 ? -1 : 0;      /* y da tela para baixo: anti-horario no mundo da area negativa */
    if (!face || (cull && face < 0)) return face;
    for (int i = 1; i + 1 < n; i++) { float q[3][3]; memcpy(q[0], sp[0], 12); memcpy(q[1], sp[i], 12); memcpy(q[2], sp[i + 1], 12); vw_scan((const float (*)[3])q, c->w, y0, y1, fn, ctx); }
    return face;
}
typedef struct { const VwRas *r; int id; const VwTri *t; float cut; } VwZ;
static void vw_zpix(void *cx, int x, int y, float z) {
    const VwZ *k = cx; const size_t i = (size_t)y * k->r->c->w + (size_t)x;
    if (z >= k->r->z[i] || z < -1) return;
    if (k->r->c->cut != 0) { float bs[3][3], d; VwV3 dir; const VwV3 *P = k->r->g->p; if (!vw_bary3(k->r->g, k->r->c, k->t, (float)x + 0.5f, (float)y + 0.5f, bs, &d, &dir)) return;
        if (bs[0][0] * P[k->t->v[0]].y + bs[0][1] * P[k->t->v[1]].y + bs[0][2] * P[k->t->v[2]].y > k->r->c->cut) return; }
    if (k->cut > 0 && vw_alpha(k->r, k->t, (float)x + 0.5f, (float)y + 0.5f) < k->cut) return;
    k->r->z[i] = z; if (k->r->id) k->r->id[i] = k->id;
}
#define VW_BAND 32
static void vw_ras_band(void *cx, int b0, int b1) {
    const VwRas *r = cx; const int W = r->c->w, H = r->c->h;
    for (int b = b0; b < b1; b++) {
        const int y0 = b * VW_BAND, y1 = y0 + VW_BAND < H ? y0 + VW_BAND : H;
        const float hi = 1 - 2 * (float)(y0 - 1) / (float)H, lo = 1 - 2 * (float)(y1 + 1) / (float)H;
        for (size_t i = (size_t)y0 * W; i < (size_t)y1 * W; i++) { r->z[i] = 2; if (r->id) r->id[i] = -1; }
        for (int k = 0; k < r->g->nt; k++) {
            const VwTri *t = &r->g->tri[k]; const float *A = r->cv[t->v[0]], *B = r->cv[t->v[1]], *C = r->cv[t->v[2]];
            if (A[3] > 0 && B[3] > 0 && C[3] > 0) {
                if ((A[1] > hi * A[3] && B[1] > hi * B[3] && C[1] > hi * C[3]) || (A[1] < lo * A[3] && B[1] < lo * B[3] && C[1] < lo * C[3])) continue;
            }
            const VwMat *m = &r->s->mat[r->s->prim[r->g->inst[t->inst].prim].mat];
            if (m->mode == VW_BLEND && r->alpha == 1) continue;      /* transparentes: depois, por cima */
            VwZ z = { r, k, t, m->mode == VW_MASK ? m->cutoff : m->mode == VW_BLEND ? 0.5f : 0 };
            vw_tri_scan(r, t, y0, y1, vw_zpix, &z, r->cull && !m->dbl);
        }
    }
}
static void vw_cv_part(void *cx, int a, int b) {
    const VwRas *r = cx; const float *m = r->c->vp.m;
    for (int i = a; i < b; i++) { const VwV3 p = r->g->p[i]; for (int k = 0; k < 4; k++) r->cv[i][k] = m[k] * p.x + m[4 + k] * p.y + m[8 + k] * p.z + m[12 + k]; }
}
static void vw_raster(VwRas *r) {
    pool_for(vw_cv_part, r, r->g->nv, 8192);
    pool_for(vw_ras_band, r, (r->c->h + VW_BAND - 1) / VW_BAND, 1);
}
