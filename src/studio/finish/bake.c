/* ---------- studio/finish/bake.c: texturas da malha alta na UV da baixa: cor, normal, rugosidade e metal, brilho proprio ----------
 * O material da alta vem da textura, do vertice (cor, metal e rugosidade por ponto, como sai de katana trellis) ou dos dois multiplicados.
 * De cada ponto do texel sai um raio para fora e outro para dentro; vale o toque mais perto que olha para o mesmo lado, na mesma parte e grupo. */
typedef struct { int W; uint8_t *base, *orm, *nrm, *emis, *cov; long miss, hit; } SmfMaps;      /* base: 4 canais; os outros: 3 */
static void smf_maps_free(SmfMaps *b) { free(b->base); free(b->orm); free(b->nrm); free(b->emis); free(b->cov); memset(b, 0, sizeof *b); }
typedef struct { GeoBvh **b; int **map, n; } SmfTree;      /* por codigo (parte * 4 + grupo); o ultimo e a malha inteira */
static GeoBvh *smf_tree1(const SmfHigh *h, int code, int **map) {
    const SiModel *m = &h->m; int n = 0; for (int t = 0; t < m->nt; t++) n += code < 0 || h->code[t] == code; *map = NULL; if (!n) return NULL;
    GeoMesh g; memset(&g, 0, sizeof g); g.nv = m->nv; g.p = GEO_NEW(GV3, m->nv); for (int i = 0; i < m->nv; i++) g.p[i] = gv(m->V[i].p[0], m->V[i].p[1], m->V[i].p[2]); g.t = (int (*)[3])geo_zalloc(12 * (size_t)n); *map = GEO_NEW(int, n);
    for (int t = 0; t < m->nt; t++) if (code < 0 || h->code[t] == code) { memcpy(g.t[g.nt], m->T[t].v, 12); (*map)[g.nt++] = t; } GeoBvh *b = geo_bvh(&g); free(g.p); free(g.t); return b;
}
static void smf_tree_job(void *q, int i) { void **x = q; const SmfHigh *h = x[0]; SmfTree *t = x[1]; t->b[i] = smf_tree1(h, i == t->n - 1 ? -1 : i, &t->map[i]); }
static SmfTree smf_tree(const SmfHigh *h) { SmfTree t = {NULL, NULL, h->np * 4 + 1}; t.b = xalloc((size_t)t.n, sizeof *t.b); t.map = xalloc((size_t)t.n, sizeof *t.map); void *x[2] = {(void *)h, &t}; smf_each(t.n, smf_tree_job, x); return t; }
static void smf_tree_free(SmfTree *t) { for (int i = 0; i < t->n; i++) { if (t->b[i]) geo_bvh_free(t->b[i]); free(t->map[i]); } free(t->b); free(t->map); }

typedef struct { const SmfHigh *h; const SmfTree *tr; const GeoMesh *l; SmfMaps *o; double cage; int ss, bands, whole; double loose; const float *ao; const SmfPhoto *photo; float steel; } SmfBake;      /* loose: a alta tem faces sem sentido certo; o raio vem de fora, desta altura, e vale o primeiro toque */
/* o metal da rede sai com a cor da foto (o aco e um espelho: a foto mostra o que ele refletia), 0,1 de brilho onde o ferro de verdade reflete 0,55. No jogo
 * isso multiplica o reflexo e a lamina fica preta. O ganho leva a media do metal da peca ao valor do aco e guarda o desenho; metal pintado ou oxidado de
 * preto (media abaixo de 0,04: arma de fogo) fica como esta */
static float smf_steel(const SmfHigh *h) {
    const SiModel *m = &h->m; double sum = 0, n = 0; if (!m->has_c) return 1; for (int t = 0; t < m->nt; t++) { const double a = si_len(si_tn(m, t)); for (int k = 0; k < 3; k++) { const SiVx *v = &m->V[m->T[t].v[k]]; if (v->mr[0] == 65535 || v->mr[0] < 36000) continue; sum += a * (.2126 * v->c[0] + .7152 * v->c[1] + .0722 * v->c[2]) / 65535; n += a; } }
    if (!(n > 0)) return 1; const double L = sum / n, f = si_clamp((L - .04) / .04, 0, 1), to = .52; return L >= to ? 1 : (float)(1 + f * (to * (1 - L) / (L * (1 - to)) - 1));
}
/* toque na alta: 1 e o triangulo do SiModel com os pesos dos cantos */
static int smf_touch(const SmfBake *b, int code, GV3 p, GV3 n, int *tri, double w[3]) {
    int c = !b->whole && code < b->tr->n - 1 && b->tr->b[code] ? code : b->tr->n - 1; const GeoBvh *t = b->tr->b[c]; if (!t) return 0; GeoHit h, best; double bd = 1e300; memset(&best, 0, sizeof best);
    if (b->loose > 0 && b->h->solid) {      /* primeiro o que esta rente; onde a superficie nova faz ponte sobre uma fresta, a beira mais perto. O raio de longe entrava na fresta e cada triangulo achava uma parede: franja na borda da jaqueta */
        const double a = .25 * b->loose; int ok = geo_ray(t, gv_mad(p, n, a), gv_mul(n, -1), 2 * a, &best); if (!ok) { const double d = geo_nearest(t, p, 0, &best); ok = d >= 0 && d < 2 * b->loose; } if (ok) { *tri = b->tr->map[c][best.tri]; w[0] = 1 - best.u - best.v; w[1] = best.u; w[2] = best.v; return 2; }
    }
    if (b->loose > 0 && geo_ray(t, gv_mad(p, n, b->loose), gv_mul(n, -1), b->loose + b->cage, &best)) { *tri = b->tr->map[c][best.tri]; w[0] = 1 - best.u - best.v; w[1] = best.u; w[2] = best.v; return 2; }
    for (int s = 0; s < 2; s++) {
        const GV3 d = gv_mul(n, s ? -1 : 1); GV3 o = gv_mad(p, n, s ? b->cage * 1e-3 : -b->cage * 1e-3); double left = b->cage, run = 0;
        for (int k = 0; k < 4 && left > 0 && run < bd; k++) { if (!geo_ray(t, o, d, left, &h)) break; const GV3 *q = t->q[h.tri]; const GV3 f = gv_cross(gv_sub(q[1], q[0]), gv_sub(q[2], q[0])); if (gv_dot(f, n) > .15 * gv_len(f)) { if (run + h.t < bd) { bd = run + h.t; best = h; } break; } const double st = h.t + b->cage * 1e-4; o = gv_mad(o, d, st); left -= st; run += st; }
    }
    int ok = bd < 1e299; if (!ok && geo_nearest(t, p, 0, &best) < 0) return 0;
    *tri = b->tr->map[c][best.tri]; w[0] = 1 - best.u - best.v; w[1] = best.u; w[2] = best.v; return ok ? 2 : 1;
}
static uint8_t smf_u8(double x) { return (uint8_t)(si_clamp(x, 0, 1) * 255 + .5); }
static uint8_t smf_srgb(double x) { x = si_clamp(x, 0, 1); return smf_u8(x <= .0031308 ? 12.92 * x : 1.055 * pow(x, 1 / 2.4) - .055); }
/* sombra de contato por vertice da baixa: quanto do ceu cada ponto ve ate um quarto do tamanho; vai no vermelho da textura de rugosidade e metal */
typedef struct { const GeoMesh *m; const GeoBvh *b; GV3 *n; float *ao; double far; } SmfAo;
static void smf_ao_job(void *q, int i) {
    SmfAo *s = q; const int a = (int)((long)s->m->nv * i / 64), e = (int)((long)s->m->nv * (i + 1) / 64), R = 48;
    for (int v = a; v < e; v++) { const GV3 n = gv_norm(s->n[v]); s->ao[v] = 1; if (gv_len(n) < .5) continue; const GV3 x = gv_perp(n), y = gv_cross(n, x), o = gv_mad(s->m->p[v], n, 2e-3 * s->far); double open = 0;
        for (int k = 0; k < R; k++) { const double u = (k + .5) / R, r = sqrt(u), f = k * 2.399963229728653 + v; GeoHit h; const GV3 d = gv_add(gv_mul(n, sqrt(1 - u)), gv_add(gv_mul(x, r * cos(f)), gv_mul(y, r * sin(f)))); open += geo_ray(s->b, o, d, s->far, &h) ? sqrt(h.t / s->far) : 1; } s->ao[v] = (float)(open / R); }
}
static float *smf_ao(const GeoMesh *m) { GeoBvh *b = geo_bvh(m); if (!b) return NULL; SmfAo s = {m, b, GEO_NEW(GV3, m->nv), xalloc((size_t)m->nv + 1, 4), .25 * geo_diag(m)}; for (int t = 0; t < m->nt; t++) for (int k = 0; k < 3; k++) s.n[m->t[t][k]] = gv_add(s.n[m->t[t][k]], geo_tn(m, t)); smf_each(64, smf_ao_job, &s); geo_bvh_free(b); free(s.n);
    float *q = xalloc((size_t)m->nv + 1, 4); int *d = xalloc((size_t)m->nv + 1, sizeof(int)); for (int it = 0; it < 4; it++) { memset(q, 0, 4 * (size_t)m->nv); memset(d, 0, sizeof(int) * (size_t)m->nv); for (int t = 0; t < m->nt; t++) for (int k = 0; k < 3; k++) { const int x = m->t[t][k], y = m->t[t][(k + 1) % 3]; q[x] += s.ao[y]; q[y] += s.ao[x]; d[x]++; d[y]++; } for (int v = 0; v < m->nv; v++) if (d[v]) s.ao[v] = .5f * s.ao[v] + .5f * q[v] / (float)d[v]; }      /* num triangulo comprido junto de uma fresta, a sombra de um vertice so fazia um dente */
    free(q); free(d); return s.ao; }
static void smf_bake_band(void *q, int band) {
    const SmfBake *b = q; const GeoMesh *l = b->l; const SiModel *m = &b->h->m; SmfMaps *o = b->o; const int W = o->W, y0 = (int)((long)W * band / b->bands), y1 = (int)((long)W * (band + 1) / b->bands), S = b->ss; if (y1 <= y0) return;
    float (*a)[14] = xalloc((size_t)W * (size_t)(y1 - y0), sizeof *a); long miss = 0, hit = 0;      /* cor 3, alfa, rug, metal, normal 3, brilho 3, soma, sombra */
    for (int t = 0; t < l->nt; t++) {
        double U[3], V[3]; for (int k = 0; k < 3; k++) { U[k] = l->uv[3 * t + k][0] * (double)W; V[k] = l->uv[3 * t + k][1] * (double)W; } const double vl = fmin(V[0], fmin(V[1], V[2])), vh = fmax(V[0], fmax(V[1], V[2])); if (vh < y0 || vl > y1) continue;
        const double A = (U[1] - U[0]) * (V[2] - V[0]) - (U[2] - U[0]) * (V[1] - V[0]); if (fabs(A) < 1e-12) continue; const int x0 = (int)fmax(0, floor(fmin(U[0], fmin(U[1], U[2])))), x1 = (int)fmin(W - 1, floor(fmax(U[0], fmax(U[1], U[2])))), r0 = (int)fmax(y0, floor(vl)), r1 = (int)fmin(y1 - 1, floor(vh)); const GV3 fl = gv_norm(geo_tn(l, t));
        for (int y = r0; y <= r1; y++) for (int x = x0; x <= x1; x++) for (int s = 0; s < S * S; s++) {
            const double px = x + (s % S + .5) / S - U[0], py = y + (s / S + .5) / S - V[0], w1 = (px * (V[2] - V[0]) - (U[2] - U[0]) * py) / A, w2 = ((U[1] - U[0]) * py - px * (V[1] - V[0])) / A, w0 = 1 - w1 - w2; if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            GV3 P = gv(0, 0, 0), N = P, T = P; const double L[3] = {w0, w1, w2}; for (int k = 0; k < 3; k++) { P = gv_mad(P, l->p[l->t[t][k]], L[k]); const float *n = l->nr[3 * t + k], *g = l->tg[3 * t + k]; N = gv_mad(N, gv(n[0], n[1], n[2]), L[k]); T = gv_mad(T, gv(g[0], g[1], g[2]), L[k]); }
            N = gv_norm(N); GV3 dir = N; if (gv_dot(N, fl) < .3) dir = gv_norm(gv_add(N, fl)); int ht; double w[3]; const int how = smf_touch(b, l->mat[t], P, dir, &ht, w); if (!how) continue; if (how == 1) miss++; hit++;
            const SiT *q3 = &m->T[ht]; const SiMat *M = &m->M[q3->mat]; const SiVx *v[3] = {&m->V[q3->v[0]], &m->V[q3->v[1]], &m->V[q3->v[2]]}; float tu = 0, tv = 0, c[4] = {M->base[0], M->base[1], M->base[2], M->base[3]}, vc[4] = {0}, mr[2] = {0}, k4[4]; GV3 H = gv(0, 0, 0);
            for (int k = 0; k < 3; k++) { tu += (float)w[k] * v[k]->t[0]; tv += (float)w[k] * v[k]->t[1]; H = gv_mad(H, gv(v[k]->n[0], v[k]->n[1], v[k]->n[2]), w[k]); for (int e = 0; e < 4; e++) vc[e] += (float)w[k] * v[k]->c[e] / 65535; for (int e = 0; e < 2; e++) mr[e] += (float)w[k] * v[k]->mr[e] / 65534; }
            if (m->has_c) for (int e = 0; e < 4; e++) c[e] *= vc[e];
            const Img *im; if ((im = smf_tex(b->h, M->tb))) { smf_tap(im, tu, tv, 1, k4); for (int e = 0; e < 4; e++) c[e] *= k4[e]; } if (strstr(M->ext, "transmission") && c[3] > .99f) c[3] = .35f;
            const int own = v[0]->mr[0] != 65535 && v[1]->mr[0] != 65535 && v[2]->mr[0] != 65535; float ro = own ? mr[1] : M->rough, me = own ? mr[0] : M->metal, em[3] = {M->emis[0], M->emis[1], M->emis[2]}; if ((im = smf_tex(b->h, M->tmr))) { smf_tap(im, tu, tv, 0, k4); ro *= k4[1]; me *= k4[2]; } if ((im = smf_tex(b->h, M->te))) { smf_tap(im, tu, tv, 1, k4); for (int e = 0; e < 3; e++) em[e] *= k4[e]; }
            const float own_ = b->photo ? smf_photo_tint(b->photo, P, N, me, c) : 0;
            if (own && b->steel > 1 && me > .4f) { const float t = si_clamp((me - .4) / .3, 0, 1), L = .2126f * c[0] + .7152f * c[1] + .0722f * c[2], g = 1 + t * (b->steel / (1 + (b->steel - 1) * L) - 1); for (int e = 0; e < 3; e++) c[e] = fminf(c[e] * g, .9f); ro = fmaxf(ro, .3f * t); }
            if (b->h->carry) { const float q = (float)si_clamp((me - .38) / .14, 0, 1); me = q * q * (3 - 2 * q); }      /* a rede da um terco de metal a couro e pano, e por baixo eles refletiam o ceu: metal so o que e claramente metal */
            if (b->h->solid) ro = fmaxf(ro, me > .5f ? .35f : .62f);      /* peca da rede: couro, tecido e pele saem lisos como verniz; um piso unico por material */
            const GV3 p0 = gv(v[0]->p[0], v[0]->p[1], v[0]->p[2]), e1 = gv_sub(gv(v[1]->p[0], v[1]->p[1], v[1]->p[2]), p0), e2 = gv_sub(gv(v[2]->p[0], v[2]->p[1], v[2]->p[2]), p0), F = gv_norm(gv_cross(e1, e2)); H = gv_norm(H); if (gv_len(H) < .5) H = F; if (gv_dot(H, F) < 0) H = gv_mul(H, -1); if (b->loose > 0 && gv_dot(H, N) < 0) H = gv_mul(H, -1);
            if (b->h->solid) { if (gv_dot(H, N) < 0) H = gv_mul(H, -1); const double k = si_clamp((gv_dot(H, N) - .6) / .3, 0, 1); H = gv_norm(gv_mad(N, gv_sub(H, N), k * k * (3 - 2 * k))); }      /* figura da rede: faces viradas ao acaso fariam riscos no mapa de relevo; so o que concorda com a superficie fica */
            if (own_ > 0) H = gv_norm(gv_lerp(H, N, .85 * own_));      /* pelo: a rede so tem os degraus da grade dela, em linhas; o desenho agora esta na cor */
            if ((im = smf_tex(b->h, M->tn))) {
                const double du1 = v[1]->t[0] - v[0]->t[0], dv1 = v[1]->t[1] - v[0]->t[1], du2 = v[2]->t[0] - v[0]->t[0], dv2 = v[2]->t[1] - v[0]->t[1], det = du1 * dv2 - du2 * dv1;
                if (fabs(det) > 1e-14) { GV3 Tu = gv_mul(gv_sub(gv_mul(e1, dv2), gv_mul(e2, dv1)), 1 / det), Bv = gv_mul(gv_sub(gv_mul(e1, du2), gv_mul(e2, du1)), 1 / det); Tu = gv_norm(gv_mad(Tu, H, -gv_dot(Tu, H))); GV3 Bi = gv_cross(H, Tu); if (gv_dot(Bi, Bv) < 0) Bi = gv_mul(Bi, -1);      /* Bv = -dP/dv: o verde aponta para cima da imagem */
                    smf_tap(im, tu, tv, 0, k4); const double nx = (k4[0] * 2 - 1) * M->nscale, ny = (k4[1] * 2 - 1) * M->nscale, nz = si_max(k4[2] * 2 - 1, .02); H = gv_norm(gv_add(gv_mul(H, nz), gv_add(gv_mul(Tu, nx), gv_mul(Bi, ny)))); }
            }
            T = gv_norm(gv_mad(T, N, -gv_dot(T, N))); const GV3 Bt = gv_mul(gv_cross(N, T), l->tg[3 * t][3] < 0 ? -1 : 1); float *z = a[(size_t)(y - y0) * W + x]; const float al = c[3];
            const float add[14] = {c[0], c[1], c[2], al, ro, me, (float)gv_dot(H, T), (float)gv_dot(H, Bt), (float)gv_dot(H, N), em[0], em[1], em[2], 1, b->ao ? (float)(L[0] * b->ao[l->t[t][0]] + L[1] * b->ao[l->t[t][1]] + L[2] * b->ao[l->t[t][2]]) : 1}; for (int e = 0; e < 14; e++) z[e] += add[e];
        }
    }
    for (int y = y0; y < y1; y++) for (int x = 0; x < W; x++) {
        const float *z = a[(size_t)(y - y0) * W + x]; const size_t i = (size_t)y * W + x; if (!(z[12] > 0)) continue; const double k = 1 / z[12]; o->cov[i] = 255;
        for (int e = 0; e < 3; e++) o->base[4 * i + e] = smf_srgb(z[e] * k); o->base[4 * i + 3] = smf_u8(z[3] * k); o->orm[3 * i] = smf_u8(z[13] * k); o->orm[3 * i + 1] = smf_u8(z[4] * k); o->orm[3 * i + 2] = smf_u8(z[5] * k);
        GV3 n = gv(z[6], z[7], si_max(z[8], .05 * z[12])); n = gv_norm(n); o->nrm[3 * i] = smf_u8(n.x * .5 + .5); o->nrm[3 * i + 1] = smf_u8(n.y * .5 + .5); o->nrm[3 * i + 2] = smf_u8(n.z * .5 + .5); if (o->emis) for (int e = 0; e < 3; e++) o->emis[3 * i + e] = smf_srgb(z[9 + e] * k);
    }
    free(a); __atomic_fetch_add(&o->miss, miss, __ATOMIC_RELAXED); __atomic_fetch_add(&o->hit, hit, __ATOMIC_RELAXED);
}
/* preenche o que ficou entre os recortes com a cor de perto: sem isso o fundo vaza nos niveis menores da textura */
static void smf_spread(uint8_t *p, int c, const uint8_t *cov, int W) {
    if (W < 2) return; const int H = W / 2; uint8_t *q = xalloc((size_t)H * H, (size_t)c), *d = xalloc((size_t)H * H, 1);
    for (int y = 0; y < H; y++) for (int x = 0; x < H; x++) { int s[4] = {0}, n = 0; for (int k = 0; k < 4; k++) { const size_t i = (size_t)(2 * y + (k >> 1)) * W + 2 * x + (k & 1); if (cov[i]) { n++; for (int e = 0; e < c; e++) s[e] += p[(size_t)c * i + e]; } } if (n) { const size_t j = (size_t)y * H + x; d[j] = 255; for (int e = 0; e < c; e++) q[(size_t)c * j + e] = (uint8_t)((s[e] + n / 2) / n); } }
    smf_spread(q, c, d, H); for (int y = 0; y < W; y++) for (int x = 0; x < W; x++) { const size_t i = (size_t)y * W + x; if (!cov[i]) memcpy(p + (size_t)c * i, q + (size_t)c * ((size_t)(y / 2 < H ? y / 2 : H - 1) * H + (x / 2 < H ? x / 2 : H - 1)), (size_t)c); }
    free(q); free(d);
}
static SmfMaps smf_bake(const SmfHigh *h, const SmfTree *tr, const GeoMesh *l, int W, int ss, double cage, int whole, double loose, const SmfPhoto *photo) {      /* whole: toca qualquer parte e grupo */
    SmfMaps o; memset(&o, 0, sizeof o); o.W = W; const size_t n = (size_t)W * W; o.base = xalloc(n, 4); o.orm = xalloc(n, 3); o.nrm = xalloc(n, 3); o.cov = xalloc(n, 1); int em = 0; for (int t = 0; t < h->m.nt && !em; t++) { const SiMat *M = &h->m.M[h->m.T[t].mat]; em = M->emis[0] + M->emis[1] + M->emis[2] > 0; } if (em) o.emis = xalloc(n, 3);
    smf_lut(); float *ao = smf_ao(l); SmfBake b = {h, tr, l, &o, cage, ss, W < 256 ? 8 : W / 32, whole, loose, ao, photo, smf_steel(h)}; smf_each(b.bands, smf_bake_band, &b); free(ao); int lit = 0; if (o.emis) { for (size_t i = 0; i < 3 * n && !lit; i++) lit = o.emis[i] > 8; if (!lit) { free(o.emis); o.emis = NULL; } }
    smf_spread(o.base, 4, o.cov, W); smf_spread(o.orm, 3, o.cov, W); smf_spread(o.nrm, 3, o.cov, W); if (o.emis) smf_spread(o.emis, 3, o.cov, W); return o;
}
static SmfMaps smf_half(const SmfMaps *a) {      /* metade do lado: textura das copias de distancia */
    SmfMaps o; memset(&o, 0, sizeof o); const int W = a->W, H = o.W = W / 2; const uint8_t *src[4] = {a->base, a->orm, a->nrm, a->emis}; uint8_t **dst[4] = {&o.base, &o.orm, &o.nrm, &o.emis}; o.cov = xalloc((size_t)H * H, 1); memset(o.cov, 255, (size_t)H * H);
    for (int k = 0; k < 4; k++) if (src[k]) { const int c = k ? 3 : 4; uint8_t *q = *dst[k] = xalloc((size_t)H * H, (size_t)c); for (int y = 0; y < H; y++) for (int x = 0; x < H; x++) for (int e = 0; e < c; e++) { int s = 2; for (int i = 0; i < 4; i++) s += src[k][((size_t)(2 * y + (i >> 1)) * W + 2 * x + (i & 1)) * c + e]; q[((size_t)y * H + x) * c + e] = (uint8_t)(s / 4); } }
    return o;
}
