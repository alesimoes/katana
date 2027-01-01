/* ---------- body/human_suit.c: o que cobre a propria pele: partes de metal, armadura lisa e traje justo, com cor por parte, capacete e brilho ----------
 * "metal" diz quais partes; "metal_color" e "suit" aceitam "red; head gold; arms black" (sem parte = tudo); "glow" acende olhos e peito (docs/body/models.md). */
enum { SUIT_HEAD, SUIT_TORSO, SUIT_ARMS, SUIT_FOREARMS, SUIT_HANDS, SUIT_LEGS, SUIT_SHINS, SUIT_FEET, SUIT_N };
typedef struct { int metal[SUIT_N][2], paint[SUIT_N][2], helmet, any; double mc[SUIT_N][3], pc[SUIT_N][3]; int eyes, chest; double gc[3]; } SuitAsk;      /* [lado]: 0 esquerdo, 1 direito */
static const struct { const char *w; unsigned mask; } SUIT_PART[] = {{"head|cabeca|face|rosto|helmet|capacete|mask|mascara", 1u << SUIT_HEAD}, {"torso|chest|peito|body|tronco", 1u << SUIT_TORSO}, {"forearm*|antebraco*", 1u << SUIT_FOREARMS}, {"arm|arms|braco*", 1u << SUIT_ARMS | 1u << SUIT_FOREARMS}, {"hand|hands|mao|maos|glove*|luva*", 1u << SUIT_HANDS}, {"shin*|canela*", 1u << SUIT_SHINS}, {"leg|legs|perna*", 1u << SUIT_LEGS | 1u << SUIT_SHINS}, {"foot|feet|pe|pes|boot*|bota*", 1u << SUIT_FEET}};
/* cor dita num trecho: nome ou #rrggbb */
static int suit_color(const char *t, double *c) {
    static const struct { const char *w, *hex; } C[] = {{"gold|golden|dourad*|ouro", "#d9a833"}, {"silver|prata|pratead*", "#c9ccd0"}, {"steel|aco|metal", "#8d939b"}, {"black|preto|preta", "#17181b"}, {"white|branco|branca", "#e4e5e8"}, {"crimson|carmesim|dark red|vinho", "#6e0f16"}, {"red|vermelh*", "#a6131c"}, {"dark blue|navy|azul escur*|marinho", "#16224f"}, {"light blue|cyan|ciano|azul clar*", "#6fd6f2"}, {"blue|azul", "#1746b5"}, {"green|verde", "#1f7a3a"}, {"yellow|amarel*", "#e8c21c"}, {"orange|laranja", "#d9691b"}, {"purple|violet|roxo|roxa", "#5a2a8c"}, {"pink|rosa", "#d85a95"}, {"bronze|copper|cobre", "#a6713f"}, {"gray|grey|cinza", "#5c6066"}, {"brown|marrom", "#4a2f1e"}};
    const char *h = strchr(t, '#'); if (h && strlen(h) >= 7) { char x[8]; snprintf(x, sizeof x, "%.7s", h); hu_hex(x, c); return 1; }
    for (size_t i = 0; i < sizeof C / sizeof *C; i++) if (hw_says(t, C[i].w)) { hu_hex(C[i].hex, c); return 1; }
    return 0;
}
/* "red; head gold, right arm black": cada trecho vale nas partes que diz, ou em tudo. def: a cor de quem so diz a parte */
static unsigned suit_spec(const char *v, int on[SUIT_N][2], double col[SUIT_N][3], const double *def, int colored_only) {
    unsigned all = 0; for (const char *p = v; *p; ) {
        const size_t n = strcspn(p, ",;"); char t[64]; snprintf(t, sizeof t, "%.*s", (int)(n < 63 ? n : 63), p); p += n; if (*p) p++;
        unsigned mask = 0; for (size_t i = 0; i < sizeof SUIT_PART / sizeof *SUIT_PART; i++) if (hw_says(t, SUIT_PART[i].w)) mask |= SUIT_PART[i].mask;
        const int left = hw_says(t, "left|esquerd*") != 0, right = hw_says(t, "right|direit*") != 0; double c[3]; const int has = suit_color(t, c); if (!mask && (has || hw_says(t, "all|whole|full|tudo|inteiro|corpo"))) mask = (1u << SUIT_N) - 1; if (!mask) continue; all |= mask;
        for (int k = 0; k < SUIT_N; k++) if (mask >> k & 1) { if (has) memcpy(col[k], c, sizeof c); else if (!colored_only && !on[k][0] && !on[k][1]) memcpy(col[k], def, sizeof c); if (!colored_only) { on[k][0] |= !right || left; on[k][1] |= !left || right; } }
    }
    return all;
}
static void suit_read(const HwAsk *q, SuitAsk *a) {
    memset(a, 0, sizeof *a); static const double STEEL[3] = {.56, .58, .61}, CLOTH[3] = {.10, .11, .14}; for (int k = 0; k < SUIT_N; k++) { memcpy(a->mc[k], STEEL, sizeof STEEL); memcpy(a->pc[k], CLOTH, sizeof CLOTH); }
    const char *m = hw_get(q, "metal"); a->helmet = strstr(m, "helmet") != NULL;
    if (strstr(m, "all")) for (int k = 0; k < SUIT_N; k++) a->metal[k][0] = a->metal[k][1] = 1;
    if (strstr(m, "left_arm")) a->metal[SUIT_ARMS][0] = a->metal[SUIT_FOREARMS][0] = a->metal[SUIT_HANDS][0] = 1;
    if (strstr(m, "right_arm")) a->metal[SUIT_ARMS][1] = a->metal[SUIT_FOREARMS][1] = a->metal[SUIT_HANDS][1] = 1;
    if (strstr(m, "left_leg")) a->metal[SUIT_LEGS][0] = a->metal[SUIT_SHINS][0] = a->metal[SUIT_FEET][0] = 1;
    if (strstr(m, "right_leg")) a->metal[SUIT_LEGS][1] = a->metal[SUIT_SHINS][1] = a->metal[SUIT_FEET][1] = 1;
    if (strstr(m, "torso")) a->metal[SUIT_TORSO][0] = a->metal[SUIT_TORSO][1] = 1;
    if (strstr(m, "head") || a->helmet) a->metal[SUIT_HEAD][0] = a->metal[SUIT_HEAD][1] = 1;
    suit_spec(hw_get(q, "metal_color"), a->metal, a->mc, STEEL, 1);      /* a cor nao acrescenta partes */
    suit_spec(hw_get(q, "suit"), a->paint, a->pc, CLOTH, 0);
    const char *g = hw_get(q, "glow"); a->eyes = hw_says(g, "eye*|olho*") != 0; a->chest = hw_says(g, "chest|peito|core|reactor|reator|nucleo") != 0; if (!suit_color(g, a->gc)) { a->gc[0] = .55; a->gc[1] = .92; a->gc[2] = 1; }
    for (int k = 0; k < SUIT_N; k++) for (int s = 0; s < 2; s++) a->any |= a->metal[k][s] || a->paint[k][s]; a->any |= a->eyes || a->chest;
}
/* capacete e bota: a pele alisada (nariz, orelha, boca e dedos somem) e um pouco maior. w: quanto cada vertice entra */
static void suit_smooth(const HbObj *o, BdV *p, const double *w, double out) {
    const int n = o->n; BdV *s = BD_NEW(BdV, n); int *c = BD_NEW(int, n);
    for (int it = 0; it < 70; it++) { memset(s, 0, sizeof(BdV) * (size_t)n); memset(c, 0, sizeof(int) * (size_t)n); for (int f = 0; f < o->nf; f++) if (o->on[f]) { const int *v = o->f + 4 * f, k = v[3] >= 0 ? 4 : 3; for (int e = 0; e < k; e++) { const int a = v[e], b = v[(e + 1) % k]; s[a] = bv_add(s[a], p[b]); c[a]++; s[b] = bv_add(s[b], p[a]); c[b]++; } }
        for (int i = 0; i < n; i++) if (c[i] && w[i] > 0) p[i] = bv_lerp(p[i], bv_mul(s[i], 1. / c[i]), .6 * w[i]); }
    BdV *nr = hm_normals(o, p); for (int i = 0; i < n; i++) p[i] = bv_mad(p[i], nr[i], out * w[i]); bd_free(nr); bd_free(s); bd_free(c);
}
/* ---- a folha da pele coberta: cor por parte, emendas das chapas com relevo, brilho ---- */
typedef struct { const SuitAsk *a; int half, helmet; double chin, sh, hipy, top; BdV joint[2][6], eye[2]; } SuitBody;      /* joint[lado]: ombro, cotovelo, punho, quadril, joelho, tornozelo */
/* de que parte e o ponto c, com g = peso dos ossos de cada parte dos membros */
static int suit_region(const SuitBody *b, BdV c, const double *g) {
    const double arm = g[SUIT_ARMS] + g[SUIT_FOREARMS] + g[SUIT_HANDS], leg = g[SUIT_LEGS] + g[SUIT_SHINS] + g[SUIT_FEET]; int r = c.y > b->chin ? SUIT_HEAD : SUIT_TORSO;
    if (arm > .5 && fabs(c.x) > b->sh * .9) { r = SUIT_ARMS; if (g[SUIT_FOREARMS] > g[r]) r = SUIT_FOREARMS; if (g[SUIT_HANDS] > g[r]) r = SUIT_HANDS; } else if (leg > .5 && c.y < b->hipy) { r = SUIT_LEGS; if (g[SUIT_SHINS] > g[r]) r = SUIT_SHINS; if (g[SUIT_FEET] > g[r]) r = SUIT_FEET; }
    return r;
}
/* meio rosto: a beira do metal contorna a testa, passa rente ao olho e ao nariz e abre para o queixo, em degraus de chapa. s > 0 e metal (m) */
static double suit_half(const SuitBody *b, BdV c) {
    static const double Y[] = {-.20, -.115, -.082, -.062, -.035, -.012, .025, .055, .20}, X[] = {.046, .046, .020, .031, .022, .009, .004, .014, .002}; const BdV e = bv_mul(bv_add(b->eye[0], b->eye[1]), .5); const double dy = c.y - e.y; int i = 1; while (i < 8 && dy > Y[i]) i++;
    const double x = X[i - 1] + (X[i] - X[i - 1]) * bd_clamp((dy - Y[i - 1]) / (Y[i] - Y[i - 1]), 0, 1); return fmin(c.x - x, c.z - (e.z - .115));
}
static int suit_metal(const SuitBody *b, int r, BdV c) { return b->a->metal[r][c.x < 0] || (b->half && r == SUIT_HEAD && suit_half(b, c) > 0); }
static double suit_line(double d) { return bd_smooth(.0030, .0012, fabs(d)); }
/* a chapa num ponto: seam = fundo de emenda, up = relevo (m), tone = claridade da chapa, dark = junta de borracha e cabo */
typedef struct { double seam, up, tone, dark; } SuitPlate;
static SuitPlate suit_plate(const SuitBody *b, int r, BdV c) {
    SuitPlate P = {0, 0, 1, 0}; const int s = c.x < 0; double v = 0; int part = r * 8 + s;
    if (r == SUIT_TORSO) { const double ax = fabs(c.x), front = c.z > 0, y1 = b->top - .19 + .22 * ax, y2 = b->hipy + .09 + .5 * ax * ax; v = fmax(v, suit_line(c.y - y1)); if (front) v = fmax(v, suit_line(c.y - (b->top - .035 - .20 * ax))); v = fmax(v, suit_line(c.y - y2)); v = fmax(v, suit_line(c.y - (b->hipy + .015 + .45 * ax))); if (c.y < b->top - .16) { v = fmax(v, suit_line(c.x) * (front ? .8 : 1)); if (front && ax < .085 && c.y > b->hipy + .10) for (int i = 1; i < 3; i++) v = fmax(v, suit_line(c.y - (b->hipy + .09 + i * .058))); } part += 100 * ((c.y > y1) + 2 * (c.y > y2)); }
    else if (r == SUIT_HEAD) { const BdV e = bv_mul(bv_add(b->eye[0], b->eye[1]), .5);
        if (b->helmet) { if (c.z > e.z - .055) { const double q = hypot(c.x / .063, (c.y - e.y + .030) / .088); v = fmax(v, suit_line((q - 1) * .072)); if (q < 1) v = fmax(v, suit_line(c.y - (e.y - .062 + .35 * fabs(c.x))) * (fabs(c.x) < .035)); } v = fmax(v, suit_line(c.y - (b->chin + .012))); if (c.y > e.y + .055) v = fmax(v, suit_line(fabs(c.x) - .028)); }
        else { const BdV k = b->eye[s]; const double ring = hypot((c.x - k.x) * .78, c.y - k.y - .002); if (c.z > k.z - .02) { v = fmax(v, suit_line(ring - .019)); if (ring < .019) P.dark = .75; } v = fmax(v, suit_line(c.y - (e.y - .045 - .45 * (fabs(c.x) - .03))) * (c.z > e.z - .09)); v = fmax(v, suit_line(c.y - (e.y + .045)) * (c.z > e.z - .09));
            if (c.y < e.y - .045 - .45 * (fabs(c.x) - .03)) { part += 100; if (c.z > e.z - .09 && c.z < e.z - .04 && fabs(c.y - (e.y - .085)) < .022) { P.dark = 1; P.up = .0011 * sin(c.y * 900); } } } }
    else if (r != SUIT_HANDS && r != SUIT_FEET) {
        const int k = r == SUIT_ARMS ? 0 : r == SUIT_FOREARMS ? 1 : r == SUIT_LEGS ? 3 : 4; const BdV a = b->joint[s][k], z = b->joint[s][k + 1], d = bv_sub(z, a); const double L = bv_len(d), t = bv_dot(bv_sub(c, a), d) / (L * L + 1e-12); const BdV ax = bv_mul(d, 1 / (L + 1e-12)), off = bv_sub(bv_sub(c, a), bv_mul(ax, t * L)), u = bv_norm(bv(-ax.z * 0 + (s ? -1 : 1), 0, 0)), f = bv_norm(bv_cross(ax, u)); const double ang = atan2(bv_dot(off, f), bv_dot(off, u)), rad = bv_len(off);
        static const double AT[4][2] = {{.30, .68}, {.34, .70}, {.28, .66}, {.30, .70}}; const int q = r == SUIT_ARMS ? 0 : r == SUIT_FOREARMS ? 1 : r == SUIT_LEGS ? 2 : 3;
        for (int i = 0; i < 2; i++) { const double dd = (t - AT[q][i]) * L; v = fmax(v, suit_line(dd)); if (fabs(fabs(dd) - .009) < .004) { const double w = ang * rad / .024; const double rv = hypot((w - floor(w) - .5) * .024, fabs(dd) - .009); if (rv < .0028) { P.up = fmax(P.up, .0012 * sqrt(1 - rv * rv / (.0028 * .0028))); P.tone = 1.25; } } part += 100 * (t > AT[q][i]); }
        v = fmax(v, suit_line((fabs(ang) - 2.2) * rad) * (t > AT[q][0] && t < AT[q][1] ? 1 : 0));      /* a tampa de servico, do lado de dentro */
        for (int e = 0; e < 2; e++) { const double dj = fabs(e ? (1 - t) * L : t * L); if (dj < .030) { P.dark = 1; P.up = .0016 * cos(dj * 2 * BD_PI / .0085); v = 0; } else v = fmax(v, suit_line(dj - .032)); }
    }
    else if (r == SUIT_HANDS) { const double w = c.y / .021 + c.z / .05; if (fabs(w - floor(w) - .5) < .08) P.dark = .8; }
    if (P.tone <= 1.001) { const double h = bd_hash01((unsigned)part * 2654435761u + 11); P.tone = .80 + .36 * h; }
    P.seam = v; P.up -= v * .0016; return P;
}
static int suit_core(const SuitBody *b, int r, BdV c) { return b->a->chest && r == SUIT_TORSO && c.z > 0 && hypot(c.x, c.y - (b->top - .095)) < .036; }
static int suit_eye(const SuitBody *b, int r, BdV c) { if (!b->a->eyes || !b->helmet || r != SUIT_HEAD) return 0; const BdV e = b->eye[c.x < 0]; const double x = fabs(c.x) - fabs(e.x), y = c.y - e.y - .002 - .20 * x; return c.z > e.z - .012 && pow(x / .017, 2) + pow(y / .0062, 2) < 1; }
typedef struct { int color, orm, normal, glow; } SuitTex;
static SuitTex suit_paint(BdGlb *gl, const HbObj *o, const BdV *p, const char *ks, const float *grp, const SuitBody *b, const HbImg *skin, int S) {
    const size_t N = (size_t)S * (size_t)S; unsigned char *col = BD_NEW(unsigned char, 4 * N), *orm = BD_NEW(unsigned char, 4 * N), *nrm = BD_NEW(unsigned char, 4 * N), *glw = BD_NEW(unsigned char, 4 * N); float *H = BD_NEW(float, N); char *in = BD_NEW(char, N);
    for (int f = 0; f < o->nf; f++) if (ks[f]) for (int half = 0; half < 2; half++) {
        const int e[3] = {0, 1 + half, 2 + half}; int v[3], ok = 1; for (int k = 0; k < 3; k++) { v[k] = o->f[4 * f + e[k]]; ok &= v[k] >= 0; } if (!ok) continue; double x[3], y[3], tu[3], tv[3]; for (int k = 0; k < 3; k++) { const double *t = o->uv + 2 * o->fu[4 * f + e[k]]; tu[k] = t[0]; tv[k] = t[1]; x[k] = t[0] * S - .5; y[k] = (1 - t[1]) * S - .5; }
        const double A = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]); if (fabs(A) < 1e-9) continue; const double m = 2.5 * (fabs(x[1] - x[0]) + fabs(x[2] - x[0]) + fabs(y[1] - y[0]) + fabs(y[2] - y[0])) / fabs(A);
        const int x0 = (int)floor(fmin(x[0], fmin(x[1], x[2]))) - 2, x1 = (int)ceil(fmax(x[0], fmax(x[1], x[2]))) + 2, y0 = (int)floor(fmin(y[0], fmin(y[1], y[2]))) - 2, y1 = (int)ceil(fmax(y[0], fmax(y[1], y[2]))) + 2;
        for (int Y = y0 < 0 ? 0 : y0; Y <= y1 && Y < S; Y++) for (int X = x0 < 0 ? 0 : x0; X <= x1 && X < S; X++) {
            const double w1 = ((X - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (Y - y[0])) / A, w2 = ((x[1] - x[0]) * (Y - y[0]) - (X - x[0]) * (y[1] - y[0])) / A, w0 = 1 - w1 - w2; const int inside = w0 >= -1e-9 && w1 >= -1e-9 && w2 >= -1e-9; const size_t z = (size_t)Y * (size_t)S + (size_t)X; if (!inside && (w0 < -m || w1 < -m || w2 < -m || in[z])) continue;
            const BdV c = bv_add(bv_mul(p[v[0]], w0), bv_add(bv_mul(p[v[1]], w1), bv_mul(p[v[2]], w2))); double g[SUIT_N]; for (int k = 0; k < SUIT_N; k++) g[k] = w0 * grp[v[0] * SUIT_N + k] + w1 * grp[v[1] * SUIT_N + k] + w2 * grp[v[2] * SUIT_N + k];
            const int r = suit_region(b, c, g), metal = suit_metal(b, r, c), paint = b->a->paint[r][c.x < 0], eye = suit_eye(b, r, c), core = suit_core(b, r, c), lit = eye || core; const double edge = b->half && r == SUIT_HEAD && !b->a->metal[r][c.x < 0] ? suit_half(b, c) : 1; double q[3], rough, mt, high = 0, ao = 1;
            if (lit) { memcpy(q, b->a->gc, sizeof q); rough = .2; mt = 0; }
            else if (metal) { SuitPlate P = suit_plate(b, r, c); const double *base = b->a->mc[r]; const double ring = b->a->chest && r == SUIT_TORSO && c.z > 0 ? suit_line(hypot(c.x, c.y - (b->top - .095)) - .042) : 0; P.seam = fmax(P.seam, ring);
                if (edge < .0045) { P.tone = .85; P.dark = 0; P.seam = 0; P.up = .0018 * sin(BD_PI * bd_clamp(edge / .0045, 0, 1)); } else if (edge < .0068) { P.seam = 1; P.up = -.0016; } else if (edge < .016) { const double w = c.y / .021, rv = hypot((w - floor(w) - .5) * .021, edge - .0115); if (rv < .0027) { P.up = .0013 * sqrt(1 - rv * rv / (.0027 * .0027)); P.tone = 1.3; P.dark = 0; } }
                const double brush = .07 * hp_noise(bv(c.x * 7, c.y, c.z * 7), 170) + .05 * hp_noise(c, 30) + (hp_noise(c, 340) > .55 ? .10 : 0);
                for (int k = 0; k < 3; k++) q[k] = (base[k] * P.tone * (1 - P.dark) + .10 * P.dark) * (1 + brush) * (1 - .70 * P.seam);
                rough = bd_clamp(.27 + .30 * P.dark + .25 * P.seam + .10 * hp_noise(c, 55), .12, .8); mt = .95 - .55 * P.dark; high = P.up; ao = 1 - .5 * P.seam - .25 * P.dark; }
            else if (paint) { const double grain = 1 + .05 * hp_noise(c, 240) + .03 * hp_noise(c, 28); for (int k = 0; k < 3; k++) q[k] = b->a->pc[r][k] * grain; rough = .66; mt = .05; }
            else { const double u = w0 * tu[0] + w1 * tu[1] + w2 * tu[2], vv = w0 * tv[0] + w1 * tv[1] + w2 * tv[2]; const size_t i = (size_t)bd_clamp((1 - vv) * skin->h, 0, skin->h - 1) * (size_t)skin->w + (size_t)bd_clamp(u * skin->w, 0, skin->w - 1); const double near = edge > -.007 && edge <= 0 ? 1 + edge / .007 : 0; for (int k = 0; k < 3; k++) q[k] = skin->px[4 * i + (size_t)k] / 255.0 * (1 - near * (k ? .45 : .22)); rough = .80; mt = 0; high = near * .0007; }
            for (int k = 0; k < 3; k++) { col[4 * z + (size_t)k] = (unsigned char)lround(255 * bd_clamp(q[k], 0, 1)); glw[4 * z + (size_t)k] = lit ? col[4 * z + (size_t)k] : 0; }
            orm[4 * z] = (unsigned char)lround(255 * bd_clamp(ao, 0, 1)); orm[4 * z + 1] = (unsigned char)lround(255 * rough); orm[4 * z + 2] = (unsigned char)lround(255 * mt); H[z] = (float)high; col[4 * z + 3] = orm[4 * z + 3] = glw[4 * z + 3] = 255; in[z] = (char)inside;
        }
    }
    for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) { const size_t z = (size_t)y * (size_t)S + (size_t)x; const double c0 = H[z], l = x ? H[z - 1] : c0, r = x + 1 < S ? H[z + 1] : c0, u = y ? H[z - (size_t)S] : c0, d = y + 1 < S ? H[z + (size_t)S] : c0; const BdV n = bv_norm(bv(bd_clamp(-(r - l) * .5 / .0009, -1.5, 1.5), bd_clamp((d - u) * .5 / .0009, -1.5, 1.5), 1)); nrm[4 * z] = (unsigned char)lround(n.x * 127.5 + 127.5); nrm[4 * z + 1] = (unsigned char)lround(n.y * 127.5 + 127.5); nrm[4 * z + 2] = (unsigned char)lround(n.z * 127.5 + 127.5); nrm[4 * z + 3] = 255; }
    SuitTex t = {0, 0, 0, -1}; HbImg im; memset(&im, 0, sizeof im); im.w = im.h = S; im.px = col; t.color = hm_png(gl, &im, "suit_color"); im.px = orm; t.orm = hm_png(gl, &im, "suit_orm"); im.px = nrm; t.normal = hm_png(gl, &im, "suit_normal"); if (b->a->eyes || b->a->chest) { im.px = glw; t.glow = hm_png(gl, &im, "suit_glow"); }
    bd_free(col); bd_free(orm); bd_free(nrm); bd_free(glw); bd_free(H); bd_free(in); return t;
}
