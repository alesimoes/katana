/* ---------- body/rig_bust.c: a peca da cabeca e um busto (cabeca, cabelo, pescoco, trapezio, ombros e colo) cuja base fica por dentro da roupa (docs/body/models.md) ----------
 * rf_bare separa a pele do cabelo; rf_tuck poe para dentro da roupa do corpo o que ficou para fora dela; rf_bust_weights faz o busto andar com a roupa. */
/* altura do queixo abaixo do topo: descendo pelo meio do rosto, onde a frente recua para o pescoco. 0: nao achou */
static double rf_chin(const RfMesh *M, double s, BdV t, double cx, double top, double H) {
    enum { N = 35 }; const double a = .06 * H, d = .004 * H; double f[N], m = -1e9; for (int i = 0; i < N; i++) f[i] = -1e9;
    for (int v = 0; v < M->nv; v++) { const BdV p = bv_add(bv_mul(M->p[v], s), t); const int k = (int)floor((top - p.y - a) / d); if (k >= 0 && k < N && fabs(p.x - cx) < .012 * H) f[k] = fmax(f[k], p.z); }
    for (int i = 3; i < 16; i++) m = fmax(m, f[i]); for (int i = 9; i < N; i++) if (f[i] > -1e8 && f[i] < m - .03 * H) return a + i * d; return 0;
}
/* a pele da peca da cabeca (1) contra o cabelo (0). As duas cores saem da propria peca: o meio do rosto e o alto da cabeca; careca: tudo e pele.
 * Cada ponto escolhe a mais provavel e a malha alisa a escolha, para sombra e mecha fina nao virarem ilha */
typedef float RfTone[3];
typedef struct { RfTone *f; double skin[3], hair[3]; int two; float *in; } RfTones;      /* in: o ponto mais claro de dentro de cada triangulo */      /* a cor de cada ponto, a do rosto e a do cabelo; two: as duas se separam */
/* a forma separa o que a cor nao separa (cabelo louro e pele, ponta do ombro e tranca): abaixo da base do busto so ha tranca, e dali o tubo dela e
 * seguido fatia a fatia ate o queixo. Dentro do tubo e cabelo, fora dele e pele. Lado sem tranca, ou com cabelo solto e largo, fica com a cor */
static void rf_tube(const BdV *P, int nu, BdV c, double chin, double base, double H, char *is) {
    for (int sd = -1; sd < 2; sd += 2) {
        double a[3] = {1e9, 0, 1e9}, b[3] = {-1e9, 0, -1e9}; int n = 0;
#define RF_BOX(u) { n++; a[0] = fmin(a[0], P[u].x); b[0] = fmax(b[0], P[u].x); a[2] = fmin(a[2], P[u].z); b[2] = fmax(b[2], P[u].z); }
        for (int u = 0; u < nu; u++) if ((P[u].x - c.x) * sd > .03 * H && P[u].y < base && P[u].y > base - .015 * H) RF_BOX(u)
        if (n < 15 || b[0] - a[0] > .06 * H || b[2] - a[2] > .06 * H) continue;
        double cx = (a[0] + b[0]) / 2, cz = (a[2] + b[2]) / 2, ex0 = (b[0] - a[0]) / 2, ez0 = (b[2] - a[2]) / 2, ez = ez0, vx = 0, vz = 0; const double dy = .005 * H, lim = .01 * H; char *in = BD_NEW(char, nu);
        for (double h = base; h < chin; h += dy) {
            n = 0; a[0] = a[2] = 1e9; b[0] = b[2] = -1e9;
            for (int u = 0; u < nu; u++) if (P[u].y >= h && P[u].y < h + dy && (P[u].x - c.x) * sd > .03 * H && fabs(P[u].x - cx - vx) < 1.15 * ex0 + .003 * H && fabs(P[u].z - cz - vz) < 1.15 * ez + .004 * H) { in[u] = 1; RF_BOX(u) }
            if (n < 6) continue; const double dx = bd_clamp((a[0] + b[0]) / 2 - cx, -lim, lim), dz = bd_clamp((a[2] + b[2]) / 2 - cz, -lim, lim); vx = .5 * (vx + dx); vz = .5 * (vz + dz); cx += dx; cz += dz; ez = bd_clamp((b[2] - a[2]) / 2, ez0, fmax(2 * ez0, .015 * H));
        }
#undef RF_BOX
        for (int u = 0; u < nu; u++) if ((P[u].x - c.x) * sd > 0 && P[u].y < chin && P[u].y >= base) is[u] = !in[u]; bd_free(in);
    }
}
static char *rf_bare(const RfMesh *M, const char *tmp, double s, BdV t, BdV c, double top, double H, int dressed, RfTones *tones) {      /* dressed: a peca e o corpo vestido, onde so interessa a pele ligada ao pescoco */
    float *in = BD_NEW(float, M->nt); for (int i = 0; i < M->nt; i++) in[i] = -9;
    RfTone *f = BD_NEW(RfTone, M->nv); char *o = BD_NEW(char, M->nv);
    for (int q = 0; q < M->np; q++) {      /* de cada ponto: verde e azul sobre o vermelho, e a claridade */
        const int f0 = M->part[q].first; const BdJ *at = bj_get(M->part[q].prim, "attributes"); RgbaImg im; int nu = 0; if (!bj_get(at, "TEXCOORD_0") || !rf_texture(M->g, M->part[q].prim, tmp, &im)) continue;
        double *uv = bd_acc_read(M->g, bj_i(at, "TEXCOORD_0", -1), 2, &nu);
        for (int v = 0; v < nu && v < M->part[q].count; v++) {
            const int x = (int)(bd_clamp(uv[2 * v], 0, .9999) * im.w), y = (int)(bd_clamp(uv[2 * v + 1], 0, .9999) * im.h); const uint8_t *k = im.rgba + 4 * ((size_t)y * im.w + x); const double r = k[0] + 4;
            f[f0 + v][0] = (float)((k[1] + 4) / r); f[f0 + v][1] = (float)((k[2] + 4) / r); f[f0 + v][2] = (float)log((.3 * k[0] + .6 * k[1] + .1 * k[2] + 4) / 255);
        }
        for (int i = 0; i < M->nt; i++) {
            const int *a = M->tri + 3 * i; if (a[0] < f0 || a[0] >= f0 + M->part[q].count || a[0] - f0 >= nu || a[1] - f0 >= nu || a[2] - f0 >= nu) continue;
            for (int e = 0; e < 10; e++) { const int A = e % 4, B_ = e / 4 * 2 % 5; const double wa = (A + .5) / 5, wb = (1 - wa) * (B_ + .5) / 5, wc = 1 - wa - wb; double w[2]; for (int z = 0; z < 2; z++) w[z] = bd_clamp(uv[2 * (a[0] - f0) + z] * wa + uv[2 * (a[1] - f0) + z] * wb + uv[2 * (a[2] - f0) + z] * wc, 0, .9999); const uint8_t *k = im.rgba + 4 * ((size_t)(int)(w[1] * im.h) * im.w + (int)(w[0] * im.w)); in[i] = fmaxf(in[i], (float)log((.3 * k[0] + .6 * k[1] + .1 * k[2] + 4) / 255)); }
        }
        bd_free(uv); free(im.rgba);
    }
    static const double lo[3] = {.035, .045, .35}; double m[2][3] = {{0}}, d[2][3] = {{0}}; int n[2] = {0, 0}; char *ref = BD_NEW(char, M->nv);      /* 1: amostra de cabelo; 2: de pele */
    for (int v = 0; v < M->nv; v++) {
        const BdV p = bv_add(bv_mul(M->p[v], s), t); if (p.y > top - .012 * H) ref[v] = 1; else if (fabs(p.x - c.x) < .025 * H && p.y > top - .105 * H && p.y < top - .06 * H && p.z > c.z + .02 * H) ref[v] = 2; else continue;
        const int k = ref[v] - 1; n[k]++; for (int e = 0; e < 3; e++) m[k][e] += f[v][e];
    }
    memset(tones, 0, sizeof *tones); tones->f = f; tones->in = in; if (n[0] < 20 || n[1] < 20) { memset(o, !dressed, (size_t)M->nv); bd_free(ref); return o; }
    for (int k = 0; k < 2; k++) for (int e = 0; e < 3; e++) m[k][e] /= n[k]; memcpy(tones->skin, m[1], sizeof m[1]); memcpy(tones->hair, m[0], sizeof m[0]);
    for (int v = 0; v < M->nv; v++) if (ref[v]) for (int e = 0; e < 3; e++) d[ref[v] - 1][e] += pow(f[v][e] - m[ref[v] - 1][e], 2) / n[ref[v] - 1];
    double apart = 0; for (int e = 0; e < 3; e++) { for (int k = 0; k < 2; k++) d[k][e] += lo[e] * lo[e]; apart += pow(m[0][e] - m[1][e], 2) / (d[0][e] + d[1][e]); }
    if (apart < .12 && !dressed) { memset(o, 1, (size_t)M->nv); bd_free(ref); return o; }
    tones->two = apart >= .5;
    /* as costas de uma tranca, na sombra, tem cor de pele: atras da frente dela (um tubo) ha cabelo. ahead: o que esta logo a frente de cada ponto */
    enum { GX = 128, GY = 128 }; const double gc = .005 * H; int *gh = BD_NEW(int, GX * GY), *gn = BD_NEW(int, M->nv); for (int i = 0; i < GX * GY; i++) gh[i] = -1;
#define RF_COL(w, P_) ((int)floor(((P_).x - c.x) / gc) + GX / 2)
#define RF_ROW(P_) ((int)floor((top - .1 * H - (P_).y) / gc))
    if (!dressed) for (int v = 0; v < M->nv; v++) { gn[v] = -1; if (M->n[v].z < .15) continue; const BdV p = bv_add(bv_mul(M->p[v], s), t); const int x = RF_COL(0, p), y = RF_ROW(p); if (x < 0 || y < 0 || x >= GX || y >= GY) continue; gn[v] = gh[y * GX + x]; gh[y * GX + x] = v; }
    BdV *up = BD_NEW(BdV, M->nv); int nu = 0, *weld = rf_weld(M->p, M->nv, 1e-6, up, &nu), *deg = BD_NEW(int, nu); float *a = BD_NEW(float, nu), *b = BD_NEW(float, nu), *own = BD_NEW(float, nu); int *cnt = BD_NEW(int, nu);
#define RF_LIKE(v, l) double l[2] = {0, 0}; for (int k = 0; k < 2; k++) for (int e = 0; e < 3; e++) l[k] += pow(f[v][e] - m[k][e], 2) / d[k][e] + log(d[k][e]);
    for (int v = 0; v < M->nv; v++) { RF_LIKE(v, l) double w = bd_clamp((l[0] - l[1]) / 4, -1, 1); const BdV p = bv_add(bv_mul(M->p[v], s), t);
        if (dressed) {      /* roupa nao e pele nem cabelo: aqui vale a semelhanca com o rosto, e no claro a pele perde a cor */
            const double dark = f[v][2] - m[1][2], off = fmax(fabs(f[v][0] - m[1][0]) / .10, fabs(f[v][1] - m[1][1]) / .12); w = off < (dark > -.05 ? 2.6 : 1) && f[v][0] < 1 && dark > -.5 && dark < .6 ? 1 : -1;
        }
        if (!dressed && p.y < top - .14 * H && fabs(p.x - c.x) > .034 * H && p.z > c.z + .008 * H && M->n[v].z < -.15) {
            double sum = 0; int n_ = 0; const int x = RF_COL(0, p), y = RF_ROW(p); for (int Y = y - 1; Y <= y + 1; Y++) for (int X = x - 1; X <= x + 1; X++) if (X >= 0 && Y >= 0 && X < GX && Y < GY) for (int q = gh[Y * GX + X]; q >= 0; q = gn[q]) { const double z = M->p[q].z * s + t.z - p.z; if (z <= .002 * H || z > .05 * H) continue; RF_LIKE(q, h) sum += bd_clamp((h[0] - h[1]) / 4, -1, 1); n_++; }
            if (n_ && sum < 0) w = -1;
        }
        if (!dressed && m[0][1] < .85 && f[v][0] > .9 && f[v][1] > .85 && p.z < c.z && p.y < top - .09 * H && fabs(p.x - c.x) < .04 * H) w = 1;      /* nuca branca: o fundo do desenho vazou onde ele nao mostra */
        own[weld[v]] += (float)w; cnt[weld[v]]++; }
#undef RF_LIKE
#undef RF_COL
#undef RF_ROW
    bd_free(gh); bd_free(gn); const float keep = dressed ? .4f : .12f; for (int u = 0; u < nu; u++) a[u] = own[u] /= (float)cnt[u];
    for (int it = 0; it < (dressed ? 6 : 30); it++) {
        memset(b, 0, sizeof(float) * (size_t)nu); memset(deg, 0, sizeof(int) * (size_t)nu);
        for (int i = 0; i < M->nt; i++) for (int e = 0; e < 3; e++) { const int x = weld[M->tri[3 * i + e]], y = weld[M->tri[3 * i + (e + 1) % 3]]; b[x] += a[y]; b[y] += a[x]; deg[x]++; deg[y]++; }
        for (int u = 0; u < nu; u++) if (deg[u]) a[u] = keep * own[u] + (1 - keep) * b[u] / (float)deg[u];
    }
    /* a cor erra na sombra, a forma decide: o busto e a pele ligada ao meio do pescoco e nada desce abaixo da base dele; cabelo e o que se liga ao alto da
     * cabeca. Ilha de pele vira cabelo; ilha de cabelo acima da base vira pele */
    char *is = BD_NEW(char, nu), *hit = BD_NEW(char, nu); BdV *P = BD_NEW(BdV, nu); double low[256], base = -1e9; int nl = 0; for (int u = 0; u < nu; u++) { P[u] = bv_add(bv_mul(up[u], s), t); is[u] = a[u] > 0; }
    const double chin = top - .128 * H;
    for (int z = 0; z < 2 - dressed; z++) {      /* 0: pele a partir do pescoco; 1: cabelo a partir do alto */
        memset(hit, 0, (size_t)nu); int any = 0; for (int u = 0; u < nu; u++) if (is[u] == !z && (z ? P[u].y > top - .08 * H : P[u].y < chin && P[u].y > chin - .035 * H && fabs(P[u].x - c.x) < .025 * H)) any = hit[u] = 1;
        for (int go = any; go;) { go = 0; for (int i = 0; i < M->nt; i++) for (int e = 0; e < 3; e++) { const int x = weld[M->tri[3 * i + e]], y = weld[M->tri[3 * i + (e + 1) % 3]]; if (hit[x] != hit[y] && is[x] == is[y] && (z || (P[x].y < chin + .01 * H && P[y].y < chin + .01 * H))) hit[x] = hit[y] = 1, go = 1; } }
        if (!any) break;
        if (!z) { for (int i = 0; i < 256; i++) low[i] = 1e9; for (int u = 0; u < nu; u++) if (hit[u] && fabs(P[u].x - c.x) < .03 * H) { nl++; int k = 0; for (int i = 1; i < 256; i++) if (low[i] > low[k]) k = i; if (P[u].y < low[k]) low[k] = P[u].y; } for (int i = 0; i < 12 && i < nl; i++) { int k = 0; for (int q = 1; q < 256; q++) if (low[q] < low[k]) k = q; base = low[k]; low[k] = 1e9; } base -= .012 * H; }
        for (int u = 0; u < nu; u++) if (P[u].y < chin) { if (!z) { if (!hit[u] || (!dressed && P[u].y < base)) is[u] = 0; } else if (!hit[u] && P[u].y >= base) is[u] = 1; }
    }
    if (!dressed && base > -1e8) {
        rf_tube(P, nu, c, chin, base, H, is);
        /* a ponta do ombro que encosta na tranca entra no tubo dela: ali quem separa e quanto o azul fica abaixo do verde (o fio e dourado, a pele e rosada), medido na propria tranca solta e no rosto */
        double gold = 0; int ngold = 0; for (int u = 0; u < nu; u++) a[u] = 0; for (int v = 0; v < M->nv; v++) { const int u = weld[v]; const float y = f[v][0] - f[v][1]; a[u] += y / (float)cnt[u]; if (P[u].y < base && !is[u]) { gold += y; ngold++; } }
        const double pink = m[1][0] - m[1][1]; if (ngold > 200 && (gold /= ngold) - pink > .05) {
            for (int it = 0; it < 3; it++) { memset(b, 0, sizeof(float) * (size_t)nu); memset(deg, 0, sizeof(int) * (size_t)nu); for (int i = 0; i < M->nt; i++) for (int e = 0; e < 3; e++) { const int x = weld[M->tri[3 * i + e]], y = weld[M->tri[3 * i + (e + 1) % 3]]; b[x] += a[y]; b[y] += a[x]; deg[x]++; deg[y]++; } for (int u = 0; u < nu; u++) if (deg[u]) a[u] = .4f * a[u] + .6f * b[u] / (float)deg[u]; }
            for (int u = 0; u < nu; u++) if (!is[u] && P[u].y >= base && P[u].y < chin && fabs(P[u].x - c.x) > .03 * H && a[u] < pink + .65 * (gold - pink)) is[u] = 1;
        }
    }
    for (int v = 0; v < M->nv; v++) o[v] = is[weld[v]]; bd_free(is); bd_free(hit); bd_free(P);
    bd_free(ref); bd_free(up); bd_free(weld); bd_free(deg); bd_free(a); bd_free(b); bd_free(own); bd_free(cnt); return o;
}
/* o que o desenho nao mostra (nuca, costas do busto) sai da rede sem cor de pele. from: para cada triangulo desses, o ponto de pele boa da frente, na mesma
 * altura, que lhe da a cor; -1 nos outros */
static int *rf_nape(const RfMesh *M, const char *skin, const RfTones *tn, double s, BdV t, BdV c, double top, double H) {
    const double chin = top - .128 * H; int *from = BD_NEW(int, M->nt), *good = BD_NEW(int, 3000), ng = 0, all = 0; char *ok = BD_NEW(char, M->nv), *bad = BD_NEW(char, M->nv); for (int i = 0; i < M->nt; i++) from[i] = -1;
    for (int v = 0; v < M->nv; v++) {
        if (skin[v] != 1) continue; const BdV p = bv_add(bv_mul(M->p[v], s), t); const double off = fmax(fabs(tn->f[v][0] - tn->skin[0]) / .10, fabs(tn->f[v][1] - tn->skin[1]) / .13), dark = tn->f[v][2] - tn->skin[2];
        if (p.y < chin && M->n[v].z > .25 && off < .8 && dark > -.35 && dark < .3) { ok[v] = 1; all++; }
        else if ((p.y < chin && p.z < c.z + .02 * H) || (p.y < chin + .05 * H && p.z < c.z - .01 * H && fabs(p.x - c.x) < .045 * H)) bad[v] = off > 1 || dark < -.8 || dark > .35 || M->n[v].z < -.1;
    }
    int back = 0, pale = 0; for (int v = 0; v < M->nv; v++) { const BdV p = bv_add(bv_mul(M->p[v], s), t); if (skin[v] != 1 || M->n[v].z > -.1 || p.z > c.z - .01 * H || fabs(p.x - c.x) > .045 * H || p.y > chin + .05 * H || p.y < chin - .07 * H) continue; back++; pale += tn->f[v][0] > tn->skin[0] + .1 && tn->f[v][1] > tn->skin[1] + .13 && tn->f[v][2] > tn->skin[2] - .4; }
    if (all < 60 || pale < back / 6) { bd_free(ok); bd_free(bad); bd_free(good); return from; }      /* a nuca que saiu com cor fica como esta */
    for (int v = 0, k = 0; v < M->nv && ng < 3000; v++) if (ok[v] && k++ % (all / 3000 + 1) == 0) good[ng++] = v;
    for (int i = 0; i < M->nt; i++) { const int *q = M->tri + 3 * i; if (skin[q[0]] != 1 || skin[q[1]] != 1 || skin[q[2]] != 1 || bad[q[0]] + bad[q[1]] + bad[q[2]] < 1) continue;
        const BdV m = bv_add(bv_mul(bv_mul(bv_add(M->p[q[0]], bv_add(M->p[q[1]], M->p[q[2]])), 1. / 3), s), t); double best = 1e18; for (int k = 0; k < ng; k++) { const BdV g = bv_add(bv_mul(M->p[good[k]], s), t); const double a = g.y - m.y, b = fabs(g.x - c.x) - fabs(m.x - c.x), d = a * a + .5 * b * b; if (d < best) { best = d; from[i] = good[k]; } } }
    bd_free(ok); bd_free(bad); bd_free(good); return from;
}
/* falha no cabelo do alto e de tras da cabeca, onde a rede deixou ver a pele: toma a cor do fio mais perto. So com cabelo bem diferente da pele e falha pequena (careca fica careca) */
static void rf_crown(const RfMesh *M, const RfTones *tn, double s, BdV t, BdV c, double top, double H, int *from) {
#define RF_OFF(v, r) fmax(fabs(tn->f[v][0] - (r)[0]) / .10, fabs(tn->f[v][1] - (r)[1]) / .12)
    const double far_ = fmax(fabs(tn->hair[0] - tn->skin[0]) / .10, fabs(tn->hair[1] - tn->skin[1]) / .12); if (!tn->two || (far_ < 2 && tn->hair[2] - tn->skin[2] > -1)) return;
    char *k = BD_NEW(char, M->nv); int *good = BD_NEW(int, M->nv), *bad = BD_NEW(int, M->nv), ng = 0, nb = 0; const double lim = tn->hair[2] + .35 * (tn->skin[2] - tn->hair[2]), near_ = .011 * H / s;
    for (int v = 0; v < M->nv; v++) { const BdV p = bv_add(bv_mul(M->p[v], s), t); if (p.y < top - .085 * H || p.z > c.z + .04 * H - (top - p.y) * .6) continue; if (tn->f[v][2] > lim) bad[nb++] = v; else good[ng++] = v; }
#undef RF_OFF
    if (ng > 200) {
        for (int i = 0; i < nb; i++) k[bad[i]] = 1;
        for (int i = 0; i < ng; i++) k[good[i]] = 2;
        for (int i = 0; i < M->nt; i++) {      /* a falha cercada de cabelo; no alto, de qualquer tamanho */
            const int *q = M->tri + 3 * i; if (from[i] >= 0 || !k[q[0]] || !k[q[1]] || !k[q[2]] || (tn->in[i] <= lim && k[q[0]] + k[q[1]] + k[q[2]] == 6)) continue;
            const BdV p = M->p[q[0]]; int h = 0, o = 0; double best = 1e18; for (int j = 0; j < nb; j++) o += bv_dist(M->p[bad[j]], p) < near_; for (int j = 0; j < ng; j++) { const double a = bv_dist(M->p[good[j]], p); h += a < near_; if (a < best && tn->f[good[j]][2] < tn->hair[2] + .2) { best = a; from[i] = good[j]; } }
            if (h <= o && !(nb < ng && top - (p.y * s + t.y) < .045 * H && p.z * s + t.z < c.z + .015 * H - (top - p.y * s - t.y) * .3)) from[i] = -1;
        }
    }
    bd_free(bad);
    bd_free(k); bd_free(good);
}
/* esses triangulos numa parte so deles, cada um com a cor do seu ponto (um material sem relevo: a textura ali e um ponto so) */
static void rf_flat(BdGlb *g, BdGlb *src, const RfMesh *M, int q, const int *from, const char *pick, double s, BdV t, int mat, const char *piece, BdJ *prims) {
    const int f = M->part[q].first, n = M->part[q].count; const BdJ *at = bj_get(M->part[q].prim, "attributes"); int nu = 0, nt = 0; double *uv = bj_get(at, "TEXCOORD_0") ? bd_acc_read(src, bj_i(at, "TEXCOORD_0", -1), 2, &nu) : NULL; if (!uv) return;
#define RF_IN(i) (pick[i] && from[i] >= f && from[i] < f + n && M->tri[3 * (i)] >= f && M->tri[3 * (i)] < f + n)
    for (int i = 0; i < M->nt; i++) nt += RF_IN(i); if (!nt) { bd_free(uv); return; } double *P = BD_NEW(double, 9 * nt), *N = BD_NEW(double, 9 * nt), *U = BD_NEW(double, 6 * nt), *ix = BD_NEW(double, 3 * nt); int k = 0;
    for (int i = 0; i < M->nt; i++) { if (!RF_IN(i)) continue; for (int e = 0; e < 3; e++, k++) { const int v = M->tri[3 * i + e]; const BdV p = bv_add(bv_mul(M->p[v], s), t), m = M->n[v]; P[3 * k] = p.x; P[3 * k + 1] = p.y; P[3 * k + 2] = p.z; N[3 * k] = m.x; N[3 * k + 1] = m.y; N[3 * k + 2] = m.z; U[2 * k] = uv[2 * (from[i] - f)]; U[2 * k + 1] = uv[2 * (from[i] - f) + 1]; ix[k] = k; } }
#undef RF_IN
    BdJ *pr = bj_push(prims, bj_new(BJ_OBJ)), *a = bj_new(BJ_OBJ), *x = bj_new(BJ_OBJ); bj_set(a, "POSITION", bj_num(bd_acc_add(g, P, k, "VEC3", 5126, 34962, 1))); bj_set(a, "NORMAL", bj_num(bd_acc_add(g, N, k, "VEC3", 5126, 34962, 0))); bj_set(a, "TEXCOORD_0", bj_num(bd_acc_add(g, U, k, "VEC2", 5126, 34962, 0)));
    bj_set(x, "piece", bj_str(piece)); bj_set(pr, "extras", x); bj_set(pr, "attributes", a); bj_set(pr, "indices", bj_num(bd_acc_add(g, ix, k, "SCALAR", 5125, 34963, 0))); bj_set(pr, "material", bj_num(mat)); bd_free(uv); bd_free(P); bd_free(N); bd_free(U); bd_free(ix);
}
/* gola em pe, mais alta que o corte: o que ali, atras e dos lados, nao tem cor de pele e roupa, e fica (o que sobrar por dentro do pescoco novo nao se ve) */
static int rf_collar(const RfTones *tn, const int *q, BdV m, BdV c, double cut, double H) {
    if (m.y < cut || hypot(m.x - c.x, m.z - c.z) < .05 * H || m.y > cut + .026 * H || (m.z > c.z + .015 * H && fabs(m.x - c.x) < .05 * H)) return 0; int like = 0;
    for (int e = 0; e < 3; e++) { const float *f = tn->f[q[e]]; like += fmax(fabs(f[0] - tn->skin[0]) / .10, fabs(f[1] - tn->skin[1]) / .12) < 1 && f[2] > tn->skin[2] - .5; } return like < 2;
}
/* lasca do cabelo ou do pescoco antigos: o que ficou acima do corte sem se ligar a roupa de baixo sai */
static int rf_loose(const RfMesh *M, char *kb, double cut) {
    BdV *up = BD_NEW(BdV, M->nv); int nu = 0, n = 0, *weld = rf_weld(M->p, M->nv, 1e-6, up, &nu); char *hit = BD_NEW(char, nu); for (int u = 0; u < nu; u++) hit[u] = up[u].y < cut - .002;
    for (int go = 1; go;) { go = 0; for (int i = 0; i < M->nt; i++) { if (!kb[i]) continue; const int a = weld[M->tri[3 * i]], b = weld[M->tri[3 * i + 1]], d = weld[M->tri[3 * i + 2]]; const int h = hit[a] + hit[b] + hit[d]; if (h && h < 3) hit[a] = hit[b] = hit[d] = 1, go = 1; } }
    for (int i = 0; i < M->nt; i++) if (kb[i] && !hit[weld[M->tri[3 * i]]]) kb[i] = 0, n++;
    bd_free(up); bd_free(weld); bd_free(hit); return n;
}
/* o volume do corpo em cubos: de cada cubo, a distancia ate a superficie de fora (positiva por dentro) e se ali passa roupa (o pescoco antigo, que sai, nao conta) */
typedef struct { int n[3]; double h; BdV o, in; float *d; char *cloth, *by; } RfVol;      /* by: a superficie mais perto e roupa; */      /* in: o meio do corpo na base do pescoco */
static size_t rf_vid(const RfVol *w, int x, int y, int z) { return ((size_t)z * w->n[1] + y) * w->n[0] + x; }
static RfVol rf_volume(const RfMesh *B, const char *kb, BdV c, double top, double H) {
    RfVol w; memset(&w, 0, sizeof w); w.h = .002 * H; w.in = bv(c.x, top - .21 * H, c.z); w.o = bv(c.x - .24 * H, top - .36 * H, c.z - .20 * H); w.n[0] = 240; w.n[1] = 190; w.n[2] = 200; const size_t N = (size_t)w.n[0] * w.n[1] * w.n[2];
    enum { AIR = 1, WALL = 2, CLOTH = 4 }; char *k = BD_NEW(char, N);
    for (int i = 0; i < B->nt; i++) {
        const BdV a = B->p[B->tri[3 * i]], b = bv_sub(B->p[B->tri[3 * i + 1]], a), e = bv_sub(B->p[B->tri[3 * i + 2]], a); const double l = fmax(bv_len(b), fmax(bv_len(e), bv_dist(b, e))); const int m = (int)ceil(l / (.45 * w.h)) + 1; if (a.y + l < w.o.y || m > 4000) continue;
        for (int x = 0; x <= m; x++) for (int y = 0; x + y <= m; y++) { const BdV p = bv_mul(bv_sub(bv_mad(bv_mad(a, b, (double)x / m), e, (double)y / m), w.o), 1 / w.h); const int X = (int)floor(p.x), Y = (int)floor(p.y), Z = (int)floor(p.z); if (X < 0 || Y < 0 || Z < 0 || X >= w.n[0] || Y >= w.n[1] || Z >= w.n[2]) continue; k[rf_vid(&w, X, Y, Z)] |= (char)(WALL | (kb[i] ? CLOTH : 0)); }
    }
    /* o ar entra por cima da cabeca e desce em volta; o que ele nao alcanca e dentro */
    const int st[3] = {1, w.n[0], w.n[0] * w.n[1]}; int *q = BD_NEW(int, N); size_t qh = 0, qt = 0; for (int z = 0; z < w.n[2]; z++) for (int x = 0; x < w.n[0]; x++) { const size_t i = rf_vid(&w, x, w.n[1] - 1, z); if (!k[i]) { k[i] = AIR; q[qt++] = (int)i; } }
#define RF_AROUND(i, body) { const int X_ = (int)((i) % (size_t)w.n[0]), Y_ = (int)((i) / (size_t)w.n[0] % (size_t)w.n[1]), Z_ = (int)((i) / (size_t)st[2]); const int P_[3] = {X_, Y_, Z_}; for (int a_ = 0; a_ < 3; a_++) for (int s_ = -1; s_ < 2; s_ += 2) { if (P_[a_] + s_ < 0 || P_[a_] + s_ >= w.n[a_]) continue; const size_t j = (size_t)((long)(i) + s_ * st[a_]); body } }
    while (qh < qt) { const size_t i = (size_t)q[qh++]; RF_AROUND(i, { if (!k[j]) { k[j] = AIR; q[qt++] = (int)j; } }) }
    /* a distancia: cada cubo herda do vizinho o ponto de superficie mais perto */
    int *src = BD_NEW(int, N); for (size_t i = 0; i < N; i++) src[i] = -1; w.d = BD_NEW(float, N); w.cloth = BD_NEW(char, N); w.by = BD_NEW(char, N); qh = qt = 0;
    for (size_t i = 0; i < N; i++) if (k[i] & WALL) { int out = 0; RF_AROUND(i, { out |= k[j] == AIR; }) if (out) { src[i] = (int)i; q[qt++] = (int)i; } }
#define RF_GAP(i, s) (pow((double)((i) % (size_t)w.n[0]) - (double)((s) % (size_t)w.n[0]), 2) + pow((double)((i) / (size_t)w.n[0] % (size_t)w.n[1]) - (double)((s) / (size_t)w.n[0] % (size_t)w.n[1]), 2) + pow((double)((i) / (size_t)st[2]) - (double)((s) / (size_t)st[2]), 2))
    while (qh < qt) { const size_t i = (size_t)q[qh++]; RF_AROUND(i, { if (src[j] < 0) { src[j] = src[i]; q[qt++] = (int)j; } else if (src[j] != src[i] && RF_GAP(j, (size_t)src[i]) < RF_GAP(j, (size_t)src[j])) src[j] = src[i]; }) }
    for (size_t i = 0; i < N; i++) { w.cloth[i] = (k[i] & CLOTH) != 0; if (src[i] < 0) { w.d[i] = 1; continue; } w.by[i] = (k[src[i]] & CLOTH) != 0; w.d[i] = (float)((k[i] == AIR ? -1 : 1) * w.h * sqrt(RF_GAP(i, (size_t)src[i]))); }
#undef RF_GAP
#undef RF_AROUND
    bd_free(k); bd_free(q); bd_free(src); return w;
}
static double rf_depth(const RfVol *w, BdV p) {
    const BdV q = bv_mad(bv_mul(bv_sub(p, w->o), 1 / w->h), bv(1, 1, 1), -.5); const int x = (int)bd_clamp(floor(q.x), 0, w->n[0] - 2), y = (int)bd_clamp(floor(q.y), 0, w->n[1] - 2), z = (int)bd_clamp(floor(q.z), 0, w->n[2] - 2); const double a = bd_clamp(q.x - x, 0, 1), b = bd_clamp(q.y - y, 0, 1), c = bd_clamp(q.z - z, 0, 1); double r = 0;
    for (int e = 0; e < 8; e++) r += (e & 1 ? a : 1 - a) * (e & 2 ? b : 1 - b) * (e & 4 ? c : 1 - c) * w->d[rf_vid(w, x + (e & 1), y + (e >> 1 & 1), z + (e >> 2))]; return r;
}
/* o ponto furou a roupa se ha roupa entre ele e o meio do corpo. O pescoco solto dentro da gola, ou no decote, nao tem nada no caminho e fica onde esta */
static int rf_is_cloth(const RfVol *w, BdV p) {
    const double H = w->h / .002, r = hypot(p.x - w->in.x, p.z - w->in.z); const BdV to = bv(w->in.x, p.y - .004 * H - 1.6 * fmax(r - .045 * H, 0), w->in.z), d = bv_sub(to, p); const int m = (int)(bv_len(d) / (.5 * w->h)) + 1;
    for (int k = 0; k <= m; k++) { const BdV q = bv_mul(bv_sub(bv_mad(p, d, (double)k / m), w->o), 1 / w->h); const int x = (int)floor(q.x), y = (int)floor(q.y), z = (int)floor(q.z); if (x < 0 || y < 0 || z < 0 || x >= w->n[0] || y >= w->n[1] || z >= w->n[2]) continue; if (w->cloth[rf_vid(w, x, y, z)]) return 1; }
    return 0;
}
/* por fora do corpo, a menos de far_, e o que esta mais perto e roupa */
static int rf_over(const RfVol *w, BdV p, double far_) {
    const double d = rf_depth(w, p); if (d > 0 || d < -far_) return 0; const BdV f = bv_mul(bv_sub(p, w->o), 1 / w->h); const int x = (int)floor(f.x), y = (int)floor(f.y), z = (int)floor(f.z); return x >= 0 && y >= 0 && z >= 0 && x < w->n[0] && y < w->n[1] && z < w->n[2] && w->by[rf_vid(w, x, y, z)];
}
/* abaixo do queixo, a pele que fura a roupa (ou quase) vai para dentro dela; a malha acompanha para nao vincar. O que nem assim entra (skin 2) sai */
static void rf_tuck(const RfMesh *B, const char *kb, RfMesh *C, char *skin, double s, BdV t, BdV c, double top, double cut, double H, char *note, size_t cap) {
    RfVol w = rf_volume(B, kb, c, top, H); BdV *up = BD_NEW(BdV, C->nv); int nu = 0, *weld = rf_weld(C->p, C->nv, 1e-6, up, &nu), *deg = BD_NEW(int, nu); char *on = BD_NEW(char, nu); BdV *p0 = BD_NEW(BdV, nu), *mv = BD_NEW(BdV, nu), *sum = BD_NEW(BdV, nu); const double deep = .006 * H, g = 1.5 * w.h;
    /* room: quanto cada ponto pode andar. O pescoco a mostra quase nada (ele e que esta certo), ombro, colo e nuca mais; some no corte, para nao haver degrau */
    double *room = BD_NEW(double, nu);
    for (int v = 0; v < C->nv; v++) if (skin[v]) on[weld[v]] = 1;
    for (int u = 0; u < nu; u++) {
        const BdV p = p0[u] = bv_add(bv_mul(up[u], s), t); const double back = bd_clamp((c.z - p.z) / (.02 * H), 0, 1), line = cut + .014 * H * back; on[u] = on[u] && p.y < line;
        const double free_ = bd_clamp(fmax(fmax((top - .185 * H - p.y) / (.02 * H), (hypot(p.x - c.x, p.z - c.z) - .05 * H) / (.02 * H)), back), 0, 1); room[u] = (.006 + .044 * free_) * H * bd_clamp((line - p.y) / (.012 * H), 0, 1);
    }
    for (int it = 0; it < 46; it++) {
        for (int u = 0; u < nu; u++) { if (!on[u]) continue; for (int r = 0; r < (it < 40 ? 1 : 3); r++) { const BdV p = bv_add(p0[u], mv[u]); const double d = rf_depth(&w, p); if (d >= deep || !rf_is_cloth(&w, p)) break; BdV n = bv(rf_depth(&w, bv_add(p, bv(g, 0, 0))) - rf_depth(&w, bv_add(p, bv(-g, 0, 0))), rf_depth(&w, bv_add(p, bv(0, g, 0))) - rf_depth(&w, bv_add(p, bv(0, -g, 0))), rf_depth(&w, bv_add(p, bv(0, 0, g))) - rf_depth(&w, bv_add(p, bv(0, 0, -g)))); if (bv_len(n) < 1e-9) break; mv[u] = bv_mad(mv[u], bv_norm(n), deep - d + .001 * H); } }
        if (it >= 40) continue;      /* as ultimas voltas so empurram */
        memset(sum, 0, sizeof(BdV) * (size_t)nu); memset(deg, 0, sizeof(int) * (size_t)nu); for (int i = 0; i < C->nt; i++) for (int e = 0; e < 3; e++) { const int a = weld[C->tri[3 * i + e]], b = weld[C->tri[3 * i + (e + 1) % 3]]; if (!on[a] && !on[b]) continue; sum[a] = bv_add(sum[a], mv[b]); sum[b] = bv_add(sum[b], mv[a]); deg[a]++; deg[b]++; }
        for (int u = 0; u < nu; u++) if (on[u] && deg[u]) { mv[u] = bv_lerp(mv[u], bv_mul(sum[u], 1.0 / deg[u]), .6); const double l = bv_len(mv[u]); if (l > room[u]) mv[u] = bv_mul(mv[u], room[u] / l); }
    }
    for (int u = 0; u < nu; u++) if (on[u]) { const double l = bv_len(mv[u]); if (l > room[u]) mv[u] = bv_mul(mv[u], room[u] / l); }
    int moved = 0, lost = 0; double most = 0; for (int u = 0; u < nu; u++) if (on[u]) { const double l = bv_len(mv[u]); moved += l > .001 * H; most = fmax(most, l); const BdV p = bv_add(p0[u], mv[u]); if ((room[u] > .012 * H || p.y < top - .155 * H) && rf_is_cloth(&w, p) && rf_depth(&w, p) < .3 * deep) { on[u] = 2; lost++; } else if (hypot(p.x - c.x, p.z - c.z) > .046 * H && rf_over(&w, p, .03 * H)) { on[u] = 2; lost++; } }      /* ombro rente a roupa, por fora: ia aparecer debaixo da tranca */
    for (int i = 0; i < C->nt; i++) {      /* ombro que amassou ao entrar (o triangulo virou): sai, a roupa o cobre */
        const int a = weld[C->tri[3 * i]], b = weld[C->tri[3 * i + 1]], d = weld[C->tri[3 * i + 2]]; if (!on[a] || !on[b] || !on[d] || fmin(room[a], fmin(room[b], room[d])) < .009 * H) continue;
        const BdV x0 = bv_sub(p0[b], p0[a]), y0 = bv_sub(p0[d], p0[a]), A = bv_add(p0[a], mv[a]), x1 = bv_sub(bv_add(p0[b], mv[b]), A), y1 = bv_sub(bv_add(p0[d], mv[d]), A), n0 = bv(x0.y * y0.z - x0.z * y0.y, x0.z * y0.x - x0.x * y0.z, x0.x * y0.y - x0.y * y0.x), n1 = bv(x1.y * y1.z - x1.z * y1.y, x1.z * y1.x - x1.x * y1.z, x1.x * y1.y - x1.y * y1.x);
        if (n0.x * n1.x + n0.y * n1.y + n0.z * n1.z < .5 * bv_len(n0) * bv_len(n1)) { lost += (on[a] != 2) + (on[b] != 2) + (on[d] != 2); on[a] = on[b] = on[d] = 2; }
    }
    BdV *nn = BD_NEW(BdV, nu); for (int i = 0; i < C->nt; i++) { const int a = weld[C->tri[3 * i]], b = weld[C->tri[3 * i + 1]], d = weld[C->tri[3 * i + 2]]; const BdV A = bv_add(p0[a], mv[a]), x = bv_sub(bv_add(p0[b], mv[b]), A), y = bv_sub(bv_add(p0[d], mv[d]), A), z = bv(x.y * y.z - x.z * y.y, x.z * y.x - x.x * y.z, x.x * y.y - x.y * y.x); nn[a] = bv_add(nn[a], z); nn[b] = bv_add(nn[b], z); nn[d] = bv_add(nn[d], z); }
    for (int v = 0; v < C->nv; v++) { const int u = weld[v]; if (!on[u]) continue; C->p[v] = bv_mul(bv_sub(bv_add(p0[u], mv[u]), t), 1 / s); const double k = bd_clamp(bv_len(mv[u]) / (.004 * H), 0, 1); if (k > 0 && bv_len(nn[u]) > 0) C->n[v] = bv_norm(bv_lerp(C->n[v], bv_norm(nn[u]), k)); if (on[u] == 2) skin[v] = 2; }
    int all = 0; for (int u = 0; u < nu; u++) all += on[u] != 0; snprintf(note, cap, "bust: %d points, %d tucked under the clothes (at most %.0f mm), %d cut off", all, moved, most * 1000, lost);
    bd_free(w.d); bd_free(w.cloth); bd_free(w.by); bd_free(room); bd_free(up); bd_free(weld); bd_free(deg); bd_free(on); bd_free(p0); bd_free(mv); bd_free(sum); bd_free(nn);
}
/* o colo encosta na roupa por dentro: no fundo do decote a pele vai para a frente ate a borda dela, em rampa desde o pescoco; senao, de cima, se ve o vao ate o oco do corpo */
typedef struct { double x, y0, y1, gap, H; } RfSlope;      /* o meio; da altura y0 (nada) ate y1 (tudo), quanto vai para a frente */
static double rf_slope(const RfSlope *r, double x, double y) { const double a = bd_clamp((r->y0 - y) / (r->y0 - r->y1), 0, 1), b = bd_clamp((.07 * r->H - fabs(x - r->x)) / (.04 * r->H), 0, 1); return r->gap * a * a * (3 - 2 * a) * b * b * (3 - 2 * b); }
static void rf_chest(const RfMesh *B, const char *kb, RfMesh *C, const char *skin, double s, BdV t, BdV c, double top, double H) {
    enum { CX = 25, CY = 40 }; const double g = .006 * H, y0 = top - .135 * H; double cloth[CY][CX], bare[CY]; for (int i = 0; i < CY; i++) { bare[i] = -1e9; for (int j = 0; j < CX; j++) cloth[i][j] = -1e9; }
#define RF_CELL(p) const int i = (int)floor((y0 - (p).y) / g), j = (int)floor(((p).x - c.x) / g + CX / 2.0); const int in = i >= 0 && i < CY && j >= 0 && j < CX && (p).z > c.z - .02 * H;
    for (int q = 0; q < B->nt; q++) if (kb[q]) for (int e = 0; e < 4; e++) { const BdV a = B->p[B->tri[3 * q]], b = B->p[B->tri[3 * q + 1]], d = B->p[B->tri[3 * q + 2]], p = e == 3 ? bv_mul(bv_add(a, bv_add(b, d)), 1.0 / 3) : e == 2 ? d : e ? b : a; RF_CELL(p) if (in) cloth[i][j] = fmax(cloth[i][j], p.z); }
    for (int v = 0; v < C->nv; v++) if (skin[v] == 1) { const BdV p = bv_add(bv_mul(C->p[v], s), t); RF_CELL(p) if (in && abs(j - CX / 2) < 2) bare[i] = fmax(bare[i], p.z); }
    int v0 = -1; for (int i = 2; i < CY && v0 < 0; i++) if (bare[i] > -1e8 && cloth[i][CX / 2] > bare[i]) v0 = i;      /* o fundo do decote */
    if (v0 < 0) return; RfSlope r = {c.x, 0, y0 - (v0 + .5) * g, cloth[v0][CX / 2] - .004 * H - bare[v0], H}; if (r.gap < .006 * H || r.gap > .06 * H) return;
    r.y0 = fmin(r.y1 + fmax(1.7 * r.gap, .03 * H), y0);
    for (int v = 0; v < C->nv; v++) {
        if (skin[v] != 1) continue; BdV p = bv_add(bv_mul(C->p[v], s), t); if (p.y >= r.y0) continue; const double front = bd_clamp((p.z - c.z + .03 * H) / (.03 * H), 0, 1); double d = rf_slope(&r, p.x, p.y) * front; if (d <= 0) continue;
        double most = 1e9; for (int y = -1; y < 2; y++) for (int x = -1; x < 2; x++) { const BdV o = bv(p.x + x * g, p.y + y * g, p.z); RF_CELL(o) if (in && cloth[i][j] > -1e8) most = fmin(most, cloth[i][j]); } if (most < 1e8) d = fmin(d, fmax(0, most - .003 * H - p.z));
        const double h = .002 * H, dx = (rf_slope(&r, p.x + h, p.y) - rf_slope(&r, p.x - h, p.y)) / (2 * h) * front, dy = (rf_slope(&r, p.x, p.y + h) - rf_slope(&r, p.x, p.y - h)) / (2 * h) * front; BdV n = C->n[v]; n.x -= dx * n.z; n.y -= dy * n.z; C->n[v] = bv_norm(n); C->p[v].z += d / s;
    }
#undef RF_CELL
}
/* a tranca passa por cima da roupa: cada fatia que esta dentro dela sobe inteira o que falta para sair, e a tranca nao achata */
static void rf_lift(const RfMesh *B, const char *kb, RfMesh *C, const char *skin, double s, BdV t, BdV c, double top, double cut, double H) {
    enum { NB = 64 }; const double dy = .006 * H, y0 = cut + .03 * H, g = .004 * H; RfVol w = rf_volume(B, kb, c, top, H); BdV sh[2][NB], q[NB]; memset(sh, 0, sizeof sh);
#define RF_SLICE(p) const int sd = (p).x > c.x; const double at = (y0 - (p).y) / dy; if (at < 0 || at >= NB - 1 || fabs((p).x - c.x) < .036 * H || (p).z < c.z - .05 * H) continue;
#define RF_MOVE(p) bv_lerp(sh[sd][(int)at], sh[sd][(int)at + 1], at - (int)at)
    for (int it = 0; it < 6; it++) {
        double deep[2][NB] = {{0}}; int num[2][NB] = {{0}}; BdV out[2][NB]; memset(out, 0, sizeof out);
        for (int v = 0; v < C->nv; v++) {
            if (skin[v]) continue; const BdV p0 = bv_add(bv_mul(C->p[v], s), t); RF_SLICE(p0) const BdV p = bv_add(p0, RF_MOVE(p0)); if (p.y > cut + .026 * H) continue; num[sd][(int)at]++; const double d = rf_depth(&w, p) + .002 * H; if (d <= 0) continue;
            const BdV f = bv_mul(bv_sub(p, w.o), 1 / w.h); const int X = (int)floor(f.x), Y = (int)floor(f.y), Z = (int)floor(f.z); if (X < 0 || Y < 0 || Z < 0 || X >= w.n[0] || Y >= w.n[1] || Z >= w.n[2] || !w.by[rf_vid(&w, X, Y, Z)] || d > .04 * H) continue;
            BdV n = bv(rf_depth(&w, bv_add(p, bv(-g, 0, 0))) - rf_depth(&w, bv_add(p, bv(g, 0, 0))), rf_depth(&w, bv_add(p, bv(0, -g, 0))) - rf_depth(&w, bv_add(p, bv(0, g, 0))), rf_depth(&w, bv_add(p, bv(0, 0, -g))) - rf_depth(&w, bv_add(p, bv(0, 0, g)))); if (bv_len(n) < 1e-9) continue; n = bv_norm(n); n.y = fmax(n.y, 0); n.z = fmax(n.z, 0);
            const int k = (int)at; deep[sd][k] += d; out[sd][k] = bv_mad(out[sd][k], n, d);
        }
        for (int sd = 0; sd < 2; sd++) {
            for (int k = 0; k < NB; k++) if (deep[sd][k] > 0 && bv_len(out[sd][k]) > 0) sh[sd][k] = bv_mad(sh[sd][k], bv_norm(out[sd][k]), deep[sd][k] / num[sd][k]);      /* a media: o ponto mais fundo e a raiz, que fica la dentro */
            for (int r = 0; r < 3; r++) { memcpy(q, sh[sd], sizeof q); for (int k = 0; k < NB; k++) sh[sd][k] = bv_add(bv_mul(q[k], .5), bv_mul(bv_add(q[k ? k - 1 : 0], q[k < NB - 1 ? k + 1 : k]), .25)); }
            for (int k = 0; k < NB; k++) { const double l = bv_len(sh[sd][k]), most = .018 * H * bd_clamp(k / 5.0, 0, 1); if (l > most) sh[sd][k] = bv_mul(sh[sd][k], most / l); }      /* preso a cabeca em cima */
        }
    }
    for (int v = 0; v < C->nv; v++) { if (skin[v]) continue; const BdV p = bv_add(bv_mul(C->p[v], s), t); RF_SLICE(p) const double side = bd_clamp((fabs(p.x - c.x) - .036 * H) / (.006 * H), 0, 1); C->p[v] = bv_mul(bv_sub(bv_add(p, bv_mul(RF_MOVE(p), side)), t), 1 / s); }
#undef RF_SLICE
#undef RF_MOVE
    bd_free(w.d); bd_free(w.cloth); bd_free(w.by);
}
/* espalha os pesos pela superficie ate uma distancia de verdade (sigma, em metros), seja a malha fina ou grossa. rate: quanto cada ponto aceita; 0 = fica como esta; weld -1: ponto fora da conta */
static void rf_spread(const RfMesh *M, const int *weld, int nu, float *w, int nb, const float *rate, double sigma) {
    int *id = BD_NEW(int, nu), *of = BD_NEW(int, nu), n = 0, ne = 0; for (int u = 0; u < nu; u++) id[u] = -1;
    int *ed = BD_NEW(int, 6 * (size_t)M->nt + 1); double len = 0; for (int t = 0; t < M->nt; t++) for (int e = 0; e < 3; e++) { const int a = weld[M->tri[3 * t + e]], c = weld[M->tri[3 * t + (e + 1) % 3]]; if (a == c || a < 0 || c < 0 || (rate[a] <= 0 && rate[c] <= 0)) continue; for (int z = 0; z < 2; z++) { const int u = z ? c : a; if (id[u] < 0) { id[u] = n; of[n++] = u; } ed[2 * ne + z] = id[u]; } len += bv_dist(M->p[M->tri[3 * t + e]], M->p[M->tri[3 * t + (e + 1) % 3]]); ne++; }
    int *col = BD_NEW(int, nb), nc = 0; for (int i = 0; i < nb; i++) for (int k = 0; k < n; k++) if (w[(size_t)of[k] * nb + i] != 0) { col[nc++] = i; break; }
    if (ne && nc) {
        len /= ne; const int times = (int)bd_clamp(4 * sigma * sigma / (len * len), 1, 400); float *a = BD_NEW(float, (size_t)n * nc), *s = BD_NEW(float, (size_t)n * nc); int *deg = BD_NEW(int, n); for (int k = 0; k < n; k++) for (int i = 0; i < nc; i++) a[(size_t)k * nc + i] = w[(size_t)of[k] * nb + col[i]]; for (int e = 0; e < 2 * ne; e++) deg[ed[e]]++;
        for (int it = 0; it < times; it++) { memset(s, 0, sizeof(float) * (size_t)n * (size_t)nc); for (int e = 0; e < ne; e++) { float *x = s + (size_t)ed[2 * e] * nc, *y = s + (size_t)ed[2 * e + 1] * nc; const float *p = a + (size_t)ed[2 * e] * nc, *q = a + (size_t)ed[2 * e + 1] * nc; for (int i = 0; i < nc; i++) { x[i] += q[i]; y[i] += p[i]; } }
            for (int k = 0; k < n; k++) { const float r = .5f * rate[of[k]]; if (r > 0) for (int i = 0; i < nc; i++) a[(size_t)k * nc + i] += r * (s[(size_t)k * nc + i] / (float)deg[k] - a[(size_t)k * nc + i]); } }
        for (int k = 0; k < n; k++) if (rate[of[k]] > 0) for (int i = 0; i < nc; i++) w[(size_t)of[k] * nb + col[i]] = a[(size_t)k * nc + i];
        bd_free(a); bd_free(s); bd_free(deg);
    }
    bd_free(id); bd_free(of); bd_free(ed); bd_free(col);
}
/* o que moveu o cabelo (p0: antes) passa de um ponto ao outro aos poucos: um degrau no deslocamento vira tiras esticadas na tranca */
static void rf_glide(RfMesh *C, const BdV *p0, const char *skin, double sigma) {
    BdV *up = BD_NEW(BdV, C->nv); int nu = 0, *weld = rf_weld(p0, C->nv, 1e-6, up, &nu); float *d = BD_NEW(float, 3 * (size_t)nu), *rate = BD_NEW(float, nu);
    for (int v = 0; v < C->nv; v++) { if (skin[v]) { weld[v] = -1; continue; } const BdV q = bv_sub(C->p[v], p0[v]); float *o = d + 3 * (size_t)weld[v]; o[0] = (float)q.x; o[1] = (float)q.y; o[2] = (float)q.z; rate[weld[v]] = 1; }
    rf_spread(C, weld, nu, d, 3, rate, sigma); for (int v = 0; v < C->nv; v++) if (weld[v] >= 0) { const float *o = d + 3 * (size_t)weld[v]; C->p[v] = bv_add(p0[v], bv(o[0], o[1], o[2])); }
    bd_free(up); bd_free(weld); bd_free(d); bd_free(rate);
}
/* a tranca encostava no ombro: tirada a pele, ela fica aberta por baixo, e pelo buraco se ve o avesso. Cada buraco pequeno fecha de ponta em ponta, pela corda mais
 * curta, com a cor do fio da borda. Devolve so os triangulos novos */
static RfMesh rf_darn(const RfMesh *C, const char *kh, const RfTones *tn, double s, BdV t, BdV c, double cut, double H, int **from) {
    enum { MOST = 900 }; RfMesh F = *C; BdV *up = BD_NEW(BdV, C->nv); int nu = 0, *weld = rf_weld(C->p, C->nv, 1e-6, up, &nu), *rep = BD_NEW(int, nu), *first = BD_NEW(int, nu), *next = BD_NEW(int, 3 * C->nt + 1), *to = BD_NEW(int, 3 * C->nt + 1); char *used = BD_NEW(char, 3 * C->nt + 1); for (int u = 0; u < nu; u++) first[u] = -1; for (int v = 0; v < C->nv; v++) rep[weld[v]] = v;
#define RF_U(i, e) weld[C->tri[3 * (i) + (e) % 3]]
    for (int i = 0; i < C->nt; i++) if (kh[i]) for (int e = 0; e < 3; e++) { const int a = RF_U(i, e), k = 3 * i + e; to[k] = RF_U(i, e + 1); next[k] = first[a]; first[a] = k; }
    for (int i = 0; i < C->nt; i++) if (kh[i]) for (int e = 0; e < 3; e++) { const int a = RF_U(i, e), b = RF_U(i, e + 1); used[3 * i + e] = a == b; for (int k = first[b]; k >= 0; k = next[k]) if (to[k] == a) used[3 * i + e] = 1; }      /* 1: ha um triangulo do outro lado */
    int cap = 4096, n = 0, *tri = BD_NEW(int, 3 * cap), *fr = BD_NEW(int, cap), *L = BD_NEW(int, MOST + 1), *W = BD_NEW(int, MOST + 1);
    for (int i = 0; i < C->nt; i++) if (kh[i]) for (int e = 0; e < 3; e++) { if (used[3 * i + e]) continue; int len = 0, k = 3 * i + e; L[len++] = RF_U(i, e);
        while (k >= 0 && len < MOST) { used[k] = 1; const int at = to[k]; int z = len - 1; while (z >= 0 && L[z] != at) z--;
            if (z >= 0) {      /* fechou uma volta: ela sai do caminho e vira tampa; o resto continua */
                int *R = L + z, m = len - z; len = z + 1; BdV lo = bv(1e9, 1e9, 1e9), hi = bv(-1e9, -1e9, -1e9); for (int q = 0; q < m; q++) { const BdV p = bv_add(bv_mul(up[R[q]], s), t); lo = bv(fmin(lo.x, p.x), fmin(lo.y, p.y), fmin(lo.z, p.z)); hi = bv(fmax(hi.x, p.x), fmax(hi.y, p.y), fmax(hi.z, p.z)); }
                const BdV mid = bv_lerp(lo, hi, .5); if (m >= 3 && bv_dist(lo, hi) < .11 * H && mid.y < cut + .035 * H && hypot(mid.x - c.x, mid.z - c.z) > .04 * H) { memcpy(W, R, sizeof(int) * (size_t)m);
                    while (m >= 3) { int b = 0; double best = 1e18; for (int q = 0; q < m; q++) { const double l = bv_dist(up[W[q]], up[W[(q + 2) % m]]); if (l < best) { best = l; b = q; } } const int q[3] = {W[b], W[(b + 1) % m], W[(b + 2) % m]};
                        if (n == cap) { int *t2 = BD_NEW(int, 6 * cap), *f2 = BD_NEW(int, 2 * cap); memcpy(t2, tri, sizeof(int) * 3 * (size_t)cap); memcpy(f2, fr, sizeof(int) * (size_t)cap); bd_free(tri); bd_free(fr); tri = t2; fr = f2; cap *= 2; }
                        double off = 1e18; for (int y = 0; y < 3; y++) { const int v = rep[q[y]]; tri[3 * n + 2 - y] = v; const float *f = tn->f[v]; const double d = fabs(f[0] - tn->hair[0]) / .10 + fabs(f[1] - tn->hair[1]) / .12 + .5 * fabs(f[2] - tn->hair[2]); if (d < off) { off = d; fr[n] = v; } } n++;
                        const int x = (b + 1) % m; memmove(W + x, W + x + 1, sizeof(int) * (size_t)(m - x - 1)); m--; } }
            } else L[len++] = at;
            for (k = first[at]; k >= 0 && used[k]; k = next[k]) { }
        } }
#undef RF_U
    bd_free(up); bd_free(weld); bd_free(rep); bd_free(first); bd_free(next); bd_free(to); bd_free(used); bd_free(L); bd_free(W); F.tri = tri; F.nt = n; *from = fr; return F;
}
static int rf_piece(const RfMesh *M, int q, const char *name) { return !strcmp(bj_s(bj_get(M->part[q].prim, "extras"), "piece", ""), name); }
/* media dos pesos com os vizinhos, so dentro de uma parte */
static void rf_even(const RfMesh *M, const int *weld, int nu, float *w, int nb, const char *piece, int times) {
    char *in = BD_NEW(char, nu); for (int q = 0; q < M->np; q++) if (rf_piece(M, q, piece)) for (int v = M->part[q].first; v < M->part[q].first + M->part[q].count; v++) in[weld[v]] = 1;
    float *sum = BD_NEW(float, (size_t)nu * (size_t)nb); int *deg = BD_NEW(int, nu);
    for (int it = 0; it < times; it++) {
        memset(sum, 0, sizeof(float) * (size_t)nu * (size_t)nb); memset(deg, 0, sizeof(int) * (size_t)nu);
        for (int t = 0; t < M->nt; t++) for (int e = 0; e < 3; e++) { const int a = weld[M->tri[3 * t + e]], c = weld[M->tri[3 * t + (e + 1) % 3]]; if (a == c || !in[a] || !in[c]) continue; for (int i = 0; i < nb; i++) { sum[(size_t)a * nb + i] += w[(size_t)c * nb + i]; sum[(size_t)c * nb + i] += w[(size_t)a * nb + i]; } deg[a]++; deg[c]++; }
        for (int u = 0; u < nu; u++) if (deg[u]) for (int i = 0; i < nb; i++) w[(size_t)u * nb + i] = .5f * w[(size_t)u * nb + i] + .5f * sum[(size_t)u * nb + i] / (float)deg[u];
    }
    bd_free(in); bd_free(sum); bd_free(deg);
}
/* a linha do meio da tranca, da ponta ate a altura de cima (a da base da cabeca): sobe de passo em passo pela media dos pontos em volta. Sobre o ombro ela corre quase
 * deitada, e fatias por altura misturariam ida e volta. Devolve n + 1 nos a distancias iguais, de cima para baixo; 0: nao chegou la */
static int rf_trace(const BdV *p, const char *hair, int nv, int sd, double cx, double low, double high, double H, int n, BdV *node) {
    enum { MAX = 160 }; BdV q[MAX]; int k = 0; const double step = .007 * H, r = .020 * H; BdV at = bv(0, 0, 0), dir = bv(0, 1, 0); int c = 0;
#define RF_MINE(v) (hair[v] && (p[v].x > cx) == sd && fabs(p[v].x - cx) > .028 * H)
    for (int v = 0; v < nv; v++) if (RF_MINE(v) && p[v].y < low + .006 * H) { at = bv_add(at, p[v]); c++; } if (!c) return 0; at = bv_mul(at, 1.0 / c); q[k++] = at;
    while (k < MAX && at.y < high) {
        const BdV want = bv_mad(at, dir, step); BdV m = bv(0, 0, 0); double all = 0; for (int v = 0; v < nv; v++) { if (!RF_MINE(v)) continue; const BdV d = bv_sub(p[v], want); const double l = bv_len(d); if (l > r) continue; const double w = 1 - l / r; m = bv_add(m, bv_mul(p[v], w)); all += w; }
        if (all <= 0) break; m = bv_mul(m, 1 / all); const BdV d = bv_sub(m, at); if (bv_len(d) < 1e-9) break; dir = bv_norm(bv_lerp(dir, bv_norm(d), .5)); at = bv_lerp(bv_mad(at, dir, step), m, .5); q[k++] = at;
    }
#undef RF_MINE
    if (k < 8 || at.y < high - .02 * H) return 0; double len[MAX]; len[0] = 0; for (int i = 1; i < k; i++) len[i] = len[i - 1] + bv_dist(q[i], q[i - 1]); if (len[k - 1] > 2.2 * (high - low)) return 0;
    for (int e = 0; e <= n; e++) { const double l = len[k - 1] * (1 - (double)e / n); int i = 1; while (i < k - 1 && len[i] < l) i++; node[e] = bv_lerp(q[i - 1], q[i], bd_clamp((l - len[i - 1]) / fmax(len[i] - len[i - 1], 1e-9), 0, 1)); } return 1;
}
/* onde a tranca encosta no ombro de pele a rede fez uma malha so; cada lado anda com um osso, e a emenda virava fiapos esticados. Longe do pescoco os pontos do
 * cabelo se soltam dos da pele: cada lado fica com os seus. Devolve quantos */
static int rf_tear(const RfMesh *M, int *weld, BdV *up, BdV *un, int *nu, const BdV *line, int n1, double cx, double cz, double H) {      /* line: as duas trancas, n1 nos cada; longe delas nada se solta (queixo e barba sao uma pele so) */
    char *bust = BD_NEW(char, M->nv); int *to = BD_NEW(int, M->nv), n = 0; for (int q = 0; q < M->np; q++) if (!rf_piece(M, q, "head")) for (int v = M->part[q].first; v < M->part[q].first + M->part[q].count; v++) bust[weld[v]] = 1;
    for (int q = 0; q < M->np; q++) if (rf_piece(M, q, "head")) for (int v = M->part[q].first; v < M->part[q].first + M->part[q].count; v++) { const int u = weld[v]; if (!bust[u] || hypot(up[u].x - cx, up[u].z - cz) < .045 * H) continue; double near_ = 1e9; for (int e = 0; e + 1 < n1; e++) { const BdV a = line[(up[u].x > cx) * n1 + e], d = bv_sub(line[(up[u].x > cx) * n1 + e + 1], a); near_ = fmin(near_, bv_dist(up[u], bv_mad(a, d, bd_clamp(bv_dot(bv_sub(up[u], a), d) / fmax(bv_dot(d, d), 1e-9), 0, 1)))); } if (near_ > .045 * H) continue; if (!to[u]) { to[u] = *nu; up[*nu] = up[u]; (*nu)++; n++; } weld[v] = to[u]; un[to[u]] = bv_add(un[to[u]], M->n[v]); }
    bd_free(bust); bd_free(to); return n;
}
/* gola, capa e ombreira: a passagem do tronco para o braco ocupa o ombro todo. Numa faixa estreita, a roupa abre em pontas quando o braco sobe */
static void rf_shoulder(const RfMesh *M, const int *weld, const BdV *up, int nu, float *acc, const HuBone *B, int nb, const BdV *NA, double H) {
    float *rate = BD_NEW(float, nu); char *skip = BD_NEW(char, nu); for (int q = 0; q < M->np; q++) if (rf_piece(M, q, "head") || rf_piece(M, q, "bust")) for (int v = M->part[q].first; v < M->part[q].first + M->part[q].count; v++) skip[weld[v]] = 1;
    for (int s = 0; s < 2; s++) { const int ua = rf_bone(B, nb, "upper_arm", s), fa = rf_bone(B, nb, "forearm", s); if (ua < 0 || fa < 0) continue; const BdV a = NA[ua], d = bv_sub(bv_lerp(a, NA[fa], .5), a);
        for (int u = 0; u < nu; u++) { if (skip[u]) continue; double low = 0; for (int i = 0; i < nb; i++) if (acc[(size_t)u * nb + i] > 0 && rf_under(B, i, fa)) low += acc[(size_t)u * nb + i]; const double t = bd_clamp(bv_dot(bv_sub(up[u], a), d) / fmax(bv_dot(d, d), 1e-9), 0, 1), r = bv_dist(up[u], bv_mad(a, d, t)); rate[u] = fmaxf(rate[u], (float)(bd_smooth(.11 * H, .07 * H, r) * bd_smooth(.3, .05, low))); } }
    rf_spread(M, weld, nu, acc, nb, rate, .016 * H); bd_free(rate); bd_free(skip);
}
/* com a cabeca numa peca a parte, o que sobrou do corpo perto do pescoco e gola: fica no tronco, e nao vira com o rosto */
static void rf_collar_weights(const RfMesh *M, const int *weld, const BdV *up, int nu, float *acc, int nb, int head, int neck, int chest, const BdV *NA, double H) {
    char *own = BD_NEW(char, nu); int any = 0; for (int q = 0; q < M->np; q++) { const int h = rf_piece(M, q, "head") || rf_piece(M, q, "bust"); any |= h; if (h) for (int v = M->part[q].first; v < M->part[q].first + M->part[q].count; v++) own[weld[v]] = 1; }
    if (any && head >= 0 && chest >= 0) for (int u = 0; u < nu; u++) { if (own[u]) continue; float *a = acc + (size_t)u * nb; const double k = bd_smooth(NA[head].y + .06 * H, NA[head].y + .03 * H, up[u].y); const float h = (float)(k * a[head]), n = neck >= 0 ? (float)(.6 * k * a[neck]) : 0; a[head] -= h; if (neck >= 0) a[neck] -= n; a[chest] += h + n; }
    bd_free(own);
}
/* a emenda da pele do pescoco com o rosto: os pesos passam de um ao outro em 2 cm, e nao de um ponto ao vizinho */
static void rf_neck_ring(const RfMesh *M, const int *weld, const BdV *up, int nu, float *acc, int nb, int head, int hair0, int nhair, const BdV *NA, double cx, double cz, double H) {
    char *k = BD_NEW(char, nu); for (int q = 0; q < M->np; q++) { const int h = rf_piece(M, q, "head") ? 1 : rf_piece(M, q, "bust") ? 2 : 0; if (h) for (int v = M->part[q].first; v < M->part[q].first + M->part[q].count; v++) k[weld[v]] |= (char)h; }
    int *b = BD_NEW(int, nu), n = 0; for (int u = 0; u < nu; u++) if (k[u] == 3) b[n++] = u; float *rate = BD_NEW(float, nu);
    for (int u = 0; n && u < nu; u++) { if (!k[u] || hypot(up[u].x - cx, up[u].z - cz) > .09 * H || up[u].y > NA[head].y + .03 * H) continue; double sw = 0; for (int i = 0; hair0 >= 0 && i < nhair; i++) sw += acc[(size_t)u * nb + hair0 + i]; double d = 1e9; for (int i = 0; i < n; i++) d = fmin(d, bv_dist(up[u], up[b[i]])); rate[u] = (float)(bd_smooth(.018 * H, .006 * H, d) * bd_smooth(.3, .05, sw)); }
    if (n) rf_spread(M, weld, nu, acc, nb, rate, .007 * H); bd_free(k); bd_free(b); bd_free(rate);
}
/* o busto (pescoco, trapezio, ombros e colo da peca da cabeca) passa por dentro da roupa: perto dela copia os pesos da roupa, para andar junto e nao
 * furar; no pescoco a mostra vai do osso do pescoco ao da cabeca conforme a altura, sem emenda com o rosto */
static void rf_bust_weights(RfMesh *M, const int *weld, const BdV *up, int nu, float *acc, int nb, int head, int neck, const BdV *NA, double H) {
    char *kind = BD_NEW(char, nu); int any = 0; for (int q = 0; q < M->np; q++) { const int k = rf_piece(M, q, "bust") ? 2 : rf_piece(M, q, "head") ? 0 : 1; for (int v = M->part[q].first; v < M->part[q].first + M->part[q].count; v++) if (k > kind[weld[v]]) kind[weld[v]] = (char)k; any |= k == 2; }
    if (!any || head < 0 || neck < 0) { bd_free(kind); return; }
    enum { NEAR = 8, HS = 1 << 16 }; const double cell = .015 * H; int *hd = BD_NEW(int, HS), *next = BD_NEW(int, nu); for (int i = 0; i < HS; i++) hd[i] = -1;
    for (int u = 0; u < nu; u++) if (kind[u] == 1) { const unsigned c = rf_cell((int)floor(up[u].x / cell), (int)floor(up[u].y / cell), (int)floor(up[u].z / cell), HS - 1); next[u] = hd[c]; hd[c] = u; }
    float *w = BD_NEW(float, (size_t)nu * (size_t)nb);
    for (int u = 0; u < nu; u++) { if (kind[u] != 2) continue; const BdV p = up[u]; float *o = w + (size_t)u * nb; int id[NEAR], got = 0; double d2[NEAR], far_ = 1e9; const int ix = (int)floor(p.x / cell), iy = (int)floor(p.y / cell), iz = (int)floor(p.z / cell);
        for (int r = 1; r <= 6 && got < NEAR; r++) { got = 0; for (int x = ix - r; x <= ix + r; x++) for (int y = iy - r; y <= iy + r; y++) for (int z = iz - r; z <= iz + r; z++) for (int v = hd[rf_cell(x, y, z, HS - 1)]; v >= 0; v = next[v]) { if ((int)floor(up[v].x / cell) != x || (int)floor(up[v].y / cell) != y || (int)floor(up[v].z / cell) != z) continue; const BdV d = bv_sub(up[v], p); const double q = bv_dot(d, d); if (got < NEAR) { id[got] = v; d2[got++] = q; } else { int m = 0; for (int i = 1; i < NEAR; i++) if (d2[i] > d2[m]) m = i; if (q < d2[m]) { id[m] = v; d2[m] = q; } } } }
        for (int i = 0; i < got; i++) far_ = fmin(far_, sqrt(d2[i])); const double wh = bd_smooth(NA[neck].y + .004 * H, NA[head].y, p.y), wn = bd_smooth(NA[neck].y - .03 * H, NA[neck].y + .01 * H, p.y), by = got ? 1 - bd_smooth(.012 * H, .04 * H, far_) : 0, free_ = 1 - by;
        double all = 0; for (int i = 0; i < got; i++) all += 1 / (d2[i] + 1e-5 * H * H); const float *own = acc + (size_t)u * nb; for (int i = 0; i < nb; i++) { double c = 0; for (int k = 0; k < got; k++) c += acc[(size_t)id[k] * nb + i] / (d2[k] + 1e-5 * H * H) / all; o[i] = (float)(by * c + free_ * (1 - wh) * (1 - wn) * own[i]); }
        o[head] += (float)(free_ * wh); o[neck] += (float)(free_ * (1 - wh) * wn); }
    /* alisa so no busto; o que encosta no rosto fica na cabeca */
    rf_even(M, weld, nu, w, nb, "bust", 6);
    for (int u = 0; u < nu; u++) { if (kind[u] != 2) continue; float *a = acc + (size_t)u * nb; double all = 0; const double top = bd_smooth(NA[head].y - .008 * H, NA[head].y + .004 * H, up[u].y); for (int i = 0; i < nb; i++) all += w[(size_t)u * nb + i]; if (all <= 0) continue; for (int i = 0; i < nb; i++) a[i] = (float)(w[(size_t)u * nb + i] / all * (1 - top)); a[head] += (float)top; }
    bd_free(kind); bd_free(hd); bd_free(next); bd_free(w);
}
