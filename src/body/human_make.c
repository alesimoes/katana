/* ---------- body/human_make.c: a pessoa inteira num GLB: corpo, rosto, olhos, dentes, roupa, esqueleto (docs/body/models.md) ----------
 * Cabelo, sobrancelha, cilio e barba sao curvas de outro modulo (docs/studio/hair.md); com guides, as malhas que marcam onde eles nascem vao junto. */
/* leva a cor media da imagem para `hex` e guarda o desenho dela */
static void hp_tone(HbImg *im, const char *hex) {
    double want[3], s[3] = {0}, n = 0; hu_hex(hex, want); const size_t N = (size_t)im->w * (size_t)im->h; for (size_t i = 0; i < N; i++) if (im->px[4 * i + 3] > 76) { for (int k = 0; k < 3; k++) s[k] += im->px[4 * i + (size_t)k]; n++; } if (n < 1) return;
    for (int k = 0; k < 3; k++) { const double f = want[k] * 255 / fmax(s[k] / n, 5); unsigned char T[256]; for (int v = 0; v < 256; v++) T[v] = (unsigned char)lround(bd_clamp(v * f, 0, 255)); for (size_t i = 0; i < N; i++) im->px[4 * i + (size_t)k] = T[im->px[4 * i + (size_t)k]]; } im->raw = NULL;
}
static void hp_brown(HbImg *im) {      /* a iris castanha da biblioteca e vermelha: guarda o desenho e a claridade dela e troca o tom */
    for (size_t i = 0; i < (size_t)im->w * (size_t)im->h; i++) { unsigned char *p = im->px + 4 * i; const double hi = fmax(p[0], fmax(p[1], p[2])) / 255, lo = fmin(p[0], fmin(p[1], p[2])) / 255, k = bd_clamp((hi - lo - .05) / .10, 0, 1) * bd_clamp((.40 - lo) / .15, 0, 1); static const double B[3] = {.86, .50, .29}; for (int c = 0; c < 3; c++) p[c] = (unsigned char)lround(bd_clamp(p[c] / 255.0 + k * (hi * B[c] - p[c] / 255.0), 0, 1) * 255); } im->raw = NULL;
}
static void hp_calm(HbImg *im, double gray, double dark) {      /* verde e azul do pacote sao vivos demais, e o mel e claro demais: dark so pesa onde ha cor, o branco do olho fica */
    for (size_t i = 0; i < (size_t)im->w * (size_t)im->h; i++) { unsigned char *p = im->px + 4 * i; const double l = .3 * p[0] + .59 * p[1] + .11 * p[2], f = 1 - dark * bd_clamp((fmax(p[0], fmax(p[1], p[2])) - fmin(p[0], fmin(p[1], p[2])) - 20) / 40, 0, 1); for (int c = 0; c < 3; c++) p[c] = (unsigned char)lround((p[c] + gray * (l - p[c])) * f); } im->raw = NULL;
}
static int hp_mat(BdGlb *g, const char *name, double rough, int col, int nrm, int occ, int kind) {      /* kind: 1 = recorte da cornea, 2 = transparencia */
    BdJ *o = bj_new(BJ_OBJ), *p = bj_new(BJ_OBJ); bj_set(o, "name", bj_str(name)); bj_set(o, "doubleSided", bj_bool(1)); if (col >= 0) bj_set(p, "baseColorTexture", bd_tex(col)); bj_set(p, "metallicFactor", bj_num(0)); bj_set(p, "roughnessFactor", bj_num(rough)); bj_set(o, "pbrMetallicRoughness", p);
    if (nrm >= 0) bj_set(o, "normalTexture", bd_tex(nrm)); if (occ >= 0) bj_set(o, "occlusionTexture", bd_tex(occ)); if (kind == 1) { bj_set(o, "alphaMode", bj_str("MASK")); bj_set(o, "alphaCutoff", bj_num(.35)); } if (kind == 2) bj_set(o, "alphaMode", bj_str("BLEND")); BdJ *a = bj_need(g->root, "materials", BJ_ARR); bj_push(a, o); return a->nv - 1;
}
static const char *hp_base(const char *p) { const char *s = strrchr(p, '/'); return s ? s + 1 : p; }
/* arcada de baixo: 1 no dente que desce com o queixo. As duas se encostam num plano que sobe para tras; cada dente vai inteiro, e a gengiva, que e uma so, estica entre as duas */
static double *hp_jaw(const HbObj *o, const BdV *p) {
    const int n = o->n; double sz = 0, sy = 0, zz = 0, zy = 0; for (int i = 0; i < n; i++) { sz += p[i].z; sy += p[i].y; } sz /= n; sy /= n; for (int i = 0; i < n; i++) { zz += (p[i].z - sz) * (p[i].z - sz); zy += (p[i].z - sz) * (p[i].y - sy); } const double k = zz > 0 ? zy / zz : 0;
    int *r = BD_NEW(int, n), *c = BD_NEW(int, n); double *s = BD_NEW(double, n), *w = BD_NEW(double, n); for (int i = 0; i < n; i++) r[i] = i; for (int f = 0; f < o->nf; f++) for (int e = 1; e < 4; e++) if (o->f[4 * f + e] >= 0) { const int a = hc_root(r, o->f[4 * f]), b = hc_root(r, o->f[4 * f + e]); if (a != b) r[a > b ? a : b] = a > b ? b : a; }
    #define HP_UP(i) (p[i].y - sy - k * (p[i].z - sz))
    for (int i = 0; i < n; i++) { const int a = hc_root(r, i); s[a] += HP_UP(i); c[a]++; } for (int i = 0; i < n; i++) { const int a = hc_root(r, i); w[i] = c[a] < 200 ? s[a] / c[a] < .0005 : bd_clamp(.5 - (HP_UP(i) - .0005) / .003, 0, 1); } bd_free(r); bd_free(c); bd_free(s); return w;
}
typedef struct { char id[40], dir[24]; HcPick pk[2]; int use[2]; } HpPiece;      /* dir: eyes, teeth, clothes...; use: metade de cima, de baixo */
typedef struct { char skin[8], hair_note[60]; int tris, bones; double height; } HpDone;
static void hp_guess_eyes(HuMan *h, char *o, size_t cap) { const char *e = hw_get(h->q, "eyes"); if (*e) { snprintf(o, cap, "%s", e); return; } const double u = hw_rnd(&h->rng); snprintf(o, cap, "%s", h->race[2] < .6 || strstr(hw_get(h->q, "ancestry"), "south_asian") ? u < .95 ? "brown" : "brownlight" : h->race[2] < .97 ? u < .82 ? "brown" : u < .92 ? "brownlight" : "green" : u < .36 ? "brown" : u < .5 ? "brownlight" : u < .74 ? "blue" : u < .88 ? "green" : "grey"); }
/* onde a barba nasce, medido na malha base (dm), que e a mesma em toda pessoa. Volta a densidade; *lip: 1 no bigode. O bigode desce pelo canto da boca e encontra a barba */
static double hp_beard(BdV b, double *lip) {
    const double x = fabs(b.x) * 10, y = b.y * 10, z = b.z * 10; *lip = 0; if (y > 7.5 || y < 5.9 || z < .48 || (x < .42 && y > 6.52 && z < 1.50 - .55 * x)) return 0;      /* z pequeno perto da boca: e o lado de dentro dela */
    const double lp = hypot(x / .330, (y - 6.625) / .080), top = 6.850 - .22 * x - .10 * bd_smooth(.30, .50, x), mus = bd_smooth(6.655, 6.70, y + .30 * bd_smooth(.24, .38, x)) * bd_smooth(top, top - .05, y) * bd_smooth(.56, .44, x) * (.6 + .4 * bd_smooth(.01, .05, x));
    const double up = 6.60 + .08 * bd_smooth(.24, .44, x) + .50 * bd_smooth(.40, .78, x) + .28 * bd_smooth(.70, .78, x), low = 6.13 + .30 * bd_smooth(1.00, .45, z); double d = bd_smooth(up + .03, up - .09, y) * bd_smooth(low - .06, low + .05, y);
    if (y > 6.40) d *= 1 - .40 * bd_smooth(.035, .075, x) * bd_smooth(.14, .10, x) * bd_smooth(6.40, 6.46, y);      /* embaixo do labio: a mosca no meio e, de cada lado, um pouco menos de fio */
    const double ear = .48 + .17 * bd_smooth(6.72, 6.82, y);      /* a orelha e o lobo ficam de fora */
    *lip = mus > d; return fmax(mus, d) * bd_smooth(.98, 1.14, lp) * bd_smooth(ear, ear + .11, z);
}
static const char *hp_brow(HuMan *h) {
    static const char *const M[] = {"eyebrow001", "eyebrow004", "eyebrow008", "eyebrow012", "eyebrow002"}, *const F[] = {"eyebrow001", "eyebrow010", "eyebrow011", "eyebrow002", "eyebrow010"}; const int i = (int)(hw_rnd(&h->wear) * 4.999); return h->age < 14 ? "eyebrow001" : h->woman ? F[i] : M[i];
}
/* careca: a imagem do pacote tem cabelo rente pintado; a testa continua ate a nuca, com manchas e poros proprios */
static double hp_crown(BdV b) {      /* 1 onde a imagem tem cabelo pintado; b na malha base */
    static const double Z[] = {-1, 0, .25, .5, .75, 1.0, 1.2, 3}, Y[] = {6.45, 6.50, 6.72, 6.95, 7.35, 7.62, 7.72, 7.72}; const double y = b.y * 10, z = b.z * 10; int i = 1; while (i < 7 && z > Z[i]) i++; const double e = Y[i - 1] + (Y[i] - Y[i - 1]) * bd_clamp((z - Z[i - 1]) / (Z[i] - Z[i - 1]), 0, 1);
    return bd_smooth(e - .10, e + .16, y) * (1 - (z < 1.0) * bd_smooth(.075, .082, fabs(b.x)) * bd_smooth(7.40, 7.26, y));      /* a orelha fica */
}
static void hp_bald(HbImg *im, const HbObj *o) {
    double s[3] = {0}, n = 0; for (int pass = 0; pass < 2; pass++) { char *done = pass ? BD_NEW(char, im->w * im->h) : NULL; if (pass) for (int k = 0; k < 3; k++) s[k] /= fmax(n, 1);
        for (int f = 0; f < o->nf; f++) for (int h = 0; h < 2; h++) {
            const int e[3] = {0, 1 + h, 2 + h}; int v[3], ok = 1; double x[3], y[3]; BdV p[3]; for (int k = 0; k < 3; k++) { v[k] = o->f[4 * f + e[k]]; ok &= v[k] >= 0; } if (!ok) continue; double top = -9; for (int k = 0; k < 3; k++) { const double *t = o->uv + 2 * o->fu[4 * f + e[k]]; p[k] = o->p[v[k]]; x[k] = t[0] * im->w - .5; y[k] = (1 - t[1]) * im->h - .5; top = fmax(top, p[k].y); } if (top < .64) continue;
            const double A = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]); if (fabs(A) < 1e-9) continue; const int x0 = (int)floor(fmin(x[0], fmin(x[1], x[2]))) - 1, x1 = (int)ceil(fmax(x[0], fmax(x[1], x[2]))) + 1, y0 = (int)floor(fmin(y[0], fmin(y[1], y[2]))) - 1, y1 = (int)ceil(fmax(y[0], fmax(y[1], y[2]))) + 1; const double m = 1.5 * (fabs(x[1] - x[0]) + fabs(x[2] - x[0]) + fabs(y[1] - y[0]) + fabs(y[2] - y[0])) / fabs(A);
            for (int Y = y0 < 0 ? 0 : y0; Y <= y1 && Y < im->h; Y++) for (int X = x0 < 0 ? 0 : x0; X <= x1 && X < im->w; X++) {
                const double b = ((X - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (Y - y[0])) / A, c = ((x[1] - x[0]) * (Y - y[0]) - (X - x[0]) * (y[1] - y[0])) / A, a = 1 - b - c; if (a < -m || b < -m || c < -m) continue; const BdV q = bv_add(bv_mul(p[0], a), bv_add(bv_mul(p[1], b), bv_mul(p[2], c))); unsigned char *t = im->px + 4 * ((size_t)Y * im->w + X);
                if (!pass) { if (q.z > .118 && q.y > .752 && q.y < .772 && fabs(q.x) < .045) { for (int k = 0; k < 3; k++) s[k] += t[k]; n++; } continue; }
                if (done[(size_t)Y * im->w + X]) continue; const double w = hp_crown(q); done[(size_t)Y * im->w + X] = 1; if (w <= 0) continue; const double g = 1 + .035 * hp_noise(q, 45) + .035 * hp_noise(q, 140) + .03 * hp_noise(q, 600) + .035 * hp_noise(q, 1800), red = .02 * hp_noise(q, 70);
                for (int k = 0; k < 3; k++) t[k] = (unsigned char)lround(bd_clamp(t[k] + w * (s[k] * g * (k ? 1 - red : 1 + red) - t[k]), 0, 255));
            }
        }
        bd_free(done); }
    im->raw = NULL;
}
/* texture: lado maximo das imagens; max: teto de triangulos */
/* a pele que passou para fora do pano entra de volta. seen: face da pele que fica; amostra vertices e centros de face, porque o pano pode cortar so o meio dela */
#define HP_GAP .004
typedef struct { BdV a, e1, e2; double lo, hi; int next; } HpTri;      /* a origem do corpo fica no quadril: as linhas comecam 1,5 m abaixo. lo, hi: alturas; a lista de uma linha guarda os que comecam nela, e os compridos (a perna da calca tem faces de 6 cm) sao procurados de mais longe */
static int hp_tri(HpTri *T, int nt, int *row, BdV a, BdV b, BdV c) { HpTri *z = T + nt; z->a = a; z->e1 = bv_sub(b, a); z->e2 = bv_sub(c, a); z->lo = fmin(a.y, fmin(b.y, c.y)); z->hi = fmax(a.y, fmax(b.y, c.y)); const int r = (int)floor(z->lo * 100 + 150); if (r < 0 || r >= 350) return 0; z->next = row[r]; row[r] = nt; return 1; }
static int hp_out(const HpTri *T, const int *row, BdV p, BdV n, double *deep) {      /* pano ate 12 mm para dentro e nenhum para fora: a pele aparece. Rente por baixo tambem conta: a subdivisao arredonda o pano e a pele furaria */
    double in = 9, out = 9; const int y = (int)floor(p.y * 100 + 150);
    for (int r = y - 14; r <= y + 5; r++) if (r >= 0 && r < 350) for (int i = row[r]; i >= 0; i = T[i].next) {
        if (T[i].hi < p.y - .05 || T[i].lo > p.y + .05) continue;
        const BdV h = bv_cross(n, T[i].e2), s = bv_sub(p, T[i].a); const double d = bv_dot(T[i].e1, h); if (fabs(d) < 1e-12) continue; const double u = bv_dot(s, h) / d; if (u < 0 || u > 1) continue;
        const BdV k = bv_cross(s, T[i].e1); const double v = bv_dot(n, k) / d; if (v < 0 || u + v > 1) continue; const double t = bv_dot(T[i].e2, k) / d; if (t > 0 && (t < .03 || (t < .08 && bv_dot(bv_cross(T[i].e1, T[i].e2), n) > 0))) out = fmin(out, t);      /* longe, so o lado de fora do pano: a coxa nao fica coberta pela manga */
         if (t <= 0 && -t < .012) in = fmin(in, -t); }
    if (out < 1 && in > .008) { *deep = -out; return out < HP_GAP; } *deep = in; return in < 1;
}
static void hp_tuck(const HbObj *o, BdV *p, char *seen, const HpTri *T, const int *row, double low) {      /* low: abaixo disto nada sai (coxa sob saia ou bermuda, vista por baixo) */
    double *by = BD_NEW(double, o->n);
    for (int it = 0; it < 4; it++) {
        BdV *n = hm_normals(o, p); int hit = 0; double d; memset(by, 0, sizeof(double) * (size_t)o->n);
        for (int f = 0; f < o->nf; f++) if (seen[f] && o->on[f]) { const int *v = o->f + 4 * f, k = v[3] >= 0 ? 4 : 3; BdV c = bv(0, 0, 0), m = c; for (int e = 0; e < k; e++) { c = bv_add(c, bv_mul(p[v[e]], 1. / k)); m = bv_add(m, n[v[e]]); if (hp_out(T, row, p[v[e]], n[v[e]], &d)) { by[v[e]] = fmax(by[v[e]], d + HP_GAP); hit++; } }
            if (hp_out(T, row, c, bv_norm(m), &d)) { hit++; for (int e = 0; e < k; e++) by[v[e]] = fmax(by[v[e]], .7 * d + HP_GAP); } }
        for (int i = 0; i < o->n; i++) if (by[i] > 0) p[i] = bv_mad(p[i], n[i], -by[i]); bd_free(n); if (!hit) break;
    }
    /* o que o pano cobre inteiro (ou que ainda fura ate 12 mm), a mais de duas faces de qualquer borda, sai: nao aparece e nao tem como furar */
    BdV *n = hm_normals(o, p); char *bare_v = BD_NEW(char, o->n), *cov = BD_NEW(char, o->nf); double d; memset(bare_v, 0, (size_t)o->n);
    for (int f = 0; f < o->nf; f++) { cov[f] = 0; if (!seen[f] || !o->on[f]) continue; const int *v = o->f + 4 * f, k = v[3] >= 0 ? 4 : 3; int c = 0; for (int e = 0; e < k; e++) { hp_out(T, row, p[v[e]], n[v[e]], &d); c += d < .012; } cov[f] = c == k && p[v[0]].y > low; if (c < k) for (int e = 0; e < k; e++) bare_v[v[e]] = 1; }
    for (int it = 0; it < 2; it++) { char *was = BD_NEW(char, o->n); memcpy(was, bare_v, (size_t)o->n); for (int f = 0; f < o->nf; f++) if (cov[f]) { const int *v = o->f + 4 * f, k = v[3] >= 0 ? 4 : 3; int c = 0; for (int e = 0; e < k; e++) c |= was[v[e]]; if (c) for (int e = 0; e < k; e++) bare_v[v[e]] = 1; } bd_free(was); }
    for (int f = 0; f < o->nf; f++) if (cov[f]) { const int *v = o->f + 4 * f, k = v[3] >= 0 ? 4 : 3; int c = 0; for (int e = 0; e < k; e++) c |= bare_v[v[e]]; if (!c) seen[f] = 0; }
    /* ilha que sobrou em volta de um ponto que o raio nao achou coberto: se tres quartos dela estao sob o pano, sai tambem (a tira do tornozelo entre a barra e o sapato fica) */
    int *isle = BD_NEW(int, o->n), *all = BD_NEW(int, o->n), *under = BD_NEW(int, o->n); for (int i = 0; i < o->n; i++) { isle[i] = i; all[i] = under[i] = 0; }
    for (int go = 1; go;) { go = 0; for (int f = 0; f < o->nf; f++) if (seen[f] && o->on[f]) { const int *v = o->f + 4 * f, k = v[3] >= 0 ? 4 : 3; int m = isle[v[0]]; for (int e = 1; e < k; e++) if (isle[v[e]] < m) m = isle[v[e]]; for (int e = 0; e < k; e++) if (isle[v[e]] != m) { isle[v[e]] = m; go = 1; } } }
    for (int f = 0; f < o->nf; f++) if (seen[f] && o->on[f]) { all[isle[o->f[4 * f]]]++; under[isle[o->f[4 * f]]] += cov[f]; }
    for (int f = 0; f < o->nf; f++) if (seen[f] && o->on[f] && 4 * under[isle[o->f[4 * f]]] >= 3 * all[isle[o->f[4 * f]]]) seen[f] = 0;
    bd_free(isle); bd_free(all); bd_free(under); bd_free(n); bd_free(bare_v); bd_free(cov); bd_free(by);
}
/* roupa: o que sobra de pele em ilhas soltas (menos de 40 faces) some */
static void hp_islands(const HbObj *o, char *kp) {
    int *r = BD_NEW(int, o->n), *c = BD_NEW(int, o->n); for (int i = 0; i < o->n; i++) r[i] = i;
    #define HP_ROOT(x) ({ int z_ = (x); while (r[z_] != z_) z_ = r[z_] = r[r[z_]]; z_; })
    for (int f = 0; f < o->nf; f++) if (kp[f] && o->on[f] && o->f[4 * f] < 13380) for (int e = 1; e < 4; e++) if (o->f[4 * f + e] >= 0) { const int a = HP_ROOT(o->f[4 * f]), b = HP_ROOT(o->f[4 * f + e]); r[a] = b; }
    for (int f = 0; f < o->nf; f++) if (kp[f] && o->on[f] && o->f[4 * f] < 13380) c[HP_ROOT(o->f[4 * f])]++;
    for (int f = 0; f < o->nf; f++) if (kp[f] && o->on[f] && o->f[4 * f] < 13380 && c[HP_ROOT(o->f[4 * f])] < 40) kp[f] = 0;
    bd_free(r); bd_free(c);
}
static BdGlb *hp_person(HwAsk *q, uint32_t seed, long max, int texture, int guides, const WrList *wear, const char *saved, char *note, size_t ncap) {
    HuMan *h = BD_NEW(HuMan, 1); hu_make(h, q, seed); bd_tick("body"); HuBone *B = BD_NEW(HuBone, HU_NB); int nb = hu_rig(h, B); const int nv = h->base->n; int *J; double *W; hu_weights(h, B, nb, &J, &W); nb = wg_bones(B, nb, wear); double hip = 0, ankle = 0; for (int i = 0; i < nb; i++) { if (!strcmp(B[i].name, "thigh_L")) hip = B[i].a.y; if (!strcmp(B[i].name, "foot_L")) ankle = B[i].a.y; }

    /* pecas: olhos, dentes, roupa, guias */
    HpPiece *P = BD_NEW(HpPiece, 10); int np = 0; const int dress = !hw_is(q, "outfit", "none") || h->age < 18; snprintf(P[np].dir, 24, "eyes"); snprintf(P[np++].id, 40, "high-poly"); snprintf(P[np].dir, 24, "teeth"); snprintf(P[np++].id, 40, "teeth_base"); HcOutfit fit; memset(&fit, 0, sizeof fit); const int notop = hw_is(q, "top", "none") && !h->woman, shortc = (hw_is(q, "bottom", "shorts") || hw_is(q, "bottom", "torn_shorts")) && !h->woman, torn = hw_is(q, "bottom", "torn_shorts");      /* bermuda de homem: a calca cortada no joelho */ const int cov = wr_cover(wear); const WrPart *shoe_ = NULL; for (int i = 0; i < wear->n; i++) for (int k = 0; k < wear->v[i].n; k++) if (!strcmp(wear->v[i].p[k].type, "shoe")) shoe_ = &wear->v[i].p[k];
    if (dress) {
        hc_choose(q, h->woman, &h->wear, &fit); if (fit.n == 1 && (cov & 3) && (cov & 3) != 3) { fit.n = 2; for (int i = 0; i < 2; i++) { const HcGarment *z = hc_g(i ? h->woman ? "slim_trousers" : "chinos" : h->woman ? "fitted_tee" : "tee"); memset(fit.p + i, 0, sizeof fit.p[i]); snprintf(fit.p[i].g, 16, "%s", z->name); snprintf(fit.p[i].cloth, 12, "%s", z->cloth); strcpy(fit.p[i].dye, i ? "gray" : "white"); strcpy(fit.p[i].pat, "plain"); } }      /* a peca inteira do pacote nao serve quando so metade dela e trocada */
        const char *first = hc_g(fit.p[0].g)->asset; if (fit.n == 2 && !strcmp(fit.p[0].g, "fitted_tee") && !strcmp(fit.p[1].g, "shorts")) first = hc_g("shorts")->asset;      /* esta bermuda vem com a mesma camiseta, no comprimento certo */
        for (int i = 0; i < fit.n; i++) { if ((cov & (i ? WR_B : WR_T)) || (!i && notop)) continue; const char *as = i ? hc_g(fit.p[i].g)->asset : first; if (i && !strncmp(first, "male_casualsuit", 15) && (!strcmp(fit.p[i].g, "jeans") || !strcmp(fit.p[i].g, "chinos"))) as = first;      /* a mesma calca vem em todos os conjuntos masculinos */
            int k = 2; while (k < np && strcmp(P[k].id, as)) k++; if (k == np) { snprintf(P[np].dir, 24, "clothes"); snprintf(P[np++].id, 40, "%s", as); } P[k].pk[i] = fit.p[i]; P[k].use[i] = 1; }
        if (!(cov & WR_F) && !h->brute) { snprintf(P[np].dir, 24, "clothes"); snprintf(P[np++].id, 40, "%s", fit.shoes); }
    }
    if (shoe_) { snprintf(P[np].dir, 24, "clothes"); snprintf(P[np++].id, 40, "%s", shoe_->id); }
    const int ncl = np; if (guides) { snprintf(P[np].dir, 24, "eyebrows"); snprintf(P[np++].id, 40, "%s", hp_brow(h)); snprintf(P[np].dir, 24, "eyelashes"); snprintf(P[np++].id, 40, "eyelashes01"); }
    const double split = hip + .06; char under[16]; hc_draw("white|light_blue|black|gray|burgundy|navy", &h->wear, NULL, under, sizeof under); int halves = notop, bare = (cov & WR_B) != 0 || notop || shortc; double knee = 0; for (int i = 0; i < nb; i++) if (!strcmp(B[i].name, "shin_L")) knee = B[i].a.y; for (int i = 2; i < ncl; i++) halves += P[i].use[0] || P[i].use[1]; for (int i = 0; i < fit.n; i++) bare |= !strcmp(fit.p[i].g, "skirt") || !strcmp(fit.p[i].g, "shorts");

    /* formas do rosto: as tres bases, na mistura da pessoa */
    BdV *key[HU_NK] = {0}; char t[200]; static const char *const R[3] = {"african", "asian", "caucasian"};
    for (int k = 0; k < HU_NK; k++) { key[k] = BD_NEW(BdV, nv); for (int r = 0; r < 3; r++) if (h->race[r] > .05) for (int i = 0; i < 2 && HU_KEY[k].t[i].t; i++) { double s = 0; for (int z = 0; z < 3; z++) if (h->race[z] > .05) s += h->race[z]; snprintf(t, sizeof t, "expression/units/%s/%s", R[r], HU_KEY[k].t[i].t); hb_target(key[k], nv, t, HU_KEY[k].t[i].w * h->race[r] / s); } }

    BdGlb *g = bd_glb_new(); HmMesh *M[12 + WR_MAXM]; int nm = 0; char *hide = BD_NEW(char, nv); char path[1600]; double hem[2] = {9, 9}; const int tex = texture < 256 ? 256 : texture > 8192 ? 8192 : texture;
    HbObj **O = BD_NEW(HbObj *, np); HbFit **F = BD_NEW(HbFit *, np); BdV **V = BD_NEW(BdV *, np); char **keep = BD_NEW(char *, np);
    for (int i = 0; i < np; i++) {
        snprintf(path, sizeof path, "%s/%s/%s/%s.mhclo", g_hb.pack, P[i].dir, P[i].id, P[i].id); HbFit *f = F[i] = hb_fit(path, nv); char op[1600]; snprintf(op, sizeof op, "%s/%s/%s/%s", g_hb.pack, P[i].dir, P[i].id, f->obj); HbObj *o = O[i] = hb_obj(op, NULL, NULL); if (o->n != f->n) bd_fail(g_hb_fix, "%s and its mesh do not match", path);
        BdV *v = V[i] = BD_NEW(BdV, o->n); hb_place(f, h->p, v, 0); keep[i] = BD_NEW(char, o->nf); memset(keep[i], 1, (size_t)o->nf); const int shoe = !strncmp(P[i].id, "shoes", 5), one = (halves > 1 || (cov & 3)) && P[i].use[0] + P[i].use[1] == 1; if (!strcmp(P[i].dir, "teeth")) for (int k = 0; k < o->n; k++) { v[k].x *= .90; v[k].z -= .0016; v[k].y -= .0032; }      /* os dentes do pacote ficam altos, e a gengiva furava a bochecha */
        if (one) { int *isl, ni = hc_panels(o, &isl); char *lo = hc_lower(o, v, isl, ni, split, !strcmp(P[i].id, hc_g("jacket")->asset)); for (int k = 0; k < o->nf; k++) keep[i][k] = P[i].use[1] ? lo[isl[k]] : !lo[isl[k]]; bd_free(isl); bd_free(lo); }      /* so metade deste conjunto e usada */
        const int cut = shortc && !strcmp(P[i].dir, "clothes") && !shoe && P[i].use[1];      /* a barra rasgada sobe e desce em volta da perna */
        #define HU_HEM(p_) (knee + (torn ? .045 * sin(95 * (p_).x) * sin(83 * (p_).z) + .02 * sin(211 * ((p_).x + (p_).z)) : 0))
        if (cut) for (int k = 0; k < o->nf; k++) for (int e = 0; e < 4; e++) if (o->f[4 * k + e] >= 0 && v[o->f[4 * k + e]].y < HU_HEM(v[o->f[4 * k + e]])) keep[i][k] = 0;
        for (int k = 0; k < nv; k++) if (f->hide[k]) { const double y = h->p[k].y; if (cut && y < knee + .09) continue; if (one && (P[i].use[1] ? y > (notop ? split - .05 : split + .10) || fabs(h->p[k].x) > .33 * split : y < split)) continue; if (shoe && bare && y > ankle + .01) continue; hide[k] = 1; }      /* a pele que a outra metade cobria volta; a mao aberta ao lado do corpo desce ate a altura do quadril */
        if (!strcmp(P[i].dir, "clothes") && !shoe) for (int k = 0; k < o->nf; k++) if (keep[i][k]) for (int e = 0; e < 4; e++) if (o->f[4 * k + e] >= 0) { const BdV p = v[o->f[4 * k + e]]; if (p.x) hem[p.x < 0] = fmin(hem[p.x < 0], p.y); }
    }
    for (int i = 0; i < np; i++) if (!strncmp(P[i].id, "shoes", 5)) for (int k = 0; k < O[i]->nf; k++) for (int e = 0; e < 4; e++) if (O[i]->f[4 * k + e] >= 0) { const BdV p = V[i][O[i]->f[4 * k + e]]; if ((bare && p.y > ankle + .035) || p.y > hem[p.x < 0] + .02) keep[i][k] = 0; }      /* a meia do pacote: para no tornozelo, ou some acima da barra da calca, para nao furar o pano */

    /* guarda-roupa: por cima das pecas do pacote que ficaram */
    WrSuit *suit = BD_NEW(WrSuit, 1); WrBody *wb = NULL; if (wear->n) {
        WrBody *b = wb = wr_body(h, B, nb, J, W); for (int i = 0; i < np; i++) if (!strcmp(P[i].dir, "clothes")) { HbObj *o = O[i]; int *j4, *t = BD_NEW(int, 6 * o->nf), nt = 0; double *w4; hm_follow(F[i], J, W, nb, &j4, &w4); char *rg = BD_NEW(char, 2 * o->nf); for (int f = 0; f < o->nf; f++) if (keep[i][f]) { int c[6], k; hm_quad(o, V[i], f, c, &k); for (int z = 0; z < k; z++) { for (int e = 0; e < 3; e++) t[3 * nt + e] = o->f[4 * f + c[3 * z + e]]; float w[HU_NB] = {0}; for (int e = 0; e < 4; e++) w[j4[4 * t[3 * nt] + e]] += (float)w4[4 * t[3 * nt] + e]; rg[nt++] = (char)wr_bit(b, w); } } wr_solid(b, V[i], o->n, t, nt, rg); bd_free(t); bd_free(rg); bd_free(j4); bd_free(w4); }
        wr_dress(b, wear, suit, g); wr_swing(b, B, suit);
        /* de fora para dentro: some o que esta todo coberto */
        WrBody *out = BD_NEW(WrBody, 1); for (int i = suit->n - 1; i >= 0; i--) { WrMesh *m = suit->d[i].m; if (!m || suit->d[i].of->held) continue; WrMesh *all = wm_copy(m); if (out->sol.nt) { BdV *n = wm_normals(m); char *hd = wr_hidden(out, m->p, n, m->n, .06); wm_crumbs(m, hd); suit->d[i].hid = hd; bd_free(n); } if (strcmp(suit->d[i].s->type, "cape")) wr_outer(out, all);      /* a capa voa: o que esta debaixo dela fica inteiro */ wm_free(all); }
        for (int i = 0; i < np; i++) if (!strcmp(P[i].dir, "clothes")) { BdV *n = hm_normals(O[i], V[i]); char *hd = wr_hidden(out, V[i], n, O[i]->n, .06); for (int f = 0; f < O[i]->nf; f++) { int all = 1; for (int e = 0; e < 4; e++) if (O[i]->f[4 * f + e] >= 0) all &= hd[O[i]->f[4 * f + e]]; if (all) keep[i][f] = 0; } bd_free(n); bd_free(hd); }
        { BdV *n = hm_normals(h->base, h->p); char *hd = wr_hidden(out, h->p, n, 13380, .30), *near = wr_hidden(out, h->p, n, 13380, .06), *no = BD_NEW(char, nv); for (int f = 0; f < h->base->nf; f++) { int all = 1; for (int e = 0; e < 4; e++) if (h->base->f[4 * f + e] >= 0) all &= h->base->f[4 * f + e] < 13380 && hd[h->base->f[4 * f + e]]; if (!all) for (int e = 0; e < 4; e++) if (h->base->f[4 * f + e] >= 0) no[h->base->f[4 * f + e]] = 1; } for (int v = 0; v < 13380; v++) if (hd[v] && !no[v] && h->p[v].y < b->head.y && (near[v] || fabs(h->p[v].x) < fabs(b->arm[0][1].x))) hide[v] = 1;      /* a cabeca fica inteira: o elmo a cobre, e a altura se mede por ela; o antebraco so some sob manga justa: numa larga se ve por dentro */ bd_free(n); bd_free(hd); bd_free(near); bd_free(no); }
        bd_tick("clothes");
    }

    /* pele */
    const char *stage = h->age < 40 ? "young" : h->age < 60 ? "middleage" : "old"; const int soft = h->woman || h->age < 15; HbMat ma; const char *base = h->top; { double c[3]; hu_hex(h->skin, c); if (!strcmp(base, "african") && .3 * c[0] + .59 * c[1] + .11 * c[2] > (h->race[0] < .75 ? .32 : .40)) base = h->race[1] > h->race[2] ? "asian" : "caucasian"; }      /* clarear a imagem escura deixa o labio cinza */
    snprintf(t, sizeof t, "%s_%s_%s", stage, base, soft ? "female" : "male"); snprintf(path, sizeof path, "%s/skins/%s/%s.mhmat", g_hb.pack, t, t); hb_mat(path, &ma); if (!ma.tx[0][0]) bd_fail(g_hb_fix, "the skin %s is missing", t);
    { HbImg *im = hb_img(ma.tx[0], tex); hp_tone(im, h->skin); if (hw_is(q, "hair", "none")) hp_bald(im, h->base); im->alpha = 0; const int a = hm_png(g, im, t); bd_free(im->px); char *kp = BD_NEW(char, h->base->nf); for (int f = 0; f < h->base->nf; f++) { kp[f] = 1; for (int e = 0; e < 4; e++) if (h->base->f[4 * f + e] >= 0 && hide[h->base->f[4 * f + e]]) kp[f] = 0; }
      { int row[350], nt = 0, cap = 0; for (int i = 0; i < np; i++) cap += 4 * O[i]->nf; for (int i = 0; i < suit->n; i++) if (suit->d[i].m) cap += suit->d[i].m->nt; HpTri *T = BD_NEW(HpTri, cap + 1); for (int i = 0; i < 350; i++) row[i] = -1;
        for (int i = 0; i < np; i++) if (!strcmp(P[i].dir, "clothes") && strncmp(P[i].id, "shoes", 5)) for (int f = 0; f < O[i]->nf; f++) if (keep[i][f]) { const int *v = O[i]->f + 4 * f; static const int CUT[4][3] = {{0, 1, 2}, {0, 2, 3}, {0, 1, 3}, {1, 2, 3}};      /* as duas diagonais: a malha final escolhe uma, e numa face grande e torta elas ficam a milimetros */
            for (int e = 0; e < (v[3] >= 0 ? 4 : 1); e++) nt += hp_tri(T, nt, row, V[i][v[CUT[e][0]]], V[i][v[CUT[e][1]]], V[i][v[CUT[e][2]]]); }
        for (int i = 0; i < suit->n; i++) if (suit->d[i].m && !suit->d[i].of->held) { const WrMesh *m = suit->d[i].m; for (int f = 0; f < m->nt; f++) nt += hp_tri(T, nt, row, m->p[m->t[3 * f]], m->p[m->t[3 * f + 1]], m->p[m->t[3 * f + 2]]); }
        if (nt) hp_tuck(h->base, h->p, kp, T, row, bare || (wear && wear->n) ? split : -9); bd_free(T); }
      if (wear && wear->n) hp_islands(h->base, kp);
      /* partes de metal: a propria pele daquela regiao (mesma forma, mesmos pesos) sai da pele e vira outra malha com material de metal. "left_arm,left_leg,head,torso,half_face,all" */
      char *km = BD_NEW(char, h->base->nf); const char *met = hw_get(q, "metal"); if (*met) { const int all = strstr(met, "all") != NULL; double chin = 0, sh[2] = {9, 9}, hipx = 9, hipy = 0; for (int i = 0; i < nb; i++) { if (!strcmp(B[i].name, "head")) chin = B[i].a.y - .7 * (B[i].b.y - B[i].a.y); if (!strcmp(B[i].name, "upper_arm_L")) sh[0] = fabs(B[i].a.x); if (!strcmp(B[i].name, "thigh_L")) { hipx = fabs(B[i].a.x); hipy = B[i].a.y; } }
          for (int f = 0; f < h->base->nf; f++) { if (!kp[f]) continue; BdV c = bv(0, 0, 0); int m = 0; double arm = 0, leg = 0; for (int e = 0; e < 4; e++) { const int v = h->base->f[4 * f + e]; if (v < 0) continue; c = bv_add(c, h->p[v]); m++; for (int k = 0; k < BD_K; k++) { const char *bn = B[J[v * BD_K + k]].name; const double w = W[v * BD_K + k]; if (w <= 0) continue; if (strstr(bn, "arm") || strstr(bn, "hand") || strstr(bn, "thumb") || strstr(bn, "index") || strstr(bn, "middle") || strstr(bn, "ring") || strstr(bn, "pinky")) arm += w; if (strstr(bn, "thigh") || strstr(bn, "shin") || strstr(bn, "foot") || strstr(bn, "toes")) leg += w; } } if (!m) continue; c = bv_mul(c, 1. / m); arm /= m; leg /= m;
              const int left = c.x > 0, is_arm = arm > .5 && fabs(c.x) > sh[0] * .9, is_leg = leg > .5 && c.y < hipy, is_head = c.y > chin, is_torso = !is_arm && !is_leg && !is_head;
              const int hit = all || (is_arm && strstr(met, left ? "left_arm" : "right_arm")) || (is_leg && strstr(met, left ? "left_leg" : "right_leg")) || (is_head && (strstr(met, "head") || (strstr(met, "half_face") && c.x > 0))) || (is_torso && strstr(met, "torso")); if (hit) { km[f] = 1; kp[f] = 0; } } }
      int *j4 = BD_NEW(int, 4 * nv); double *w4 = BD_NEW(double, 4 * nv), acc[HU_NB]; for (int v = 0; v < nv; v++) { memset(acc, 0, sizeof acc); for (int e = 0; e < BD_K; e++) acc[J[v * BD_K + e]] += W[v * BD_K + e]; hu_four(acc, nb, j4 + 4 * v, w4 + 4 * v); } M[nm] = hm_build("body", h->base, h->p, kp, NULL, j4, w4, key); M[nm++]->matbase = hp_mat(g, "skin", .80, a, -1, -1, 0);
      if (*met) { M[nm] = hm_build("metal", h->base, h->p, km, NULL, j4, w4, key); if (M[nm]->nt) { const int mi = hp_mat(g, "metal", .32, -1, -1, -1, 0); BdJ *pbr = bj_get(bj_get(g->root, "materials")->v[mi], "pbrMetallicRoughness"); static const double C[4] = {.42, .45, .49, 1}; bj_set(pbr, "baseColorFactor", bj_darr(C, 4)); bj_set(pbr, "metallicFactor", bj_num(.9)); M[nm++]->matbase = mi; } }
      if (guides && !hw_is(q, "beard", "none")) {      /* guia da barba: a propria pele, com densidade e regiao no lugar do UV */
          HbObj c = *h->base; char *kb = BD_NEW(char, c.nf); double *dn = BD_NEW(double, 2 * nv); for (int v = 0; v < nv; v++) dn[2 * v] = hp_beard(c.p[v], dn + 2 * v + 1); for (int f = 0; f < c.nf; f++) { double m = 0; for (int e = 0; e < 4; e++) if (c.f[4 * f + e] >= 0) m = fmax(m, dn[2 * c.f[4 * f + e]]); kb[f] = kp[f] && m > .01; } c.uv = dn; c.fu = c.f; c.nuv = nv;
          M[nm] = hm_build("beard", &c, h->p, kb, NULL, j4, w4, key); if (M[nm]->nt) M[nm++]->matbase = hp_mat(g, "beard", .8, -1, -1, -1, 0); } }
    for (int i = 0; i < np; i++) {
        const char *d = P[i].dir; const int cl = !strcmp(d, "clothes"), eye = !strcmp(d, "eyes"), too = !strcmp(d, "teeth"), hr = !cl && !eye && !too, shoe = cl && !strncmp(P[i].id, "shoes", 5); int *j4; double *w4; hm_follow(F[i], J, W, nb, &j4, &w4); BdV *kd[HU_NK] = {0}; HbObj *o = O[i]; if (cl && !shoe) hm_ease(o, nb, j4, w4);
        if (hr) for (int k = 0; k < HU_NK; k++) { kd[k] = BD_NEW(BdV, o->n); hb_place(F[i], key[k], kd[k], 1); }
        if (too) { double *w = hp_jaw(o, V[i]), zm = -9; BdV *x = kd[HU_JAW] = BD_NEW(BdV, o->n); hb_place(F[i], key[HU_JAW], x, 1); for (int k = 0; k < o->n; k++) zm = fmax(zm, V[i][k].z); for (int k = 0; k < o->n; k++) x[k] = bv(-.16 * V[i][k].x * w[k] * bd_clamp((zm - V[i][k].z) / .012, 0, 1), x[k].y * w[k] * .85, x[k].z * w[k] * .9); }      /* a bochecha estica por cima dos molares */
        char mt[1600]; if (eye) { char e[24]; hp_guess_eyes(h, e, sizeof e); snprintf(mt, sizeof mt, "%s/eyes/materials/%s.mhmat", g_hb.pack, e); if (access(mt, R_OK)) snprintf(mt, sizeof mt, "%s/eyes/materials/brown.mhmat", g_hb.pack); } else snprintf(mt, sizeof mt, "%s/%s/%s/%s", g_hb.pack, d, P[i].id, F[i]->mat); hb_mat(mt, &ma); if (!ma.tx[0][0]) bd_fail(g_hb_fix, "the colors of %s are missing", P[i].id);
        HbImg *im = hb_img(ma.tx[0], tex); char iname[80]; if (shoe && shoe_ && shoe_->dye[0] && !(!strcmp(shoe_->id, "shoes05") && !strcmp(shoe_->dye, "white"))) wr_dip(im, shoe_->dye); snprintf(iname, sizeof iname, "%.*s", (int)strcspn(hp_base(ma.tx[0]), "."), hp_base(ma.tx[0])); if (eye && !strcmp(iname, "brown_eye")) hp_brown(im); else if (eye) hp_calm(im, strncmp(iname, "brown", 5) ? .42 : .25, strncmp(iname, "brown", 5) ? 0 : .38); if (cl) im->alpha = 0; HcMats mm; memset(&mm, 0, sizeof mm); int *fm = NULL;
        if (cl && (P[i].use[0] || P[i].use[1])) { HbObj c = *o; int n = 0; int *at = BD_NEW(int, o->nf), *isl; c.f = BD_NEW(int, 4 * o->nf); c.fu = BD_NEW(int, 4 * o->nf); for (int k = 0; k < o->nf; k++) if (keep[i][k]) { memcpy(c.f + 4 * n, o->f + 4 * k, 16); memcpy(c.fu + 4 * n, o->fu + 4 * k, 16); at[n++] = k; } c.nf = n; const int ni = hc_panels(&c, &isl); int *cm = BD_NEW(int, n); fm = BD_NEW(int, o->nf); hc_redo(&c, V[i], isl, ni, im, P[i].use[0] ? P[i].pk : NULL, P[i].use[1] ? P[i].pk + 1 : NULL, split, under, &h->wear, &mm, cm); for (int k = 0; k < n; k++) fm[at[k]] = cm[k]; bd_free(c.f); bd_free(c.fu); bd_free(at); bd_free(isl); bd_free(cm); }
        const int a = hm_png(g, im, iname); bd_free(im->px); int nr = -1, oc = -1; for (int k = 1; k < 3; k++) if (ma.tx[k][0]) { HbImg *x = hb_img(ma.tx[k], tex); snprintf(iname, sizeof iname, "%.*s", (int)strcspn(hp_base(ma.tx[k]), "."), hp_base(ma.tx[k])); x->alpha = 0; *(k == 1 ? &nr : &oc) = hm_png(g, x, iname); bd_free(x->px); }
        M[nm] = hm_build(cl ? P[i].id : d, o, V[i], keep[i], fm, j4, w4, hr || too ? kd : NULL); M[nm]->tiny = eye || too; if (!mm.n) M[nm]->matbase = hp_mat(g, cl ? P[i].id : d, shoe ? .5 : cl ? .85 : eye ? .15 : too ? .3 : .8, a, nr, oc, eye ? 1 : hr ? 2 : 0); for (int k = 0; k < mm.n; k++) { const int id = hp_mat(g, mm.name[k], mm.rough[k], a, nr, oc, 0); if (!k) M[nm]->matbase = id; } if (M[nm]->nt) nm++; bd_tick("clothes");
    }

    for (int i = 0; i < suit->n; i++) {
        WrDone *d = suit->d + i; if (d->made) { M[nm++] = d->made; continue; } WrMesh *m = d->m; WrSheet *sh = wr_pack(m, tex); const int mt = wr_bake(g, wb, m, d->s, sh, d->name, &d->rng); if (d->hid) { int k = 0; for (int t2 = 0; t2 < m->nt; t2++) if (!(d->hid[m->t[3 * t2]] && d->hid[m->t[3 * t2 + 1]] && d->hid[m->t[3 * t2 + 2]])) { memmove(m->t + 3 * k, m->t + 3 * t2, 12); memmove(m->uv + 6 * k, m->uv + 6 * t2, 48); m->ch[k++] = m->ch[t2]; } m->nt = k; if (k) wm_compact(m); } if (!m->nt) continue;
        M[nm] = wr_out(m, sh, d->name, d->s->v[WP_thick] / 1000); M[nm++]->matbase = mt; bd_tick("clothes");
    }

    /* triangulos: cada peca encolhe na mesma proporcao; olhos e dentes por ultimo */
    long tot = 0, sm = 0; for (int i = 0; i < nm; i++) { tot += M[i]->nt; if (M[i]->tiny) sm += M[i]->nt; }
    if (tot > max) { const double ks = bd_clamp(.5 * (double)max / (double)tot, .12, 1), kr = ((double)max * .985 - (double)sm * ks) / (double)(tot - sm); if (kr < .08) { snprintf(t, sizeof t, "ask for %ld triangles or more", (long)((double)tot * .1) / 1000 * 1000 + 3000); bd_fail(t, "%ld triangles are too few for this person", max); } for (int i = 0; i < nm; i++) hm_reduce(M[i], (int)(M[i]->nt * (M[i]->tiny ? ks : kr))); }

    /* altura pedida, chao em zero */
    double lo = 9, top = -9; for (int i = 0; i < nm; i++) for (int k = 0; k < M[i]->n; k++) { lo = fmin(lo, M[i]->p[k].y); if (!i) top = fmax(top, M[i]->p[k].y); } const double s = h->tall / (top - lo); tot = 0;
    for (int i = 0; i < nm; i++) { tot += M[i]->nt; for (int k = 0; k < M[i]->n; k++) { M[i]->p[k] = bv_mul(bv(M[i]->p[k].x, M[i]->p[k].y - lo, M[i]->p[k].z), s); for (int e = 0; e < HU_NK; e++) if (M[i]->key[e]) M[i]->key[e][k] = bv_mul(M[i]->key[e][k], s); } }
    for (int i = 0; i < nb; i++) { B[i].m.m[3] *= s; B[i].m.m[7] = (B[i].m.m[7] - lo) * s; B[i].m.m[11] *= s; }
    static const double AG[4] = {2, 8, 18, 30}, BI[4] = {16.3, 15.9, 21.5, 23.5}; double bmi = BI[3]; for (int i = 1; i < 4; i++) if (h->age <= AG[i]) { bmi = BI[i - 1] + (BI[i] - BI[i - 1]) * bd_clamp((h->age - AG[i - 1]) / (AG[i] - AG[i - 1]), 0, 1); break; } bmi *= h->mass; const double H = h->tall;
    BdJ *rn = bj_new(BJ_OBJ), *x = bj_new(BJ_OBJ), *bo = bj_new(BJ_OBJ), *co = bj_new(BJ_OBJ); const double sz[3] = {round(270 * H) / 1000, round(1000 * H) / 1000, round(170 * H) / 1000}; bj_set(bo, "species", bj_str("human")); bj_set(bo, "sex", bj_str(h->woman ? "female" : "male")); bj_set(bo, "age", bj_num(h->age)); bj_set(bo, "height", bj_num(round(H * 1e4) / 1e4)); bj_set(co, "shape", bj_str("capsule")); bj_set(co, "size", bj_darr(sz, 3)); bj_set(co, "mass", bj_num(round(bmi * H * H * 10) / 10)); bj_set(x, "body", bo); bj_set(x, "collision", co); if (saved) bj_set(x, "wear", bj_parse(saved, strlen(saved), "wear")); bj_set(rn, "name", bj_str("rig")); bj_set(rn, "extras", x);
    const int rig = bd_node_add(g, rn, -1); int *id = BD_NEW(int, nb); double *ib = BD_NEW(double, 16 * nb); BdJ *jo = bj_new(BJ_ARR);
    for (int i = 0; i < nb; i++) {
        BdM l = B[i].m, inv; if (B[i].parent >= 0) { bm_inv(&B[B[i].parent].m, &inv); l = bm_mul(&inv, &B[i].m); } const BdQ r = bm_quat(&l); const double T[3] = {l.m[3], l.m[7], l.m[11]}, Q[4] = {r.x, r.y, r.z, r.w}; BdJ *n = bj_new(BJ_OBJ), *e = bj_new(BJ_OBJ); bj_set(e, "role", bj_str(B[i].role)); bj_set(n, "name", bj_str(B[i].name)); bj_set(n, "translation", bj_darr(T, 3)); bj_set(n, "rotation", bj_darr(Q, 4)); bj_set(n, "extras", e);
        id[i] = bd_node_add(g, n, B[i].parent >= 0 ? id[B[i].parent] : rig); bj_push(jo, bj_num(id[i])); bm_inv(&B[i].m, &inv); for (int c = 0; c < 4; c++) for (int k = 0; k < 4; k++) ib[16 * i + 4 * c + k] = k < 3 ? inv.m[4 * k + c] : c == 3;
    }
    BdJ *sk = bj_new(BJ_OBJ); bj_set(sk, "name", bj_str("rig")); bj_set(sk, "inverseBindMatrices", bj_num(bd_acc_add(g, ib, nb, "MAT4", 5126, 0, 0))); bj_set(sk, "joints", jo); bj_push(bj_need(g->root, "skins", BJ_ARR), sk); for (int i = 0; i < nm; i++) hm_write(g, M[i], hw_get(q, "expression"), rig, 0);
    int k = snprintf(note, ncap, "%s, %g years, %.2f m, %s, %s build, skin %s, %ld triangles, %d bones, %s face, wearing ", h->woman ? "female" : "male", h->age, H, hw_get(q, "ancestry"), h->custom ? "stylized" : hw_get(q, "build"), h->skin, tot, nb, hw_get(q, "expression")); for (int i = 0; i < wear->n && k < (int)ncap; i++) { if (wear->v[i].held) continue; const WrPart *z = &wear->v[i].p[0]; k += snprintf(note + k, ncap - (size_t)k, "%s%s%s %s, ", z->dye, z->dye[0] ? " " : "", !strcmp(z->type, "shoe") || !strcmp(z->type, "made") ? "" : z->mat, wear->v[i].name); }
    for (int i = 0; i < fit.n && k < (int)ncap; i++) if (!(cov & (i ? WR_B : WR_T)) && !(!i && notop)) k += snprintf(note + k, ncap - (size_t)k, "%s %s%s%s, ", fit.p[i].dye, strcmp(fit.p[i].pat, "plain") ? fit.p[i].pat : "", strcmp(fit.p[i].pat, "plain") ? " " : "", i && torn ? "torn shorts" : i && shortc ? "shorts" : fit.p[i].g); if (k < (int)ncap) snprintf(note + k, ncap - (size_t)k, "%s", shoe_ ? shoe_->id : dress && !(cov & WR_F) && !h->brute ? fit.shoes : wear->n ? "" : "nothing"); if (*hw_get(q, "metal")) { const size_t z = strlen(note); snprintf(note + z, ncap - z, ", metal parts: %s", hw_get(q, "metal")); } return g;
}
