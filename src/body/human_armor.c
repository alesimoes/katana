/* ---------- body/human_armor.c: armadura lisa de corpo inteiro: chapas com volume tiradas do proprio corpo e um capacete ----------
 * Cada chapa e um pedaco da pele lisa, cortado numa linha limpa, afastado do corpo e com borda; leva os pesos da pele e dobra junto.
 * O capacete e uma casca propria em volta da cabeca, com placa frontal, queixo e fendas dos olhos (docs/body/models.md). */
enum { AR_CHEST, AR_ABS, AR_HIPS, AR_SHOULDER, AR_UPPER, AR_FORE, AR_THIGH, AR_KNEE, AR_SHIN, AR_BOOT, AR_N };
/* quanto o ponto esta dentro da chapa k (m; > 0 dentro) */
static double ar_field(const WrBody *b, int k, BdV p, const float *w) {
    const int sd = p.x < 0; const double arm = wr_grp(b, w, WR_ARMS), leg = wr_grp(b, w, WR_LEGS), ax = fabs(p.x), S = wr_scale(b), ny = b->neck.y;
    const double ta = arm > .25 ? wr_limb(b->arm[sd], p, NULL, NULL) : -1, tl = leg > .25 ? wr_limb(b->leg[sd], p, NULL, NULL) : -1;
    const double La = bv_dist(b->arm[sd][0], b->arm[sd][1]), Lf = bv_dist(b->arm[sd][1], b->arm[sd][2]), Lt = bv_dist(b->leg[sd][0], b->leg[sd][1]), Ls = bv_dist(b->leg[sd][1], b->leg[sd][2]), torso = (.5 - arm) * .08, head = ny + .030 - p.y;
    const double sh = fabs(b->arm[sd][0].x);
    switch (k) {
        case AR_CHEST: return fmin(fmin(torso, head), fmin(fmin(p.y - (ny - .235 * S + .32 * fmax(0, .09 - ax)* -1 + .16 * fmax(0, ax - .05)), sh * 1.02 - ax), ax - .0045));
        case AR_ABS: { double v = -9; const double top = ny - .215 * S, bot = b->waist - .045 * S, h = (top - bot) / 3; for (int i = 0; i < 3; i++) v = fmax(v, fmin(p.y - (bot + i * h + .002), bot + (i + 1) * h - .002 - p.y)); return fmin(v, torso); }
        case AR_HIPS: return fmin(fmin(b->waist - .048 * S - p.y, p.y - (b->crotch + .022 + .85 * fmax(0, ax - .04))), (.55 - arm) * .08);
        case AR_SHOULDER: { const BdV c = bv_lerp(b->arm[sd][0], b->arm[sd][1], .10); return fmin(.115 * S - bv_dist(p, bv_add(c, bv((sd ? -.012 : .012), .028, 0))), head - .03); }
        case AR_UPPER: return ta < 0 ? -1 : fmin((ta - .30) * La, (.93 - ta) * La);
        case AR_FORE: return ta < 0 ? -1 : fmin((ta - 1.08) * Lf, (2.0 - ta) * Lf);
        case AR_THIGH: return tl < 0 ? -1 : fmin(fmin((tl - .06) * Lt, (.93 - tl) * Lt), ax - .006);
        case AR_KNEE: return tl < 0 ? -1 : fmin(.062 * S - bv_dist(p, bv_add(b->leg[sd][1], bv(0, .005, .055 * S))), ax - .008);
        case AR_SHIN: return tl < 0 ? -1 : fmin((tl - 1.07) * Ls, (1.93 - tl) * Ls);
        case AR_BOOT: return p.y < b->knee ? b->ankle + .10 * S - p.y : -1;
    }
    return -1;
}
#define AR_LINE .0032
/* distancia com sinal ate o vinco da chapa k */
static double ar_seam(const WrBody *b, int k, BdV p) {
    const int sd = p.x < 0; const double ax = fabs(p.x), S = wr_scale(b);
    switch (k) {
        case AR_CHEST: return ax < .055 * S ? p.y - (b->neck.y - .175 * S + .35 * ax) : p.y - (b->neck.y - .085 * S - .22 * ax);
        case AR_ABS: return ax - .058 * S;
        case AR_HIPS: return p.y - (b->crotch + .085 * S + .45 * ax);
        case AR_THIGH: return ax - fabs(b->leg[sd][0].x) - .012 - .12 * (p.y - b->knee - .2);
        case AR_SHIN: return ax - fabs(b->leg[sd][1].x) - .022 + .06 * (p.y - b->ankle - .2);
        case AR_FORE: return p.y - (b->arm[sd][1].y + b->arm[sd][2].y) / 2 - .5 * (p.z - b->arm[sd][1].z);
        case AR_UPPER: return p.y - (b->arm[sd][0].y + b->arm[sd][1].y) / 2 + .6 * (ax - fabs(b->arm[sd][0].x + b->arm[sd][1].x) / 2);
        case AR_SHOULDER: return p.y - b->arm[sd][0].y - .012;
    }
    return 1;
}
/* uma chapa: corta, afasta e fecha a borda; off: distancia do corpo; mat: cor */
static void ar_plate(Mech *K, const WrBody *b, int k, double off, int mat) {
    WrMesh *m = wm_copy(b->skin); double *q = BD_NEW(double, m->n); for (int i = 0; i < m->n; i++) { q[i] = ar_field(b, k, m->p[i], wm_w(m, i)); if (q[i] == 0) q[i] = 1e-6; } wm_split(m, q, 1); bd_free(q); if (!m->nt) { wm_free(m); return; } wm_compact(m);
    wm_smooth(m, k == AR_BOOT ? 14 : 3, NULL, .4);
    { double *z = BD_NEW(double, m->n); for (int i = 0; i < m->n; i++) { z[i] = ar_seam(b, k, m->p[i]); if (z[i] == 0) z[i] = 1e-6; } wm_split(m, z, 0); bd_free(z); } BdV *n = wm_normals(m); int *tw = wm_twins(m); char *edge = BD_NEW(char, m->n); for (int i = 0; i < 3 * m->nt; i++) if (tw[i] < 0) edge[m->t[i]] = edge[m->t[WM_NEXT(i)]] = 1;
    BdV *o = BD_NEW(BdV, m->n); for (int i = 0; i < m->n; i++) o[i] = bv_mad(m->p[i], n[i], off * (edge[i] ? .62 : 1));
    BdV *on = BD_NEW(BdV, m->n); for (int i = 0; i < m->nt; i++) { const int *t = m->t + 3 * i; const BdV f = bv_cross(bv_sub(o[t[1]], o[t[0]]), bv_sub(o[t[2]], o[t[0]])); for (int e = 0; e < 3; e++) on[t[e]] = bv_add(on[t[e]], f); }
    int *id = BD_NEW(int, m->n); double acc[HU_NB]; for (int i = 0; i < m->n; i++) { id[i] = mch_v(K, o[i], on[i]); const float *w = wm_w(m, i); for (int z = 0; z < b->nb; z++) acc[z] = w[z]; hu_four(acc, b->nb, K->m->j + 4 * id[i], K->m->w + 4 * id[i]); }
    for (int i = 0; i < m->nt; i++) { const int *t = m->t + 3 * i; const BdV c = bv_mul(bv_add(bv_add(m->p[t[0]], m->p[t[1]]), m->p[t[2]]), 1. / 3); mch_t(K, id[t[0]], id[t[1]], id[t[2]], mat); (void)c; }
    for (int i = 0; i < 3 * m->nt; i++) if (tw[i] >= 0 && i < tw[i]) {      /* o friso do vinco: uma fita escura sobre as arestas da linha de corte */
        const int a = m->t[i], c = m->t[WM_NEXT(i)]; if (fabs(ar_seam(b, k, m->p[a])) > .0016 || fabs(ar_seam(b, k, m->p[c])) > .0016) continue; int v[4];
        for (int u = 0; u < 4; u++) { const int q = u == 1 || u == 2 ? c : a; const BdV nn = bv_norm(on[q]), d = bv_norm(bv_cross(nn, bv_sub(o[c], o[a]))); v[u] = mch_v(K, bv_mad(bv_mad(o[q], nn, .0009), d, u < 2 ? AR_LINE * .7 : -AR_LINE * .7), nn); memcpy(K->m->j + 4 * v[u], K->m->j + 4 * id[q], 16); memcpy(K->m->w + 4 * v[u], K->m->w + 4 * id[q], 32); }
        mch_quad(K, v[0], v[1], v[2], v[3], SUIT_N);      /* SUIT_N: o escuro */
    }
    for (int i = 0; i < 3 * m->nt; i++) if (tw[i] < 0) {      /* a parede da borda */
        const int a = m->t[i], c = m->t[WM_NEXT(i)], z = m->t[WM_NEXT(WM_NEXT(i))]; const BdV e = bv_norm(bv_sub(m->p[c], m->p[a])); BdV d = bv_sub(m->p[a], m->p[z]); d = bv_norm(bv_mad(d, e, -bv_dot(d, e)));
        const int v[4] = {mch_v(K, o[a], d), mch_v(K, o[c], d), mch_v(K, bv_mad(m->p[c], n[c], .001), d), mch_v(K, bv_mad(m->p[a], n[a], .001), d)}; const int src[4] = {a, c, c, a};
        for (int u = 0; u < 4; u++) { memcpy(K->m->j + 4 * v[u], K->m->j + 4 * id[src[u]], 16); memcpy(K->m->w + 4 * v[u], K->m->w + 4 * id[src[u]], 32); }
        mch_quad(K, v[0], v[1], v[2], v[3], mat);
    }
    bd_free(n); bd_free(tw); bd_free(edge); bd_free(o); bd_free(on); bd_free(id); wm_free(m);
}
/* capacete: casca em volta da cabeca. mats: casco, placa da face, fenda, olho aceso */
static void ar_helmet(Mech *K, const HbObj *ob, const BdV *p, const HuBone *B, int nb, double chin, BdV eye, int shell, int face, int dark, int lens) {
    int head = -1; for (int i = 0; i < nb; i++) if (!strcmp(B[i].name, "head")) head = i; if (head < 0) return; K->bone = head;
    double top = -9, w = 0, zf = -9, zb = 9; for (int v = 0; v < 13380 && v < ob->n; v++) if (p[v].y > chin + .03) { top = fmax(top, p[v].y); zf = fmax(zf, p[v].z); zb = fmin(zb, p[v].z); if (p[v].y > eye.y - .01 && p[v].y < eye.y + .04) w = fmax(w, fabs(p[v].x)); }
    const double rx = w + .004, cy = eye.y + .012, ry = top - cy + .012, cz = .5 * (zf + zb), rz = .5 * (zf - zb) + .006, low = chin - .012, ex = fabs(eye.x);
    enum { NU = 144, NV = 110 }; int (*id)[NU + 1] = bd_alloc(sizeof *id * (NV + 1)); char (*mt)[NU + 1] = bd_alloc(sizeof *mt * (NV + 1));
    BdV (*P)[NU + 1] = bd_alloc(sizeof *P * (NV + 1));
    for (int i = 0; i <= NV; i++) for (int j = 0; j <= NU; j++) {
        const double v = (double)i / NV, a = 2 * BD_PI * j / NU, y = top + .012 - v * (top + .012 - low), s = sin(a), c = cos(a); double r = y > cy ? sqrt(fmax(0, 1 - pow((y - cy) / ry, 2.3))) : 1, jaw = bd_smooth(cy - .02, low, y);
        const double kx = rx * r * (1 - .30 * jaw), kz = rz * r * (c > 0 ? 1 - .06 * jaw : 1 - .20 * jaw); double x = kx * (s < 0 ? -1 : 1) * pow(fabs(s), .82), z = cz + kz * (c < 0 ? -1 : 1) * pow(fabs(c), .82);
        /* placa da face: testa em V, macas e queixo em bico */
        const double ax = fabs(x), brow = eye.y + .036 - .10 * fmax(0, .03 - ax) + .10 * fmax(0, ax - .05), side = .058 - .55 * fmax(0, eye.y - .045 - y); const int front = c > 0;
        const double in = front ? fmin(fmin(brow - y, side - ax), y - (low + .006)) : -1; int m = shell; double lift = 0;
        if (in > 0) { m = face; lift = .0055 * bd_smooth(0, .004, in); if (in < .0022) m = dark; }
        if (front && in > 0) { const double qx = (ax - ex) / .0185, qy = (y - eye.y - .001 - .28 * (ax - ex)) / .0058; const double q = fmax(fabs(qx), fabs(qy) + .35 * fabs(qx)); if (q < 1) { m = lens; lift = .0015; } else if (q < 1.35) { m = dark; lift = .003; }
            if (fabs(y - (eye.y - .062 + .30 * ax)) < .0017 && ax < .030) { m = dark; lift = .002; } if (ax < .0016 && y < eye.y - .066) { m = dark; lift = .002; } if (fabs(ax - .036 - .35 * (eye.y - .03 - y)) < .0015 && y < eye.y - .02 && y > eye.y - .06) { m = dark; lift = .002; } }
        if (y > eye.y + .045 && fabs(ax - .022) < .0016) m = dark; if (!front && fabs(y - (cy - .035)) < .0018) m = dark; lift += y > eye.y + .05 ? .004 * bd_smooth(.022, .012, ax) : 0;      /* crista */
        const BdV o = bv_norm(bv(x, y > cy ? (y - cy) * .9 : 0, z - cz)); P[i][j] = bv_mad(bv(x, y, z), o, lift); mt[i][j] = (char)m;
    }
    for (int i = 0; i <= NV; i++) for (int j = 0; j <= NU; j++) { const BdV du = bv_sub(P[i][j < NU ? j + 1 : 1], P[i][j ? j - 1 : NU - 1]), dv = bv_sub(P[i < NV ? i + 1 : i][j], P[i ? i - 1 : 0][j]); BdV n = bv_cross(dv, du); if (bv_dot(n, bv_sub(P[i][j], bv(0, cy - .02, cz))) < 0) n = bv_mul(n, -1); if (!i) n = bv(0, 1, 0); id[i][j] = mch_v(K, P[i][j], n); }
    for (int i = 0; i < NV; i++) for (int j = 0; j < NU; j++) { const char c4[4] = {mt[i][j], mt[i][j + 1], mt[i + 1][j + 1], mt[i + 1][j]}; int m = c4[0]; for (int e = 1; e < 4; e++) if (c4[e] == lens) m = lens; else if (c4[e] == dark && m != lens) m = dark; mch_quad(K, id[i][j], id[i][j + 1], id[i + 1][j + 1], id[i + 1][j], m); }
    for (int s = -1; s <= 1; s += 2) { const BdV c = bv(s * (rx - .002), eye.y - .018, cz - .012); mch_rod(K, c, bv_add(c, bv(s * .012, 0, 0)), .027, .023, face); mch_ring(K, bv_add(c, bv(s * .012, 0, 0)), bv(1, 0, 0), .015, .0025, dark); mch_rod(K, bv_add(c, bv(s * .010, 0, 0)), bv_add(c, bv(s * .017, 0, 0)), .008, .007, shell); }
    bd_free(id); bd_free(mt); bd_free(P);
}
static int hp_mat(BdGlb *g, const char *name, double rough, int col, int nrm, int occ, int kind);
/* equipamento de armadura moderna (ou de ciborgue): propulsores, jato, repulsores e armas, cada um preso no osso dele */
static void ar_gear(Mech *K, const char *gear, const HbObj *o, const BdV *p, const HuBone *B, int nb, int body, int dark, int lens, int flame, int accent) {
    const int fire = hw_says(gear, "flame*|fire|flying|flight|chama*|fogo|voando") != 0, thr = fire || hw_says(gear, "thruster*|propulsor*"), pack = hw_says(gear, "jetpack|jet pack|mochila a jato"), palm = hw_says(gear, "repulsor*"), wrist = hw_says(gear, "wrist*|blaster*|pulso"), cannon = hw_says(gear, "cannon|canhao"), pods = hw_says(gear, "missile*|missil|misseis");
    const BdV down = bv(0, -1, 0), fw = bv(0, 0, 1);
    for (int s = 0; s < 2; s++) {
        const int shin = mch_find(B, nb, "shin", s), hand = mch_find(B, nb, "hand", s), fore = mch_find(B, nb, "forearm", s), i1 = mch_find(B, nb, "index_1", s), p1 = mch_find(B, nb, "pinky_1", s);
        if (thr && shin >= 0) { const BdV c = bv_lerp(B[shin].a, B[shin].b, .70); double back = c.z; for (int v = 0; v < 13380 && v < o->n; v++) if (fabs(p[v].y - c.y) < .015 && fabs(p[v].x - c.x) < .05) back = fmin(back, p[v].z);
            const BdV n = bv(c.x, c.y, back - .030); K->bone = shin; mch_rod(K, bv_add(n, bv(0, .055, .012)), bv_add(n, bv(0, -.035, 0)), .024, .030, body); mch_ring(K, bv_add(n, bv(0, -.036, 0)), down, .022, .005, dark); mch_rod(K, bv_add(n, bv(0, -.020, 0)), bv_add(n, bv(0, -.040, 0)), .018, .018, lens);
            if (fire) { mch_rod(K, bv_add(n, bv(0, -.040, 0)), bv_add(n, bv(0, -.17, -.015)), .019, .002, flame); mch_rod(K, bv_add(n, bv(0, -.040, 0)), bv_add(n, bv(0, -.10, -.008)), .009, .001, lens); } }
        if (palm && hand >= 0 && i1 >= 0 && p1 >= 0) { const BdV w = B[hand].a; BdV n = bv_norm(bv_cross(bv_sub(B[i1].a, w), bv_sub(B[p1].a, w))); if (n.y > 0) n = bv_mul(n, -1); const BdV c = bv_mad(bv_lerp(w, bv_lerp(B[i1].a, B[p1].a, .5), .55), n, .019);
            K->bone = hand; mch_rod(K, bv_mad(c, n, -.008), bv_mad(c, n, .003), .022, .020, dark); mch_rod(K, c, bv_mad(c, n, .006), .013, .011, lens); }
        if (wrist && fore >= 0) { const BdV a = B[fore].a, b = B[fore].b, d = bv_norm(bv_sub(b, a)); BdV u = bv(a.x < 0 ? -1 : 1, .35, 0); u = bv_norm(bv_mad(u, d, -bv_dot(u, d))); const BdV q0 = bv_mad(bv_lerp(a, b, .42), u, .060), q1 = bv_mad(bv_lerp(a, b, .86), u, .055);
            K->bone = fore; mch_rod(K, q0, q1, .019, .017, body); mch_rod(K, q1, bv_mad(q1, d, .055), .008, .008, dark); mch_ring(K, bv_mad(q1, d, .056), d, .008, .0022, accent); mch_rod(K, bv_mad(q0, d, -.02), q0, .012, .019, dark); }
    }
    const int chest = mch_find_mid(B, nb, "chest"), ua0 = mch_find(B, nb, "upper_arm", 0), ua1 = mch_find(B, nb, "upper_arm", 1); if (chest < 0 || ua0 < 0 || ua1 < 0) return;
    const double sy = (B[ua0].a.y + B[ua1].a.y) / 2; double back = 9, top[2] = {-9, -9}; for (int v = 0; v < 13380 && v < o->n; v++) { if (fabs(p[v].x) < .09 && fabs(p[v].y - (sy - .10)) < .05) back = fmin(back, p[v].z); const int s = p[v].x < 0; if (fabs(p[v].x - B[s ? ua1 : ua0].a.x * .80) < .025) top[s] = fmax(top[s], p[v].y); }
    K->bone = chest;
    if (pack && back < 9) { mch_rod(K, bv(0, sy - .02, back - .030), bv(0, sy - .20, back - .030), .050, .042, dark);
        for (int s = -1; s <= 1; s += 2) { const BdV a = bv(s * .072, sy + .01, back - .050), b = bv(s * .085, sy - .22, back - .065); mch_rod(K, a, b, .040, .044, body); mch_ball(K, a, .040, body); mch_ring(K, b, down, .030, .007, dark); mch_rod(K, bv_add(b, bv(0, .02, 0)), bv_add(b, bv(0, -.008, 0)), .025, .025, lens); mch_rod(K, bv(s * .10, sy - .04, back - .055), bv(s * .25, sy - .17, back - .075), .020, .004, accent);
            if (fire) { mch_rod(K, b, bv_add(b, bv(0, -.24, -.03)), .028, .002, flame); mch_rod(K, b, bv_add(b, bv(0, -.13, -.016)), .013, .001, lens); } } }
    if (cannon && top[1] > -9) { const BdV base = bv(B[ua1].a.x * .74, top[1] + .010, B[ua1].a.z - .015), head = bv_add(base, bv(0, .075, 0)); mch_rod(K, base, head, .014, .012, dark); mch_rod(K, bv_add(head, bv(0, .012, -.045)), bv_add(head, bv(0, .012, .055)), .027, .025, body); mch_rod(K, bv_add(head, bv(0, .012, .05)), bv_add(head, bv(0, .012, .15)), .013, .012, dark); mch_ring(K, bv_add(head, bv(0, .012, .148)), fw, .013, .0035, accent); mch_rod(K, bv_add(head, bv(0, .012, .135)), bv_add(head, bv(0, .012, .152)), .007, .007, lens); }
    if (pods && top[0] > -9) { const BdV c = bv(B[ua0].a.x * .80, top[0] + .040, B[ua0].a.z - .010); mch_rod(K, bv_add(c, bv(0, -.045, 0)), c, .014, .014, dark); mch_rod(K, bv_add(c, bv(0, 0, -.045)), bv_add(c, bv(0, 0, .045)), .040, .040, body);
        for (int i = 0; i < 5; i++) { const double an = 2 * BD_PI * i / 5; const BdV q = bv_add(c, bv(i ? .022 * cos(an) : 0, i ? .022 * sin(an) : 0, .043)); mch_rod(K, q, bv_add(q, bv(0, 0, .012)), .0085, .0085, dark); mch_rod(K, bv_add(q, bv(0, 0, .010)), bv_add(q, bv(0, 0, .024)), .0060, .001, accent); } }
}
/* a armadura inteira: chapas, capacete e o nucleo do peito, cada cor no seu material */
static HmMesh *ar_build(const HuMan *h, const HuBone *B, int nb, const int *J, const double *W, const SuitAsk *hs, const SuitBody *sb, BdGlb *g, int armored, const char *gear) {
    const WrBody *b = wr_body(h, B, nb, J, W); Mech K; memset(&K, 0, sizeof K); K.m = BD_NEW(HmMesh, 1); snprintf(K.m->name, sizeof K.m->name, "armor");
    enum { DARK = SUIT_N, LENS, FLAME, NMAT };
    static const struct { int part; double off; } PL[AR_N] = {{SUIT_TORSO, .017}, {SUIT_TORSO, .010}, {SUIT_TORSO, .012}, {SUIT_ARMS, .024}, {SUIT_ARMS, .011}, {SUIT_FOREARMS, .015}, {SUIT_LEGS, .013}, {SUIT_LEGS, .021}, {SUIT_SHINS, .016}, {SUIT_FEET, .016}};
    for (int k = 0; armored && k < AR_N; k++) ar_plate(&K, b, k, PL[k].off, PL[k].part);
    if (armored) ar_helmet(&K, h->base, h->p, B, nb, sb->chin, sb->eye[0], SUIT_TORSO, SUIT_HEAD, DARK, LENS);
    ar_gear(&K, gear, h->base, h->p, B, nb, SUIT_TORSO, DARK, LENS, FLAME, SUIT_HEAD);
    if (armored && hs->chest) { int bone = -1; for (int i = 0; i < nb; i++) if (!strcmp(B[i].name, "chest")) bone = i; const double y = b->neck.y - .135 * wr_scale(b); double z = -9; for (int v = 0; v < 13380 && v < h->base->n; v++) if (fabs(h->p[v].x) < .03 && fabs(h->p[v].y - y) < .02) z = fmax(z, h->p[v].z);
        if (bone >= 0 && z > -9) { K.bone = bone; const BdV c = bv(0, y, z + .016), fw = bv(0, 0, 1); mch_rod(&K, bv_mad(c, fw, -.012), bv_mad(c, fw, .006), .036, .033, DARK); mch_ring(&K, bv_mad(c, fw, .007), fw, .027, .0045, SUIT_HEAD); mch_rod(&K, bv_mad(c, fw, .002), bv_mad(c, fw, .009), .020, .017, LENS); } }
    if (!K.m->nt) return NULL;
    int at[NMAT], first = -1; for (int z = 0; z < NMAT; z++) at[z] = -1; for (int t = 0; t < K.m->nt; t++) at[K.m->mat[t]] = 0;
    for (int z = 0, n = 0; z < NMAT; z++) if (!at[z]) {
        static const char *const NM[NMAT] = {"armor_head", "armor_torso", "armor_arms", "armor_forearms", "armor_hands", "armor_legs", "armor_shins", "armor_feet", "armor_dark", "armor_lens", "armor_flame"};
        const int mi = hp_mat(g, NM[z], z == DARK ? .40 : .24, -1, -1, -1, 0); if (first < 0) first = mi; at[z] = n++; BdJ *mo = bj_get(g->root, "materials")->v[mi], *pbr = bj_get(mo, "pbrMetallicRoughness"); static const double DK[3] = {.13, .13, .15}, FL[3] = {1, .55, .10}; const double *src = z == DARK ? DK : z == LENS ? hs->gc : z == FLAME ? FL : hs->mc[z]; double C[4] = {0, 0, 0, 1}; for (int e = 0; e < 3; e++) C[e] = pow(src[e], 2.2); bj_set(pbr, "baseColorFactor", bj_darr(C, 4)); bj_set(pbr, "metallicFactor", bj_num(z == LENS || z == FLAME ? .2 : 1)); if (z == LENS || z == FLAME) bj_set(mo, "emissiveFactor", bj_darr(C, 3));
    }
    for (int t = 0; t < K.m->nt; t++) K.m->mat[t] = at[K.m->mat[t]]; K.m->matbase = first; return K.m;
}
