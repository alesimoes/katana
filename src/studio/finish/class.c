/* ---------- studio/finish/class.c: o que cada classe de objeto sabe de si: tamanho real, proporcao, frente, pivo, orcamento ----------
 * Frente em +Z, X para o lado, Y para cima. ax: medida que vale `size` (h altura, w largura, l comprimento em Z, m a maior).
 * w, h, l: proporcao esperada, so para escolher a direcao (0 = nao se sabe). front: t = a ponta mais fina e a frente (cano, bico do pe, lamina),
 * T = a mais grossa (martelo), b = o encosto fica atras, 0 = fica como veio. piv: b base, c centro, g punho de arma de fogo, k cabo atras, h dobradica.
 * round: 1 = sem lados retos, nao se endireita pelo contorno. tris: teto do modelo de perto; a reducao para antes quando a forma ja nao muda. solid: numero de cascos da colisao; 0 = a propria malha reduzida (so para coisa parada). */
typedef struct { const char *n, *alias; char ax; double size, w, h, l; char front, piv, round; int solid, tris, tex; double mass; } SmfClass;
static const SmfClass SMF_CLS[] = {
    {"object", "prop|thing|objeto", 'm', 1, 0, 0, 0, 0, 'b', 0, 8, 40000, 4096, 10},
    {"pistol", "handgun|revolver|pistola", 'l', .20, .03, .14, .20, 't', 'g', 0, 4, 48000, 4096, 1},
    {"smg", "submachine|submetralhadora", 'l', .55, .06, .25, .55, 't', 'g', 0, 5, 64000, 4096, 3},
    {"rifle", "gun|weapon|carbine|arma|fuzil", 'l', .90, .07, .26, .90, 't', 'g', 0, 6, 80000, 4096, 3.6},
    {"shotgun", "espingarda|escopeta", 'l', 1.0, .06, .20, 1.0, 't', 'g', 0, 5, 64000, 4096, 3.5},
    {"sniper", "", 'l', 1.2, .08, .25, 1.2, 't', 'g', 0, 6, 80000, 4096, 6},
    {"knife", "dagger|faca", 'l', .30, .02, .05, .30, 't', 'k', 0, 2, 20000, 2048, .3},
    {"sword", "katana|machete|espada|facao", 'l', 1.0, .04, .15, 1.0, 't', 'k', 0, 3, 32000, 4096, 1.3},
    {"bat", "club|taco", 'l', .85, .07, .07, .85, 'T', 'k', 0, 1, 16000, 2048, 1},
    {"axe", "hammer|machado|martelo", 'l', .70, .05, .22, .70, 'T', 'k', 0, 3, 24000, 2048, 1.8},
    {"shoe", "sneaker|boot|tenis|sapato|bota", 'l', .30, .11, .13, .30, 't', 'b', 1, 3, 48000, 4096, .4},
    {"helmet", "capacete", 'h', .27, 0, 0, 0, 0, 'b', 1, 4, 32000, 4096, 1.4},
    {"hat", "cap|chapeu|bone", 'm', .30, 0, 0, 0, 0, 'b', 1, 3, 48000, 4096, .2},
    {"bag", "backpack|mochila|bolsa", 'h', .45, 0, 0, 0, 0, 'b', 1, 3, 36000, 4096, 2},
    {"strap", "", 'h', .25, 0, 0, 0, 0, 'b', 1, 1, 2500, 1024, .2},      /* repetida varias vezes em volta do corpo: leve */
    {"bottle", "garrafa", 'h', .28, 0, 0, 0, 0, 'b', 1, 2, 16000, 2048, .8},
    {"mug", "cup|caneca|copo", 'h', .10, 0, 0, 0, 0, 'b', 1, 3, 12000, 2048, .3},
    {"phone", "celular|telefone", 'm', .155, 0, 0, 0, 0, 'c', 0, 1, 12000, 2048, .2},
    {"toy", "brinquedo", 'm', .25, 0, 0, 0, 0, 'b', 1, 5, 32000, 2048, .3},
    {"ball", "bola", 'm', .22, 0, 0, 0, 0, 'c', 1, 1, 12000, 2048, .43},
    {"food", "comida|fruit|fruta", 'm', .15, 0, 0, 0, 0, 'b', 1, 2, 16000, 2048, .3},
    {"guitar", "violao|guitarra", 'h', 1.0, 0, 0, 0, 0, 'b', 0, 4, 36000, 4096, 3},
    {"chair", "stool|cadeira|banco", 'h', .95, .50, .95, .55, 'b', 'b', 0, 10, 36000, 4096, 6},
    {"armchair", "poltrona", 'h', .95, .85, .95, .90, 'b', 'b', 0, 8, 40000, 4096, 25},
    {"sofa", "couch", 'w', 2.0, 2.0, .85, .90, 'b', 'b', 0, 8, 48000, 4096, 50},
    {"bed", "cama", 'l', 2.05, 1.5, .90, 2.05, 'b', 'b', 0, 8, 48000, 4096, 60},
    {"table", "desk|mesa", 'h', .75, 0, 0, 0, 0, 'b', 0, 8, 28000, 4096, 25},
    {"cabinet", "wardrobe|shelf|armario|estante", 'h', 1.9, 0, 0, 0, 0, 'b', 0, 6, 36000, 4096, 60},
    {"lamp", "luminaria|abajur", 'h', 1.5, 0, 0, 0, 0, 'b', 1, 4, 24000, 2048, 4},
    {"streetlight", "poste", 'h', 6, 0, 0, 0, 0, 'b', 1, 4, 24000, 2048, 150},
    {"tv", "monitor|televisao", 'w', 1.1, 1.1, .65, .12, 0, 'b', 0, 3, 16000, 2048, 12},
    {"fridge", "geladeira", 'h', 1.8, 0, 0, 0, 0, 'b', 0, 2, 24000, 4096, 80},
    {"crate", "box|chest|caixa|bau", 'm', .60, 0, 0, 0, 0, 'b', 0, 3, 20000, 2048, 15},
    {"barrel", "barril|tambor", 'h', .90, 0, 0, 0, 0, 'b', 1, 1, 20000, 2048, 25},
    {"bin", "trash|lixeira", 'h', 1.0, 0, 0, 0, 0, 'b', 0, 3, 24000, 2048, 12},
    {"cone", "", 'h', .70, 0, 0, 0, 0, 'b', 1, 2, 8000, 2048, 3},
    {"bench", "banco_praca", 'w', 1.6, 1.6, .85, .60, 'b', 'b', 0, 8, 28000, 4096, 40},
    {"door", "porta", 'h', 2.1, .90, 2.1, .08, 0, 'h', 0, 1, 20000, 4096, 30},
    {"window", "janela", 'h', 1.2, 0, 0, 0, 0, 'b', 0, 4, 16000, 2048, 20},
    {"sign", "placa", 'h', 2.2, 0, 0, 0, 0, 'b', 0, 3, 12000, 2048, 15},
    {"fence", "cerca|grade", 'w', 2.0, 0, 0, 0, 0, 'b', 0, 3, 20000, 2048, 30},
    {"house", "home|casa|shack|barraco", 'h', 6, 0, 0, 0, 0, 'b', 0, 0, 80000, 4096, 0},
    {"building", "predio|store|loja|edificio", 'h', 18, 0, 0, 0, 0, 'b', 0, 0, 100000, 4096, 0},
    {"tree", "arvore|palm", 'h', 6, 0, 0, 0, 0, 'b', 1, 3, 80000, 4096, 0},
    {"bush", "plant|planta|arbusto", 'h', 1, 0, 0, 0, 0, 'b', 1, 2, 32000, 2048, 0},
    {"rock", "stone|pedra", 'm', 1, 0, 0, 0, 0, 'b', 1, 3, 24000, 4096, 600},
    {"statue", "figure|estatua|animal|creature", 'h', 1.9, 0, 0, 0, 0, 'b', 1, 8, 100000, 4096, 120},
};
#define SMF_NCLS ((int)(sizeof SMF_CLS / sizeof *SMF_CLS))
static const SmfClass SMF_CAR = {"vehicle", "", 'l', 4.2, 0, 0, 0, 0, 'b', 0, 8, 90000, 4096, 1200};
static int smf_word(const char *list, const char *w) { const size_t n = strlen(w); for (const char *p = list; n && *p;) { const size_t k = strcspn(p, "|"); if (k == n && !strncasecmp(p, w, n)) return 1; p += k + (p[k] == '|'); } return 0; }
static int smf_vehicle(const char *w) { for (int i = 0; i < SI_NCLS; i++) if (!strcmp(w, SI_CLS[i].n)) return 1; return 0; }
/* NULL se nao existe; veiculo: *car = a classe de studio/import/vehicle.c ("" = ela decide) */
static const SmfClass *smf_class(const char *w, const char **car) {
    *car = NULL; if (!w || !*w) return &SMF_CLS[0];
    if (!strcasecmp(w, "vehicle") || !strcasecmp(w, "veiculo") || !strcasecmp(w, "carro")) { *car = ""; return &SMF_CAR; }
    if (!strcasecmp(w, "motorcycle")) w = "moto"; if (!strcasecmp(w, "bike")) w = "bicycle"; if (smf_vehicle(w)) { *car = w; return &SMF_CAR; }
    for (int i = 0; i < SMF_NCLS; i++) if (!strcasecmp(w, SMF_CLS[i].n) || smf_word(SMF_CLS[i].alias, w)) return &SMF_CLS[i];
    return NULL;
}
static void smf_names(char *o, size_t cap) { size_t k = 0; for (int i = 0; i < SMF_NCLS && k < cap; i++) k += (size_t)snprintf(o + k, cap - k, "%s%s", i ? " " : "", SMF_CLS[i].n); if (k < cap) snprintf(o + k, cap - k, " vehicle"); for (int i = 0; i < SI_NCLS && (k = strlen(o)) < cap; i++) snprintf(o + k, cap - k, " %s", SI_CLS[i].n); }

/* ---- direcao ---- */
static void smf_spin(SiModel *m, SiV axis, double deg) { si_xform(m, si_qaxis(axis, deg * SI_PI / 180), 1, si_v(0, 0, 0)); }
static double smf_fit(const SmfClass *c, SiV d) {      /* distancia entre as proporcoes, sem contar o tamanho */
    const double a[3] = {log(si_max(d.x, 1e-9)), log(si_max(d.y, 1e-9)), log(si_max(d.z, 1e-9))}, b[3] = {log(c->w), log(c->h), log(c->l)}; double ma = 0, mb = 0, s = 0;
    for (int i = 0; i < 3; i++) { ma += a[i] / 3; mb += b[i] / 3; } for (int i = 0; i < 3; i++) s += (a[i] - ma - b[i] + mb) * (a[i] - ma - b[i] + mb); return s;
}
/* gerador as vezes entrega o objeto torto em volta de Y: o retangulo de menor area no chao diz quanto */
static void smf_square(SiModel *m) {
    const int st = m->nv > 40000 ? m->nv / 40000 : 1; double best = 1e300, zero = 0; int at = 0;
    for (int g = -44; g <= 45; g++) {
        const double c = cos(g * SI_PI / 180), s = sin(g * SI_PI / 180); double x0 = 1e30, x1 = -1e30, z0 = 1e30, z1 = -1e30;
        for (int i = 0; i < m->nv; i += st) { const float *p = m->V[i].p; const double x = c * p[0] + s * p[2], z = -s * p[0] + c * p[2]; x0 = si_min(x0, x); x1 = si_max(x1, x); z0 = si_min(z0, z); z1 = si_max(z1, z); }
        const double a = (x1 - x0) * (z1 - z0); if (!g) zero = a; if (a < best) { best = a; at = g; }
    }
    if (at && abs(at) > 2 && best < 0.88 * zero) { smf_spin(m, si_v(0, 1, 0), at); si_note(m, "it was turned %d degrees to stand square", at); }
}
/* altura media e altura no meio de cada fatia ao longo de Z */
static void smf_slices(const SiModel *m, int n, double *lo, double *hi) {
    SiV a, b; si_box(m, &a, &b); const double L = si_max(b.z - a.z, 1e-9); for (int i = 0; i < n; i++) { lo[i] = 1e30; hi[i] = -1e30; }
    for (int t = 0; t < m->nt; t++) {
        double z0 = 1e30, z1 = -1e30, y0 = 1e30, y1 = -1e30; for (int k = 0; k < 3; k++) { const float *p = m->V[m->T[t].v[k]].p; z0 = si_min(z0, p[2]); z1 = si_max(z1, p[2]); y0 = si_min(y0, p[1]); y1 = si_max(y1, p[1]); }
        const int i0 = (int)si_clamp((z0 - a.z) / L * n, 0, n - 1), i1 = (int)si_clamp((z1 - a.z) / L * n, 0, n - 1); if (i1 - i0 > 1) { for (int i = i0 + 1; i < i1; i++) { lo[i] = si_min(lo[i], y0); hi[i] = si_max(hi[i], y1); } }      /* aproximado nos triangulos compridos */
        lo[i0] = si_min(lo[i0], y0); hi[i0] = si_max(hi[i0], y1); lo[i1] = si_min(lo[i1], y0); hi[i1] = si_max(hi[i1], y1);
    }
    for (int i = 0; i < n; i++) if (lo[i] > hi[i]) lo[i] = hi[i] = (a.y + b.y) / 2;
}
static void smf_orient(SiModel *m, const SmfClass *c, const char *up, const char *front) {
    SiV lo, hi, f; si_box(m, &lo, &hi); SiV d = si_sub(hi, lo); if (!c->round) smf_square(m);
    if (front && *front && si_axis(front, &f)) { si_front(m, f); return; }
    if (c->l > 0) {
        si_box(m, &lo, &hi); d = si_sub(hi, lo); const SiV D[3][2] = {{{d.x, d.y, d.z}, {d.z, d.y, d.x}}, {{d.x, d.z, d.y}, {d.y, d.z, d.x}}, {{d.y, d.x, d.z}, {d.z, d.x, d.y}}};      /* de pe; deitado sobre X; deitado sobre Z */
        const double e0 = smf_fit(c, D[0][0]), e1 = smf_fit(c, D[0][1]); double up0 = si_min(e0, e1), eb = up0; int kb = 0, yb = e1 < 0.6 * e0;
        if (!(up && *up)) for (int k = 1; k < 3; k++) for (int y = 0; y < 2; y++) { const double e = smf_fit(c, D[k][y]); if (e < eb && e < 0.3 * up0 && up0 > 0.8) { eb = e; kb = k; yb = y; } }
        if (kb) { smf_spin(m, kb == 1 ? si_v(1, 0, 0) : si_v(0, 0, 1), -90); si_note(m, "it was lying down for its class: it was stood up; look at the picture, use --up if it is upside down"); }
        if (yb) smf_spin(m, si_v(0, 1, 0), 90);
    }
    if (c->front == 't' || c->front == 'T') {
        double a[20], b[20], z0 = 0, z1 = 0; smf_slices(m, 20, a, b); for (int i = 0; i < 5; i++) { z0 += b[i] - a[i]; z1 += b[19 - i] - a[19 - i]; }
        if (fabs(z0 - z1) < 0.12 * (z0 + z1)) si_note(m, "which end is the front was not clear: look at the picture, use --front -z if it points backwards");
        if ((c->front == 't') == (z1 > z0)) smf_spin(m, si_v(0, 1, 0), 180);
    } else if (c->front == 'b') {
        si_box(m, &lo, &hi); double A = 0, s = 0; const double y = lo.y + 0.68 * (hi.y - lo.y), mid = (lo.z + hi.z) / 2; for (int t = 0; t < m->nt; t++) { const float *p = m->V[m->T[t].v[0]].p; if (p[1] > y) { const double q = si_len(si_tn(m, t)); A += q; s += q * (p[2] - mid); } }
        const double k = A > 0 ? s / A / si_max(hi.z - lo.z, 1e-9) : 0; if (k > 0.03) smf_spin(m, si_v(0, 1, 0), 180); if (fabs(k) <= 0.03) si_note(m, "no back rest was seen: the front stays as it came; use --front");
    }
}
/* ---- tamanho ---- */
static double smf_scale(SiModel *m, const SmfClass *c, double size, const char *axis) {      /* devolve a medida final */
    SiV lo, hi; si_box(m, &lo, &hi); const SiV d = si_sub(hi, lo); const char ax = axis && *axis ? (!strcmp(axis, "height") ? 'h' : !strcmp(axis, "width") ? 'w' : !strcmp(axis, "length") ? 'l' : 'm') : c->ax;
    const double now = ax == 'h' ? d.y : ax == 'w' ? d.x : ax == 'l' ? d.z : si_max(d.x, si_max(d.y, d.z)), un = m->unit > 0 ? m->unit : 1; if (now <= 0) return 0;
    double want = size; if (!(want > 0)) {      /* o arquivo ja pode vir em metros; um cubo de lado 1 ou 2 e so o espaco do gerador */
        const double big = si_max(d.x, si_max(d.y, d.z)) * un; const int unitbox = fabs(big - 1) < 0.02 || fabs(big - 2) < 0.04; want = !unitbox && now * un > 0.7 * c->size && now * un < 1.45 * c->size ? now * un : c->size;
        if (!strcmp(c->n, "object")) { if (!unitbox && big > 0.02 && big < 30) want = now * un; else si_note(m, "DEFECT: the real size is not known: %.2f m was used; say --class or --size", c->size); }
    }
    si_xform(m, (SiQ){0, 0, 0, 1}, want / now, si_v(0, 0, 0)); return want;
}
/* ---- pivo: devolve o ponto que vira a origem ---- */
static SiV smf_pivot(const SiModel *m, char k, const char **what) {
    SiV lo, hi; si_box(m, &lo, &hi); SiV p = {(lo.x + hi.x) / 2, lo.y, (lo.z + hi.z) / 2}; const double L = hi.z - lo.z, H = hi.y - lo.y; *what = "centre of the base";
    if (k == 'c') { p.y = (lo.y + hi.y) / 2; *what = "centre"; }
    if (k == 'h') { p.x = lo.x; *what = "hinge, at the -X edge"; }
    if (k == 't') { p.y = hi.y; *what = "top"; }
    if (k == 'k') { double a[20], b[20]; smf_slices(m, 20, a, b); p.z = lo.z + 0.15 * L; p.y = (a[3] + b[3]) / 2; *what = "handle"; }
    if (k == 'g') {      /* o que desce mais atras, tirando a coronha, que encosta no fim */
        enum { N = 60 }; double a[N], b[N], s[N]; smf_slices(m, N, a, b); memcpy(s, a, sizeof s); for (int i = 1; i < N; i++) for (int j = i; j && s[j] < s[j - 1]; j--) { const double t = s[j]; s[j] = s[j - 1]; s[j - 1] = t; }
        const double line = s[2 * N / 3], cut = line - 0.25 * (line - lo.y) - 0.04 * H; int from = -1, to = -1;
        for (int i = 0; i < N; i++) { if (a[i] >= cut) continue; int j = i; while (j + 1 < N && a[j + 1] < cut) j++; if (from < 0 || (from == 0 && to < N / 4)) { from = i; to = j; if (i > 1) break; } i = j; }
        *what = "grip"; if (from < 0) { p.z = lo.z + 0.25 * L; p.y = line; } else { p.z = lo.z + L * (2 * from + si_min(to + 1 - from, N / 6)) / 2 / N; p.y = line; }
    }
    return p;
}
