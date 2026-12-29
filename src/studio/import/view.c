/* ---------- studio/import/view.c: fotos para conferir (projecao paralela, na CPU) e PNG ---------- */
static int si_png(const char *path, const uint8_t *px, int w, int h, int ch) {
    CyBuf raw = {0}, z = {0}, o = {0}; const size_t row = (size_t)w * (size_t)ch; uint8_t *l = xalloc(row + 1, 1);
    for (int y = 0; y < h; y++) { const uint8_t *p = px + (size_t)y * row; l[0] = 1; for (size_t x = 0; x < row; x++) l[x + 1] = (uint8_t)(p[x] - (x >= (size_t)ch ? p[x - (size_t)ch] : 0)); cy_add(&raw, l, row + 1); }
    cy_compress(&z, raw.p, raw.n, 1); uint8_t hd[13] = {(uint8_t)(w >> 24), (uint8_t)(w >> 16), (uint8_t)(w >> 8), (uint8_t)w, (uint8_t)(h >> 24), (uint8_t)(h >> 16), (uint8_t)(h >> 8), (uint8_t)h, 8, (uint8_t)(ch == 4 ? 6 : 2), 0, 0, 0}; cy_add(&o, "\x89PNG\r\n\x1a\n", 8);
    const struct { const char *t; const uint8_t *p; size_t n; } C[3] = {{"IHDR", hd, 13}, {"IDAT", z.p, z.n}, {"IEND", hd, 0}};
    for (int i = 0; i < 3; i++) { const size_t n = C[i].n; const uint8_t len[4] = {(uint8_t)(n >> 24), (uint8_t)(n >> 16), (uint8_t)(n >> 8), (uint8_t)n}; cy_add(&o, len, 4); const size_t a = o.n; cy_add(&o, C[i].t, 4); cy_add(&o, C[i].p, n); const uint32_t c = im_crc32(o.p + a, n + 4); const uint8_t cb[4] = {(uint8_t)(c >> 24), (uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c}; cy_add(&o, cb, 4); }
    int ok = 1; if (path) ok = si_write(path, o.p, o.n); free(l); cy_free(&raw); cy_free(&z); cy_free(&o); return ok;
}
static uint8_t *si_png_mem(const uint8_t *px, int w, int h, int ch, size_t *n) {      /* o mesmo, na memoria */
    char t[600]; const char *td = access("/dev/shm", W_OK) ? getenv("TMPDIR") : "/dev/shm"; snprintf(t, sizeof t, "%.500s/katana-png-XXXXXX", td && *td ? td : "/tmp"); const int fd = mkstemp(t); if (fd < 0) return NULL; close(fd); uint8_t *r = si_png(t, px, w, h, ch) ? si_read(t, n, (size_t)1 << 30) : NULL; remove(t); return r;
}
typedef struct { Img *t; int n; } SiTx;      /* texturas abertas; rgb NULL = nao deu */
static SiTx si_textures(SiModel *m, int only_base) {
    SiTx x = {xalloc((size_t)m->ni + 1, sizeof(Img)), m->ni}; char *need = xalloc((size_t)m->ni + 1, 1); for (int i = 0; i < m->nm; i++) { if (m->M[i].tb >= 0) need[m->M[i].tb] = 1; if (!only_base && m->M[i].tn >= 0) need[m->M[i].tn] = 1; }
    for (int i = 0; i < m->ni; i++) if (need[i]) { char e[160] = ""; const int w = im_want_alpha; im_want_alpha = 1; if (!img_decode(m->I[i].p, m->I[i].n, &x.t[i], 0, e, sizeof e)) { memset(&x.t[i], 0, sizeof x.t[i]); si_note(m, "texture %s cannot be opened here (%s): shown without it", m->I[i].name, e); } im_want_alpha = w; } free(need); return x;
}
static void si_txfree(SiTx *x) { for (int i = 0; i < x->n; i++) { free(x->t[i].rgb); free(x->t[i].alpha); } free(x->t); }
typedef struct { uint8_t *px; int w, h; } SiPic;
static SiPic si_pic(int w, int h) { SiPic p = {xalloc((size_t)w * (size_t)h * 3, 1), w, h}; for (int y = 0; y < h; y++) for (int x = 0; x < w * 3; x++) p.px[(size_t)y * w * 3 + x] = (uint8_t)(206 - 40 * y / h); return p; }
/* uma vista no retangulo (x0,y0,w,h): gira `yaw` e inclina `pitch` graus; `c` no centro; `span` metros na altura. pos/nrm: NULL = os do modelo */
static void si_view1(SiPic *o, int x0, int y0, int w, int h, const SiModel *m, const SiTx *tx, const SiV *pos, const SiV *nrm, double yaw, double pitch, SiV c, double span) {
    const int S = 2, W = w * S, H = h * S; float *zb = xalloc((size_t)W * H, 4), *cb = xalloc((size_t)W * H * 3, 4); uint8_t *hit = xalloc((size_t)W * H, 1); for (int i = 0; i < W * H; i++) zb[i] = -1e30f; const double k = H / span; const SiQ q = si_qmul(si_qaxis(si_v(1, 0, 0), pitch * SI_PI / 180), si_qaxis(si_v(0, 1, 0), -yaw * SI_PI / 180)); const SiV L = si_unit(si_v(0.45, 0.75, 0.6));
    for (int t = 0; t < m->nt; t++) {
        const SiT *tr = &m->T[t]; SiV p[3], n[3]; for (int i = 0; i < 3; i++) { const int v = tr->v[i]; const SiV a = si_qrot(q, si_sub(pos ? pos[v] : si_f3(m->V[v].p), c)); p[i] = si_v(W / 2.0 + a.x * k, H / 2.0 - a.y * k, a.z); n[i] = si_qrot(q, nrm ? nrm[v] : si_f3(m->V[v].n)); }
        const double A = (p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[2].x - p[0].x) * (p[1].y - p[0].y); const SiMat *mt = &m->M[tr->mat]; if (fabs(A) < 1e-9) continue; const int back = A > 0; const Img *im = mt->tb >= 0 && tx->t[mt->tb].rgb ? &tx->t[mt->tb] : NULL;      /* a tela tem Y para baixo: de frente a area sai negativa */
        const int xa = (int)si_max(0, floor(si_min(p[0].x, si_min(p[1].x, p[2].x)))), xb = (int)si_min(W - 1, ceil(si_max(p[0].x, si_max(p[1].x, p[2].x)))), ya = (int)si_max(0, floor(si_min(p[0].y, si_min(p[1].y, p[2].y)))), yb = (int)si_min(H - 1, ceil(si_max(p[0].y, si_max(p[1].y, p[2].y))));
        for (int y = ya; y <= yb; y++) for (int x = xa; x <= xb; x++) {
            const double X = x + 0.5, Y = y + 0.5, b1 = ((X - p[0].x) * (p[2].y - p[0].y) - (p[2].x - p[0].x) * (Y - p[0].y)) / A, b2 = ((p[1].x - p[0].x) * (Y - p[0].y) - (X - p[0].x) * (p[1].y - p[0].y)) / A, b0 = 1 - b1 - b2; if (b0 < -1e-9 || b1 < -1e-9 || b2 < -1e-9) continue; const float z = (float)(b0 * p[0].z + b1 * p[1].z + b2 * p[2].z); float *zp = &zb[y * W + x]; if (z <= *zp) continue;
            const SiVx *a = &m->V[tr->v[0]], *b = &m->V[tr->v[1]], *d = &m->V[tr->v[2]]; double col[3], al = mt->base[3]; for (int e = 0; e < 3; e++) col[e] = mt->base[e] * (m->has_c ? pow((b0 * a->c[e] + b1 * b->c[e] + b2 * d->c[e]) / 65535, 1) : 1);
            if (im) { double u = b0 * a->t[0] + b1 * b->t[0] + b2 * d->t[0], v = b0 * a->t[1] + b1 * b->t[1] + b2 * d->t[1]; u -= floor(u); v -= floor(v); const int id = (int)si_min(im->h - 1, v * im->h) * im->w + (int)si_min(im->w - 1, u * im->w); if (im->alpha) al *= im->alpha[id] / 255.0; for (int e = 0; e < 3; e++) col[e] *= pow(im->rgb[3 * id + e] / 255.0, 2.2); }
            if (mt->alpha && al < (mt->alpha == 1 ? mt->cut : 0.35)) continue; SiV N = si_unit(si_add(si_mul(n[0], b0), si_add(si_mul(n[1], b1), si_mul(n[2], b2)))); if (N.z < 0 && (back || mt->two)) N = si_mul(N, -1); const double df = si_max(0, si_dot(N, L)), am = 0.38 + 0.22 * N.y, sp = pow(si_max(0, si_dot(N, si_unit(si_add(L, si_v(0, 0, 1))))), 4 + 60 * (1 - mt->rough) * (1 - mt->rough)) * 0.12 * (1.2 - mt->rough);
            *zp = z; hit[y * W + x] = 1; for (int e = 0; e < 3; e++) cb[3 * (y * W + x) + e] = (float)(back && !mt->two && !mt->alpha ? (e == 0 ? 0.65 : 0.03) : col[e] * (am + 0.85 * df) + sp + mt->emis[e] * 0.5);      /* avesso a mostra: vermelho */
        }
    }
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { double s[3] = {0}; int n = 0; for (int j = 0; j < S; j++) for (int i = 0; i < S; i++) { const int id = (y * S + j) * W + x * S + i; if (hit[id]) { n++; for (int e = 0; e < 3; e++) s[e] += cb[3 * id + e]; } } if (!n || x0 + x >= o->w || y0 + y >= o->h) continue; uint8_t *d = o->px + 3 * ((size_t)(y0 + y) * o->w + x0 + x); for (int e = 0; e < 3; e++) { const double v = pow(si_clamp(s[e] / n, 0, 1), 1 / 2.2) * 255; d[e] = (uint8_t)((v * n + d[e] * (S * S - n)) / (S * S) + 0.5); } }
    free(zb); free(cb); free(hit);
}
static void si_line(SiPic *o, double x0, double y0, double x1, double y1, uint8_t r, uint8_t g, uint8_t b) { const int n = (int)si_max(fabs(x1 - x0), fabs(y1 - y0)) + 1; for (int i = 0; i <= n; i++) for (int k = 0; k < 4; k++) { const int x = (int)(x0 + (x1 - x0) * i / n) + (k & 1), y = (int)(y0 + (y1 - y0) * i / n) + (k >> 1); if (x >= 0 && y >= 0 && x < o->w && y < o->h) { uint8_t *p = o->px + 3 * ((size_t)y * o->w + x); p[0] = r; p[1] = g; p[2] = b; } } }
static void si_skel(SiPic *o, int x0, int y0, int w, int h, const SiModel *m, const SiM *G, double yaw, SiV c, double span) { const SiQ q = si_qaxis(si_v(0, 1, 0), -yaw * SI_PI / 180); for (int i = 0; i < m->nb; i++) if (m->B[i].parent >= 0) { const SiV a = si_qrot(q, si_sub(si_col(&G[i], 3), c)), b = si_qrot(q, si_sub(si_col(&G[m->B[i].parent], 3), c)); const double k = h / span; si_line(o, x0 + w / 2.0 + a.x * k, y0 + h / 2.0 - a.y * k, x0 + w / 2.0 + b.x * k, y0 + h / 2.0 - b.y * k, 255, 60, 20); } }
/* folha: em cima frente, tres quartos, lado e costas; embaixo 4 instantes da animacao `clip`, ou, sem ela, mais 4 vistas */
static int si_sheet(SiModel *m, const char *clip, const char *path) {
    SiTx tx = si_textures(m, 1); const int W = 300, H = 420; SiPic o = si_pic(4 * W, 2 * H); SiV lo, hi; si_box(m, &lo, &hi); const SiV c = si_mul(si_add(lo, hi), 0.5); const double r = si_max(hi.y - lo.y, 1.02 * H / W * sqrt((hi.x - lo.x) * (hi.x - lo.x) + (hi.z - lo.z) * (hi.z - lo.z))), sp = 1.1 * r; static const double Y[4] = {0, 35, 90, 180}; const SiClip *k = NULL; for (int i = 0; i < m->nc; i++) if (clip && !strcmp(m->C[i].name, clip)) k = &m->C[i];
    SiM *R = xalloc((size_t)m->nb + 1, sizeof *R), *N = xalloc((size_t)m->nb + 1, sizeof *N); si_globals(m, R);
    for (int i = 0; i < 4; i++) { si_view1(&o, i * W, 0, W, H, m, &tx, NULL, NULL, Y[i], k ? 4 : 14, c, sp); if (m->nb && i == 0) si_skel(&o, 0, 0, W, H, m, R, 0, c, sp);
        if (k) { SiV *p = xalloc((size_t)m->nv + 1, sizeof *p), *n = xalloc((size_t)m->nv + 1, sizeof *n); si_pose(m, k, k->dur * i / 4, N); si_skin(m, R, N, p, n); si_view1(&o, i * W, H, W, H, m, &tx, p, n, i == 3 ? 35 : 90, 4, c, sp); free(p); free(n); } else si_view1(&o, i * W, H, W, H, m, &tx, NULL, NULL, i == 0 ? 215 : i == 1 ? 270 : i == 2 ? 0 : 35, i == 2 ? 89 : i == 3 ? -30 : 14, c, sp); }
    const int ok = si_png(path, o.px, o.w, o.h, 3); free(o.px); free(R); free(N); si_txfree(&tx); return ok;
}
