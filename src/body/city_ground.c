/* ---------- body/city_ground.c: o relevo moldado as ruas e o chao recortado ----------
 * Um so campo de altura para tudo: o relevo e nivelado sob ruas, construcoes e leitos, e cada piso usa essa mesma altura, entao nada atravessa
 * nada e nao ha fresta. Os pisos saem do recorte de cada triangulo por distancias (a pista e onde a distancia ate a borda e negativa): cruzamento,
 * rotatoria e curva de guia resolvem-se sozinhos, sem caso especial. A uniao com canto arredondado e a "round union" de campos de distancia. */
typedef struct { double x, z, ux, uz, hw; int st, paint, mapped; } CiCr;      /* travessia: centro, sentido da rua */
typedef struct { double fr, fs, fp, fc, fn, fa, flat, e, ep, y, yp; int st, sp, mr, mp; } CiRd;      /* distancias: pista, calcada, caminho, pista com guia, pista sem guia; fa: pista de asfalto; flat: quanto passou da ponta reta de uma rua; e ep: ate a borda de fora da rua e do caminho; y yp: cotas */
static struct { int nx, nz, sub; double f; float *fa, *fr, *fs, *fp, *fc, *cb, *fb, *fw, *lv, *tr; short *ld; unsigned char *mr, *mp; WoTer ter; CiCr *cr; int ncr; int *vm, *vi; } g_cgr;

static void ci_road(double x, double z, CiRd *o) {
    struct { int st; double d, ux, uz; } c[24]; int n = 0; *o = (CiRd){1e9, 1e9, 1e9, 1e9, 1e9, 1e9, -1e9, 1e9, 1e9, 0, 0, -1, -1, WM_ASPHALT, WM_CONCRETE}; double sy = 0, sw = 0, py = 0, pw = 0, bn = 1e9, bo = 1e9;
    CI_NEAR(&g_cn.sb, x, z, k) {
        const CiSg *s = &g_cn.sg[k]; const CiSt *q = &g_cn.st[s->st]; double t; const double c0 = sqrt(ci_seg2(x, z, (CiPt){s->x0, s->z0}, (CiPt){s->x1, s->z1}, &t)), d0 = c0 - s->hw, y = wo_lerp(s->y0, s->y1, t);
        if (d0 > 24) continue;
        double d = d0, past = -1e9, lat = c0; if (s->cut) { const double l = hypot(s->x1 - s->x0, s->z1 - s->z0) + 1e-9, a = ((x - s->x0) * (s->x1 - s->x0) + (z - s->z0) * (s->z1 - s->z0)) / l; if ((s->cut & 1) && -a > past) past = -a; if ((s->cut & 2) && a - l > past) past = a - l; if (past > 0) { lat = sqrt(wo_max(0, c0 * c0 - past * past)); d = wo_max(lat - s->hw, past - 0.3); if (lat < s->hw + wo_max(s->sw[0], s->sw[1]) + 1) o->flat = wo_max(o->flat, past); } }
        const double g = wo_max(d0, 0) + 0.3, w = 1 / (g * g * g);
        if (g_cs[q->cls].path) { py += w * y; pw += w; if (d < o->fp) { o->fp = d; o->sp = s->st; o->mp = q->mat; } o->ep = wo_min(o->ep, d); continue; }
        const double side = (s->x1 - s->x0) * (z - s->z0) - (s->z1 - s->z0) * (x - s->x0), wk = s->sw[side > 0]; sy += w * y; sw += w;
        if (wk > 0) o->fs = wo_min(o->fs, past > 0 ? wo_max(lat - s->hw - wk, past - 0.3) : d - wk);
        o->e = wo_min(o->e, d0 - wk); if (q->mat == WM_ASPHALT) o->fa = wo_min(o->fa, d); if (!q->curb) o->fn = wo_min(o->fn, d);
        if (d < bn) { bn = d; o->st = s->st; }
        if (q->mat != WM_ASPHALT && d < bo) { bo = d; o->mr = q->mat; }
        int i = 0; while (i < n && c[i].st != s->st) i++;
        if (i == n) { if (n == 24) continue; c[n].st = s->st; c[n++].d = 1e9; }
        if (d < c[i].d) { const double l = hypot(s->x1 - s->x0, s->z1 - s->z0) + 1e-9; c[i].d = d; c[i].ux = (s->x1 - s->x0) / l; c[i].uz = (s->z1 - s->z0) / l; }
    }
    if (sw > 0) o->y = sy / sw;
    if (pw > 0) o->yp = py / pw;
    for (int i = 1; i < n; i++) for (int j = i; j && (c[j].d < c[j - 1].d || (c[j].d == c[j - 1].d && c[j].st < c[j - 1].st)); j--) { const typeof(c[0]) t = c[j]; c[j] = c[j - 1]; c[j - 1] = t; }
    if (!n) return;
    double f = c[0].d; for (int i = 1; i < n && c[i].d < 6; i++) { const double sn = fabs(c[0].ux * c[i].uz - c[0].uz * c[i].ux), slim = g_cn.st[c[0].st].cls >= CS_SERVICE || g_cn.st[c[i].st].cls >= CS_SERVICE ? 2.6 : 5, R = slim * wo_smooth(0.2, 0.75, sn); if (R < 0.3) continue; const double u = wo_max(R - f, 0), v = wo_max(R - c[i].d, 0); f = wo_max(R, wo_min(f, c[i].d)) - sqrt(u * u + v * v); }
    o->fr = f; o->fc = g_cn.st[o->st].curb ? f : 1e9;
}
/* rebaixo da guia na travessia: 0 na guia, 1 na altura da calcada */
static double ci_ramp(double x, double z) {
    double k = 1; for (int i = 0; i < g_cgr.ncr; i++) { const CiCr *c = &g_cgr.cr[i]; const double dx = x - c->x, dz = z - c->z; if (fabs(dx) > 14 || fabs(dz) > 14) continue; const double u = fabs(dx * c->ux + dz * c->uz), s = fabs(-dx * c->uz + dz * c->ux) - c->hw; if (s > 2.2 || u > 2.2) continue; k = wo_min(k, wo_max(wo_clamp(s / WO_RAMP, 0, 1), wo_smooth(0.9, 2.0, u))); }
    return k;
}
/* travessias: as do mapa, e uma por braco nos cruzamentos de ruas com calcada onde o mapa nao tem nenhuma por perto */
static void ci_crossings(void) {
    int *ar = wo_alloc((size_t)(g_cn.nv + 1) * sizeof *ar); for (int i = 0; i < g_cn.nst; i++) { const CiSt *s = &g_cn.st[i]; if (g_cs[s->cls].path || s->cls == CS_SERVICE) continue; for (int k = 0; k < s->nv; k++) ar[g_cn.vi[s->v0 + k]] += k && k + 1 < s->nv ? 2 : 1; }
    for (int pass = 0; pass < 2; pass++) for (int i = 0; i < g_cn.nst; i++) {
        const CiSt *s = &g_cn.st[i]; if (g_cs[s->cls].path || s->bridge || s->cls <= CS_TRUNK) continue;
        for (int k = 0; k < s->nv; k++) {
            const CiV *v = ST_V(s, k); const int vi = g_cn.vi[s->v0 + k];
            if (!pass) { if (v->node < 0) continue; const CiNode *n = &g_cm.nd[v->node]; if (!ci_is(n->t0, n->nt, "highway", "crossing") && !ci_is(n->t0, n->nt, "crossing", "*")) continue; const CiV *a = ST_V(s, k ? k - 1 : 0), *b = ST_V(s, k + 1 < s->nv ? k + 1 : k); const double l = hypot(b->x - a->x, b->z - a->z) + 1e-9; *WO_PUSH(g_cgr.cr, g_cgr.ncr) = (CiCr){v->x, v->z, (b->x - a->x) / l, (b->z - a->z) / l, s->hw, i, !ci_is(n->t0, n->nt, "crossing", "unmarked") && !ci_is(n->t0, n->nt, "crossing:markings", "no"), 1}; continue; }
            if (ar[vi] < 3 || !s->curb || s->round) continue;
            double other = 0; int main_ = s->cls <= CS_TERTIARY, bare = 0; for (int j = 0; j < g_cn.nst; j++) if (j != i && !g_cs[g_cn.st[j].cls].path && g_cn.st[j].cls != CS_SERVICE) for (int m = 0; m < g_cn.st[j].nv; m++) if (g_cn.vi[g_cn.st[j].v0 + m] == vi) { other = wo_max(other, g_cn.st[j].hw); main_ |= g_cn.st[j].cls <= CS_TERTIARY; bare |= !g_cn.st[j].curb; }
            if (other <= 0 || bare) continue;
            for (int dir = -1; dir <= 1; dir += 2) {      /* anda pelo braco ate passar a curva da guia da outra rua */
                double go = other + 3.6; int m = k; while (m + dir >= 0 && m + dir < s->nv) { const CiV *a = ST_V(s, m), *b = ST_V(s, m + dir); const double l = hypot(b->x - a->x, b->z - a->z); if (go <= l && l > 1e-6) {
                        const double x = a->x + (b->x - a->x) * go / l, z = a->z + (b->z - a->z) * go / l; int near = 0; for (int c = 0; c < g_cgr.ncr; c++) near |= hypot(g_cgr.cr[c].x - x, g_cgr.cr[c].z - z) < (g_cgr.cr[c].mapped ? 22 : 7);
                        if (!near) *WO_PUSH(g_cgr.cr, g_cgr.ncr) = (CiCr){x, z, (b->x - a->x) / l, (b->z - a->z) / l, s->hw, i, main_, 0};
                        break; } go -= l; m += dir; }
            }
        }
    }
    wo_free(ar);
}
/* campos e relevo; uma vez por pedido */
static double *g_ci_base;      /* cota do terreno de cada construcao */
/* bairro denso, antigo ou de predios: o chao em volta das construcoes e pavimentado, nao gramado. Metros a mais de piso, num quadro de 16 m */
static double ci_paved(double x, double z) {
    static float g[130 * 130]; const int w = 130; const double u = wo_clamp((x + g_cn.X / 2) / 16, 0, w - 2), v = wo_clamp((z + g_cn.Z / 2) / 16, 0, w - 2);
    if (!g_ncsa) return 0;
    if (g_cp_new) { g_cp_new = 0; for (int i = 0; i < w * w; i++) { const double a = i % w * 16 - g_cn.X / 2, b = i / w * 16 - g_cn.Z / 2; double o = 0, n = 0; if (a < g_cn.X / 2 + 17 && b < g_cn.Z / 2 + 17) ci_age(a, b, &o, &n); g[i] = (float)(14 * wo_clamp((wo_max(o, n) - 0.35) / 0.3, 0, 1)); } }
    const int i = (int)u, j = (int)v; const double a = u - i, b = v - j; const float *q = &g[j * w + i]; return wo_lerp(wo_lerp(q[0], q[1], a), wo_lerp(q[w], q[w + 1], a), b);
}
static void ci_fields(double cell) {
    memset(&g_cgr, 0, sizeof g_cgr); g_cgr.sub = 2; const int cx = (int)(g_cn.X / cell + 0.5), cz = (int)(g_cn.Z / cell + 0.5); WoTer T = {cx + 1, cz + 1, cell, -g_cn.X / 2, -g_cn.Z / 2, NULL}; T.h = wo_alloc((size_t)T.nx * T.nz * sizeof(double)); g_cgr.tr = wo_alloc((size_t)T.nx * T.nz * 4); ci_crossings();
    for (int j = 0; j < T.nz; j++) for (int i = 0; i < T.nx; i++) {
        const double x = T.ox + i * cell, z = T.oz + j * cell; CiRd r; ci_road(x, z, &r); double lv, h = ci_nat(x, z); const double w = ci_wet(x, z, &lv);
        if (w < 0) h = lv - 0.35 - wo_min(1.8, -w * 0.4); else if (w < 9) h = wo_max(lv + 0.12 + wo_min(w, 2) * 0.12, wo_lerp(lv + 0.2, h, wo_smooth(0, 9, w)));
        const double tp = 1 - wo_smooth(1.0 * cell, 1.0 * cell + 3, r.ep), t = 1 - wo_smooth(1.5 * cell, 1.5 * cell + 7, r.e); if (tp > 0) h = wo_lerp(h, r.yp, tp);
        if (t > 0) h = wo_lerp(h, r.y, t);
        T.h[(size_t)j * T.nx + i] = h; g_cgr.tr[(size_t)j * T.nx + i] = (float)wo_max(t, r.ep < cell * 1.1 ? 1 : 0);
    }
    g_sc.ter = T; g_cgr.ter = T;
    /* chao plano sob cada construcao, na cota do meio do contorno dela; perto da rua a rua manda */
    g_ci_base = wo_alloc((size_t)(g_cn.nbd + 1) * sizeof(double));
    for (int i = 0; i < g_cn.nbd; i++) { const CiPoly *q = &g_cn.bd[i]; const int n = q->rs[1]; double *h = wo_alloc((size_t)n * 2 * sizeof *h); for (int k = 0; k < n; k++) { const CiPt a = q->p[k], b = q->p[(k + 1) % n]; h[2 * k] = wo_h(a.x, a.z); h[2 * k + 1] = wo_h((a.x + b.x) / 2, (a.z + b.z) / 2); } qsort(h, (size_t)n * 2, sizeof *h, ci_dcmp); g_ci_base[i] = h[n]; wo_free(h); }
    double *nh = wo_alloc((size_t)T.nx * T.nz * sizeof *nh); memcpy(nh, T.h, (size_t)T.nx * T.nz * sizeof *nh);
    for (int j = 0; j < T.nz; j++) for (int i = 0; i < T.nx; i++) { const size_t k = (size_t)j * T.nx + i; int b; const double d = ci_edge(T.ox + i * cell, T.oz + j * cell, &b); if (b < 0 || d > 6 + cell) continue; const double w = (1 - wo_smooth(cell * 1.2, cell + 5, d)) * (1 - g_cgr.tr[k]); if (w > 0 && ci_wet(T.ox + i * cell, T.oz + j * cell, NULL) > 1) nh[k] = wo_lerp(T.h[k], g_ci_base[b], w); }
    memcpy(T.h, nh, (size_t)T.nx * T.nz * sizeof *nh); wo_free(nh);
    /* o terreno fica por baixo do tabuleiro das pontes */
    for (int i = 0; i < g_cn.nst; i++) { const CiSt *s = &g_cn.st[i]; if (!s->bridge) continue; double acc = 0; for (int k = 0; k + 1 < s->nv; k++) {
        const CiV *a = ST_V(s, k), *b = ST_V(s, k + 1); const double l = hypot(b->x - a->x, b->z - a->z), R = s->hw + wo_max(0.35, wo_max(s->sw[0], s->sw[1])) + cell * 0.8; const int i0 = (int)wo_max(0, (wo_min(a->x, b->x) - R - T.ox) / cell), i1 = (int)wo_min(T.nx - 1, (wo_max(a->x, b->x) + R - T.ox) / cell), j0 = (int)wo_max(0, (wo_min(a->z, b->z) - R - T.oz) / cell), j1 = (int)wo_min(T.nz - 1, (wo_max(a->z, b->z) + R - T.oz) / cell);
        for (int j = j0; j <= j1; j++) for (int c = i0; c <= i1; c++) { const double x = T.ox + c * cell, z = T.oz + j * cell, t = ((x - a->x) * (b->x - a->x) + (z - a->z) * (b->z - a->z)) / wo_max(l * l, 1e-9); if (t < 0 || t > 1 || fabs((x - a->x) * (b->z - a->z) - (z - a->z) * (b->x - a->x)) > R * l) continue; const double at = acc + t * l, end = wo_min(at, s->len - at); double *h = &T.h[(size_t)j * T.nx + c]; *h = wo_min(*h, wo_lerp(a->y, b->y, t) - 0.03 - wo_clamp((end - cell) * 0.5, 0, 0.9)); }
        acc += l; } }
    /* malha fina */
    const int S = g_cgr.sub, NX = cx * S + 1, NZ = cz * S + 1; const size_t N = (size_t)NX * NZ; g_cgr.nx = NX; g_cgr.nz = NZ; g_cgr.f = cell / S;
    float **F[] = {&g_cgr.fa, &g_cgr.fr, &g_cgr.fs, &g_cgr.fp, &g_cgr.fc, &g_cgr.cb, &g_cgr.fb, &g_cgr.fw, &g_cgr.lv}; for (int i = 0; i < 9; i++) *F[i] = wo_alloc(N * 4);
    g_cgr.ld = wo_alloc(N * 2); g_cgr.mr = wo_alloc(N); g_cgr.mp = wo_alloc(N); g_cgr.vm = wo_alloc(N * 4); g_cgr.vi = wo_alloc(N * 4);
    for (int j = 0; j < NZ; j++) for (int i = 0; i < NX; i++) {
        const size_t k = (size_t)j * NX + i; const double x = T.ox + i * g_cgr.f, z = T.oz + j * g_cgr.f; CiRd r; ci_road(x, z, &r); double lv; const double w = ci_wet(x, z, &lv);
        g_cgr.fr[k] = (float)r.fr; g_cgr.fa[k] = (float)r.fa; g_cgr.fs[k] = (float)r.fs; g_cgr.fp[k] = (float)r.fp; g_cgr.fc[k] = (float)r.fc; g_cgr.cb[k] = (float)(WS(WS_CURB) * wo_clamp(r.fn / 3, 0, 1) * (r.e < 6 ? ci_ramp(x, z) : 1) * (r.flat > 0 ? 0 : 1)); g_cgr.fb[k] = (float)(ci_edge(x, z, NULL) - ci_paved(x, z)); g_cgr.fw[k] = (float)wo_max(w, 0.7 - wo_min(r.e, r.ep)); g_cgr.lv[k] = (float)lv; g_cgr.mr[k] = (unsigned char)r.mr; g_cgr.mp[k] = (unsigned char)r.mp; g_cgr.ld[k] = -1;
    }
    for (int q = wo_min(g_cn.nld, 32000) - 1; q >= 0; q--) {      /* do maior para o menor: o ultimo a pintar e o que vence */
        const CiPoly *p = &g_cn.ld[q].q; const int i0 = (int)wo_max(0, floor((p->x0 - T.ox) / g_cgr.f)), i1 = (int)wo_min(NX - 1, ceil((p->x1 - T.ox) / g_cgr.f)), j0 = (int)wo_max(0, floor((p->z0 - T.oz) / g_cgr.f)), j1 = (int)wo_min(NZ - 1, ceil((p->z1 - T.oz) / g_cgr.f));
        for (int j = j0; j <= j1; j++) for (int i = i0; i <= i1; i++) if (ci_in(p, T.ox + i * g_cgr.f, T.oz + j * g_cgr.f)) g_cgr.ld[(size_t)j * NX + i] = (short)q;
    }
}
/* valor de um campo fino no ponto */
static double ci_f(const float *f, double x, double z) { const double u = wo_clamp((x - g_cgr.ter.ox) / g_cgr.f, 0, g_cgr.nx - 1.001), v = wo_clamp((z - g_cgr.ter.oz) / g_cgr.f, 0, g_cgr.nz - 1.001); const int i = (int)u, j = (int)v; const double a = u - i, b = v - j; const float *h = f + (size_t)j * g_cgr.nx + i; return a >= b ? h[0] + (h[1] - h[0]) * a + (h[g_cgr.nx + 1] - h[1]) * b : h[0] + (h[g_cgr.nx] - h[0]) * b + (h[g_cgr.nx + 1] - h[g_cgr.nx]) * a; }
static double ci_top(double x, double z) { return wo_h(x, z) + (ci_f(g_cgr.fr, x, z) >= 0 ? ci_f(g_cgr.cb, x, z) : 0); }      /* onde se pisa */
static int ci_landat(double x, double z) { const int i = (int)((x - g_cgr.ter.ox) / g_cgr.f + 0.5), j = (int)((z - g_cgr.ter.oz) / g_cgr.f + 0.5); return i < 0 || j < 0 || i >= g_cgr.nx || j >= g_cgr.nz ? -1 : g_cgr.ld[(size_t)j * g_cgr.nx + i]; }

/* ---- malhas por quadra de 128 m: o motor do jogo descarta o que nao ve ---- */
#define CI_TILE 128.0
static struct { uint32_t key[8192]; int id[8192]; } g_ci_mh;
static int ci_mesh(const char *what, int mat, int color, int solid, double x, double z) {      /* indice em g_sc.m */
    const int tx = (int)floor((x + g_cn.X / 2) / CI_TILE), tz = (int)floor((z + g_cn.Z / 2) / CI_TILE); uint32_t h = 2166136261u; for (const char *p = what; *p; p++) h = (h ^ (unsigned char)*p) * 16777619u;
    h = (uint32_t)wo_mix((uint64_t)h << 32 ^ (uint64_t)(uint32_t)((tx + 8) * 64 + tz + 8) << 12 ^ (uint64_t)(mat * 4 + color * 2 + solid)) | 1;
    uint32_t a = h & 8191; for (; g_ci_mh.key[a]; a = (a + 1) & 8191) if (g_ci_mh.key[a] == h) return g_ci_mh.id[a];
    char *nm = wo_alloc(64); snprintf(nm, 64, "%s_%s_%d_%d", what, g_wm[mat].name, tx < 0 ? 0 : tx, tz < 0 ? 0 : tz); wo_mesh(nm, mat, color, solid); g_ci_mh.key[a] = h; return g_ci_mh.id[a] = g_sc.nm - 1;
}
static WoV ci_nrm(double x, double z) { const double e = g_cgr.ter.cell; return wo_norm(wo_v(wo_h(x - e, z) - wo_h(x + e, z), 2 * e, wo_h(x, z - e) - wo_h(x, z + e))); }
static void ci_quad(int m, WoV a, WoV b, WoV c, WoV d, const double *col) {      /* anti-horario visto de fora */
    WoV n = wo_cross(wo_sub(b, a), wo_sub(d, a)); if (wo_len(n) < 1e-9) n = wo_cross(wo_sub(c, b), wo_sub(d, b));
    if (wo_len(n) < 1e-7) return;
    n = wo_norm(n); WoMesh *q = &g_sc.m[m]; const int i = wo_vtx(q, a, n, col); wo_vtx(q, b, n, col); wo_vtx(q, c, n, col); wo_vtx(q, d, n, col);
    if (wo_len(wo_cross(wo_sub(b, a), wo_sub(c, a))) > 1e-7) wo_tri(q, i, i + 1, i + 2);
    if (wo_len(wo_cross(wo_sub(c, a), wo_sub(d, a))) > 1e-7) wo_tri(q, i, i + 2, i + 3);
}
static void ci_tri3(int m, WoV a, WoV b, WoV c, const double *col) { WoV n = wo_cross(wo_sub(b, a), wo_sub(c, a)); if (wo_len(n) < 1e-7) return; n = wo_norm(n); WoMesh *q = &g_sc.m[m]; const int i = wo_vtx(q, a, n, col); wo_vtx(q, b, n, col); wo_vtx(q, c, n, col); wo_tri(q, i, i + 1, i + 2); }

/* pedaco convexo de um triangulo fino: pontos em coordenadas do triangulo, para que qualquer campo dos tres cantos valha neles */
typedef struct { int n; double a[16], b[16]; } CiFp;
static double ci_fv(const CiFp *p, int i, const double f[3]) { return f[0] * (1 - p->a[i] - p->b[i]) + f[1] * p->a[i] + f[2] * p->b[i]; }
static void ci_split(const CiFp *p, const double f[3], double lim, CiFp *lo, CiFp *hi) {      /* lo: f < lim */
    lo->n = hi->n = 0; double v[16]; int neg = 0, pos = 0; for (int i = 0; i < p->n; i++) { v[i] = ci_fv(p, i, f) - lim; if (fabs(v[i]) < 1e-7) v[i] = 0; neg += v[i] < 0; pos += v[i] > 0; }
    if (!neg) { *hi = *p; return; }
    if (!pos) { *lo = *p; return; }
#define ADD(q, x, y) do { if ((q)->n < 16) { (q)->a[(q)->n] = (x); (q)->b[(q)->n++] = (y); } } while (0)
    for (int i = 0, j = 1; i < p->n; i++, j = (i + 1) % p->n) { if (v[i] <= 0) ADD(lo, p->a[i], p->b[i]); if (v[i] >= 0) ADD(hi, p->a[i], p->b[i]); if ((v[i] < 0 && v[j] > 0) || (v[i] > 0 && v[j] < 0)) { const double t = v[i] / (v[i] - v[j]), x = p->a[i] + (p->a[j] - p->a[i]) * t, y = p->b[i] + (p->b[j] - p->b[i]) * t; ADD(lo, x, y); ADD(hi, x, y); } }
#undef ADD
}
typedef struct { double x[3], z[3], fr[3], cb[3]; size_t k[3]; int raise; } CiTri;
static double ci_noise(double x, double z) { return 0.80 + 0.20 * wo_clamp(0.5 + 0.8 * wo_fbm(g_cn.seed + 5, x * 0.045, z * 0.045, 3), 0, 1); }
static void ci_lay(const CiFp *p, const CiTri *T, const char *what, int mat) {      /* poe o pedaco no chao */
    if (p->n < 3) return;
    const double cx = (T->x[0] + T->x[1] + T->x[2]) / 3, cz = (T->z[0] + T->z[1] + T->z[2]) / 3; const int tint = mat == WM_GRASS || mat == WM_SOIL, m = ci_mesh(what, mat, tint, 1, cx, cz); int id[16];
    for (int i = 0; i < p->n; i++) {
        const int corner = p->a[i] == 0 && p->b[i] == 0 ? 0 : p->a[i] == 1 ? 1 : p->b[i] == 1 ? 2 : -1; if (corner >= 0 && g_cgr.vm[T->k[corner]] == m * 2 + 1 + T->raise) { id[i] = g_cgr.vi[T->k[corner]]; continue; }
        const double x = ci_fv(p, i, T->x), z = ci_fv(p, i, T->z), y = wo_h(x, z) + (T->raise ? ci_fv(p, i, T->cb) : 0); double c[3]; if (tint) { c[0] = c[1] = c[2] = ci_noise(x, z); c[0] *= 1.0; c[2] *= 0.96; }
        id[i] = wo_vtx(&g_sc.m[m], wo_v(x, y, z), ci_nrm(x, z), tint ? c : NULL); if (corner >= 0) { g_cgr.vm[T->k[corner]] = m * 2 + 1 + T->raise; g_cgr.vi[T->k[corner]] = id[i]; }
    }
    for (int i = 2; i < p->n; i++) { const double ax = p->a[i - 1] - p->a[0], az = p->b[i - 1] - p->b[0], bx = p->a[i] - p->a[0], bz = p->b[i] - p->b[0]; if (fabs(ax * bz - az * bx) < 1e-7) continue; wo_tri(&g_sc.m[m], id[0], id[i], id[i - 1]); }
}
static void ci_cut_tri(CiTri *T, int whole) {
#define G(f) {g_cgr.f[T->k[0]], g_cgr.f[T->k[1]], g_cgr.f[T->k[2]]}
    const double fr[3] = G(fr), fs[3] = G(fs), fp[3] = G(fp), fc[3] = G(fc), fb[3] = G(fb), cb[3] = G(cb); memcpy(T->fr, fr, sizeof fr); memcpy(T->cb, cb, sizeof cb);
    CiFp all = {3, {0, 1, 0}, {0, 0, 1}}, in, out, q; int m = 0; for (int i = 1; i < 3; i++) if (fr[i] < fr[m]) m = i;
    ci_split(&all, fr, 0, &in, &out); T->raise = 0; { const double fa[3] = G(fa); CiFp as, ot; const double top = wo_max(cb[0], wo_max(cb[1], cb[2])); if (!whole && top > 0.05 && in.n > 2) { CiFp mid, gut; ci_split(&in, fr, -0.34, &mid, &gut); ci_lay(&gut, T, "gutter", WM_CONCRETE); in = mid; } if (g_cgr.mr[T->k[m]] == WM_ASPHALT) as = in, ot.n = 0; else ci_split(&in, fa, 0, &as, &ot); ci_lay(&as, T, "road", WM_ASPHALT); ci_lay(&ot, T, "road", g_cgr.mr[T->k[m]]); } if (out.n < 3) return;
    T->raise = 1;
    if (!whole) for (int i = 0; i < out.n; i++) {      /* espelho da guia: onde o pedaco de fora encosta na pista */
        const int j = (i + 1) % out.n; if (fabs(ci_fv(&out, i, fr)) > 1e-6 || fabs(ci_fv(&out, j, fr)) > 1e-6) continue;
        const double ha = ci_fv(&out, i, cb), hb = ci_fv(&out, j, cb); if (ha < 0.004 && hb < 0.004) continue;
        const double ax = ci_fv(&out, i, T->x), az = ci_fv(&out, i, T->z), bx = ci_fv(&out, j, T->x), bz = ci_fv(&out, j, T->z), ya = wo_h(ax, az), yb = wo_h(bx, bz); if (hypot(ax - bx, az - bz) < 1e-4) continue;
        ci_quad(ci_mesh("curb", WM_CURB, 0, 1, ax, az), wo_v(bx, yb, bz), wo_v(ax, ya, az), wo_v(ax, ya + ha, az), wo_v(bx, yb + hb, bz), NULL);
    }
    ci_split(&out, fc, WS(WS_CURB), &in, &q); ci_lay(&in, T, "curb", WM_CURB); out = q; if (out.n < 3) return;
    ci_split(&out, fs, 0, &in, &q); ci_lay(&in, T, "sidewalk", g_region->stone ? WM_PAVER : WM_CONCRETE); out = q; if (out.n < 3) return;
    m = 0; for (int i = 1; i < 3; i++) if (fp[i] < fp[m]) m = i;
    ci_split(&out, fp, 0, &in, &q); ci_lay(&in, T, "path", g_cgr.mp[T->k[m]]); out = q; if (out.n < 3) return;
    int ids[3], n = 0; for (int i = 0; i < 3; i++) { const int l = g_cgr.ld[T->k[i]]; int dup = l < 0; for (int j = 0; j < n; j++) dup |= ids[j] == l; if (!dup) ids[n++] = l; }
    for (int i = 1; i < n; i++) for (int j = i; j && ids[j] < ids[j - 1]; j--) { const int t = ids[j]; ids[j] = ids[j - 1]; ids[j - 1] = t; }
    for (int i = 0; i < n && out.n > 2; i++) {
        const CiLand *l = &g_cn.ld[ids[i]]; if (l->kind == CL_ZONE) continue;
        double d[3]; int in3 = 1; for (int k = 0; k < 3; k++) in3 &= g_cgr.ld[T->k[k]] == ids[i];
        if (in3) d[0] = d[1] = d[2] = -1; else for (int k = 0; k < 3; k++) d[k] = ci_sdf(&l->q, T->x[k], T->z[k]);
        ci_split(&out, d, 0, &in, &q); ci_lay(&in, T, l->what, l->mat); out = q;
    }
    if (out.n < 3) return;
    double sl[3]; for (int i = 0; i < 3; i++) { const WoV n = ci_nrm(T->x[i], T->z[i]); sl[i] = 1 - sqrt(wo_max(0, 1 - n.y * n.y)) / n.y; }      /* barranco de mais de 45 graus: pedra */
    ci_split(&out, sl, 0, &in, &q); ci_lay(&in, T, "slope", WM_ROCK); out = q; if (out.n < 3) return;
    ci_split(&out, fb, 0.9, &in, &q); ci_lay(&in, T, "apron", WM_CONCRETE); ci_lay(&q, T, "ground", WM_GRASS);
#undef G
}
static void ci_ground(void) {
    const int S = g_cgr.sub, NX = g_cgr.nx; const double f = g_cgr.f; memset(g_cgr.vm, 0, (size_t)NX * g_cgr.nz * 4);
    for (int j = 0; j + 1 < g_cgr.ter.nz; j++) for (int i = 0; i + 1 < g_cgr.ter.nx; i++) {
        /* quadro inteiro se nada muda dentro dele: mesma faixa de cada campo e nenhuma borda por perto */
        const size_t k0 = (size_t)j * S * NX + (size_t)i * S; int same = 1; const double tol = 1.5 * f;
        for (int b = 0; b <= S && same; b++) for (int a = 0; a <= S && same; a++) { const size_t k = k0 + (size_t)b * NX + a; same = fabs(g_cgr.fr[k]) > tol && (g_cgr.fr[k] > 0 || fabs(g_cgr.fa[k]) > tol) && (g_cgr.fr[k] < 0 || (fabs(g_cgr.fs[k]) > tol && (g_cgr.fs[k] < 0 || (fabs(g_cgr.fp[k]) > tol && fabs(g_cgr.fb[k] - 0.9f) > tol)))) && (g_cgr.fr[k] < 0) == (g_cgr.fr[k0] < 0) && (g_cgr.fs[k] < 0) == (g_cgr.fs[k0] < 0) && (g_cgr.fp[k] < 0) == (g_cgr.fp[k0] < 0) && (g_cgr.fb[k] < 0.9f) == (g_cgr.fb[k0] < 0.9f) && g_cgr.ld[k] == g_cgr.ld[k0] && g_cgr.mr[k] == g_cgr.mr[k0] && fabsf(g_cgr.cb[k] - g_cgr.cb[k0]) < 1e-6f; }
        const int step = same ? S : 1;
        for (int b = 0; b < S; b += step) for (int a = 0; a < S; a += step) {
            const int gi = i * S + a, gj = j * S + b, c[4][2] = {{gi, gj}, {gi + step, gj}, {gi + step, gj + step}, {gi, gj + step}};
            for (int h = 0; h < 2; h++) { CiTri T; const int w[3] = {0, h ? 2 : 1, h ? 3 : 2}; for (int q = 0; q < 3; q++) { T.x[q] = g_cgr.ter.ox + c[w[q]][0] * f; T.z[q] = g_cgr.ter.oz + c[w[q]][1] * f; T.k[q] = (size_t)c[w[q]][1] * NX + c[w[q]][0]; } ci_cut_tri(&T, same); }
        }
    }
    /* espelho d'agua: passa 1 m por baixo da margem, e quem desenha a beira e o relevo */
    for (int j = 0; j + 1 < g_cgr.nz; j++) for (int i = 0; i + 1 < NX; i++) {
        const int c[4][2] = {{i, j}, {i + 1, j}, {i + 1, j + 1}, {i, j + 1}}; const size_t k0 = (size_t)j * NX + i; if (g_cgr.fw[k0] > 1 && g_cgr.fw[k0 + 1] > 1 && g_cgr.fw[k0 + NX] > 1 && g_cgr.fw[k0 + NX + 1] > 1) continue;
        for (int h = 0; h < 2; h++) {
            const int w[3] = {0, h ? 2 : 1, h ? 3 : 2}; double x[3], z[3], fw[3], lv[3]; for (int q = 0; q < 3; q++) { const size_t k = (size_t)c[w[q]][1] * NX + c[w[q]][0]; x[q] = g_cgr.ter.ox + c[w[q]][0] * f; z[q] = g_cgr.ter.oz + c[w[q]][1] * f; fw[q] = g_cgr.fw[k]; lv[q] = g_cgr.lv[k]; }
            CiFp all = {3, {0, 1, 0}, {0, 0, 1}}, in, out; ci_split(&all, fw, 1.0, &in, &out); if (in.n < 3) continue;
            const int m = ci_mesh("water", WM_WATER, 0, 0, x[0], z[0]); int id[16]; for (int q = 0; q < in.n; q++) id[q] = wo_vtx(&g_sc.m[m], wo_v(ci_fv(&in, q, x), ci_fv(&in, q, lv), ci_fv(&in, q, z)), wo_v(0, 1, 0), NULL);
            for (int q = 2; q < in.n; q++) { const double ax = in.a[q - 1] - in.a[0], az = in.b[q - 1] - in.b[0], bx = in.a[q] - in.a[0], bz = in.b[q] - in.b[0]; if (fabs(ax * bz - az * bx) > 1e-7) wo_tri(&g_sc.m[m], id[0], id[q], id[q - 1]); }
        }
    }
}
/* ---- pontes: laje, guarda-corpo, calcada e pilares ---- */
static void ci_bridges(void) {
    for (int i = 0; i < g_cn.nst; i++) {
        const CiSt *s = &g_cn.st[i]; if (!s->bridge) continue;
        const int path = g_cs[s->cls].path && s->cls != CS_RAIL; const double sl = path ? 0.35 : wo_max(0.3, s->sw[0]), sr = path ? 0.35 : wo_max(0.3, s->sw[1]), th = path ? 0.3 : 0.55, H = 0.15; double acc = 0, last = 0; WoV P[4], Q[4]; int have = 0;
        for (int k = 0; k < s->nv; k++) {
            const CiV *v = ST_V(s, k), *a = ST_V(s, k ? k - 1 : 0), *b = ST_V(s, k + 1 < s->nv ? k + 1 : k); const double l = hypot(b->x - a->x, b->z - a->z) + 1e-9, nx = -(b->z - a->z) / l, nz = (b->x - a->x) / l;      /* n: direita do sentido */
            if (k) acc += hypot(v->x - ST_V(s, k - 1)->x, v->z - ST_V(s, k - 1)->z);
            const double o[4] = {-s->hw - sl, -s->hw, s->hw, s->hw + sr}; for (int e = 0; e < 4; e++) Q[e] = wo_v(v->x + nx * o[e], v->y + 0.02, v->z + nz * o[e]);
            if (have) {
                const WoV up = wo_v(0, H, 0), dn = wo_v(0, -th, 0); const int mr = ci_mesh("bridge", s->mat, 0, 1, v->x, v->z), mc = ci_mesh("bridge", WM_CONCRETE, 0, 1, v->x, v->z), mw = ci_mesh("bridge", path ? WM_CONCRETE : WM_PAVER, 0, 1, v->x, v->z), mk = ci_mesh("bridge", WM_CURB, 0, 1, v->x, v->z);
                ci_quad(mr, P[1], P[2], Q[2], Q[1], NULL);
                ci_quad(mw, wo_add(P[0], up), wo_add(P[1], up), wo_add(Q[1], up), wo_add(Q[0], up), NULL); ci_quad(mw, wo_add(P[2], up), wo_add(P[3], up), wo_add(Q[3], up), wo_add(Q[2], up), NULL);
                ci_quad(mk, P[1], Q[1], wo_add(Q[1], up), wo_add(P[1], up), NULL); ci_quad(mk, Q[2], P[2], wo_add(P[2], up), wo_add(Q[2], up), NULL);
                ci_quad(mc, wo_add(Q[0], dn), wo_add(P[0], dn), wo_add(P[0], up), wo_add(Q[0], up), NULL); ci_quad(mc, wo_add(P[3], dn), wo_add(Q[3], dn), wo_add(Q[3], up), wo_add(P[3], up), NULL); ci_quad(mc, wo_add(P[0], dn), wo_add(Q[0], dn), wo_add(Q[3], dn), wo_add(P[3], dn), NULL);
                for (int e = 0; e < 2; e++) {      /* guarda-corpo: montantes e tres travessas */
                    const double ix = e ? -0.1 : 0.1; const WoV p0 = wo_v(P[e * 3].x + nx * ix, P[e * 3].y + H, P[e * 3].z + nz * ix), p1 = wo_v(Q[e * 3].x + nx * ix, Q[e * 3].y + H, Q[e * 3].z + nz * ix); const double gh = WS(WS_GUARD_H); wo_entity();
                    if (wo_len(wo_sub(p1, p0)) < 0.05) continue;
                    wo_beam(WP_BOX, wo_add(p0, wo_v(0, gh, 0)), wo_add(p1, wo_v(0, gh, 0)), 0.035, 0.03, WM_METAL, WO_S); for (int q = 1; q < 4; q++) wo_beam(WP_BOX, wo_add(p0, wo_v(0, gh * q / 4, 0)), wo_add(p1, wo_v(0, gh * q / 4, 0)), 0.015, 0.015, WM_METAL, WO_S);
                    for (int q = 0; q < 2; q++) { const WoV c = wo_mul(wo_add(wo_mul(p0, 2 - q), wo_mul(p1, q)), 0.5); wo_beam(WP_BOX, c, wo_add(c, wo_v(0, gh, 0)), 0.03, 0.03, WM_METAL, WO_S); }
                }
            }
            const double gr = wo_h(v->x, v->z), wide = s->hw + (sl + sr) / 2;      /* pilar a cada 16 m, onde ha altura e nao ha rua embaixo */
            if (k && k + 1 < s->nv && acc - last > (path ? 12 : 16) && v->y - th - gr > 2.2 && ci_inbox(v->x, v->z, -2)) { CiRd r; ci_road(v->x, v->z, &r); if (r.fr > wide * 0.2 + 0.8 && r.fp > 0.8) { const WoF f = wo_enter(v->x, 0, v->z, atan2((b->x - a->x) / l, (b->z - a->z) / l)); wo_entity(); const double top = v->y - th + 0.02; if (path) wo_cyl(0, 0, gr - 0.6, top, 0.25, 1, 12, WM_CONCRETE, WO_S); else { wo_b(-wide * 0.9, wide * 0.9, top - 0.7, top, -0.5, 0.5, WM_CONCRETE, WO_S); for (int q = -1; q <= 1; q += 2) wo_cyl(q * wide * 0.5, 0, gr - 0.6, top - 0.7, 0.42, 1, 14, WM_CONCRETE, WO_S); } wo_leave(f); last = acc; } }
            memcpy(P, Q, sizeof P); have = 1;
        }
    }
}
