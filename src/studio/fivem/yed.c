/* ---------- studio/fivem/yed.c: capa, saia e cabelo que balancam na pessoa do jogo ----------
 * O jogo toca as animacoes dele e nao moveria os ossos de pano. O que ele tem para isso e o .yed: um programa por pessoa em que cada DEFINE_SPRING
 * prende um osso numa mola (rigidez, freio, limites de giro, peso). Aqui os ossos cape_c_e, skirt_c_e e o cabelo comprido entram no esqueleto da pessoa,
 * depois dos 98 dele, e cada um ganha uma mola. A mola nao colide: o que impede o pano de entrar no corpo e o limite do giro para dentro.
 * Fatos do formato (tamanhos, ordem, assinatura), de leitores publicos; nenhum arquivo do jogo foi aberto. As unidades da rigidez e do freio nao sao
 * publicas: aqui valem 1/s2 e 1/s, e so o jogo confirma. So a pessoa propria (ped): a roupa do freemode usa o esqueleto do jogo, que nao aceita ossos. */
enum { FY_CAPE = 3, FY_HC = 5, FY_HL = 2 };      /* elos da capa; colunas e elos do cabelo; o total (FY_MAX) esta em skin.c */
static const struct { const char *k; float hard, in, away, side; } FY_KIND[] = {{"cape", 14, 3, 65, 14}, {"skirt", 34, 3, 45, 12}, {"hair", 45, 3, 40, 14}};      /* rigidez em 1/s2; giro para dentro, para fora e de lado, em graus */
static int fy_node(const FvModel *m, const char *k, int c, int e) { char b[32]; snprintf(b, sizeof b, "%s_%d_%d", k, c, e); for (int i = 0; i < m->nn; i++) if (!strcmp(m->n[i].name, b)) return i; return -1; }
static void fy_at(const FvNode *n, float *o) { o[0] = (float)n->at[0]; o[1] = (float)-n->at[2]; o[2] = (float)n->at[1]; }
static void fy_top4(SkW *w, const float *a, const int *j, int n) {      /* ficam os quatro maiores, somando 1 */
    float b[24], sum = 0; memcpy(b, a, (size_t)n * sizeof *b); memset(w, 0, sizeof *w); for (int k = 0; k < 4; k++) { int t = 0; for (int i = 1; i < n; i++) if (b[i] > b[t]) t = i; if (b[t] <= 0) break; w->j[k] = j[t]; w->w[k] = b[t]; sum += b[t]; b[t] = 0; } for (int k = 0; k < 4 && sum > 0; k++) w->w[k] /= sum;
}
/* a capa e a saia do modelo viram ossos do jogo; a saia segue as pernas como antes (sk_cloth) e so uma parte dela, maior na barra, vai com as molas, presas a coxa
 * do lado delas: se a mola nao valer no jogo, a saia continua com as pernas e a capa com o peito. Ainda no espaco do arquivo. Devolve quantos ossos fez */
static int fy_cloth(SkSrc *S) {
    const FvModel *m = &S->m; const FkPose *o = &S->pose; int *to = malloc(((size_t)m->nn + 1) * sizeof *to), *col = malloc(((size_t)m->nn + 1) * sizeof *col); float *part = calloc((size_t)m->nn + 1, sizeof *part); if (!to || !col || !part) abort(); for (int i = 0; i < m->nn; i++) to[i] = col[i] = -1;
    for (int c = 0; fy_node(m, "cape", c, 0) >= 0; c++) { int nl = 0, prev = -1; while (fy_node(m, "cape", c, nl) >= 0) nl++; const int use = nl < FY_CAPE ? nl : FY_CAPE; if (S->nx + use > FY_MAX) break;
        for (int e = 0; e < nl; e++) { const int n = fy_node(m, "cape", c, e); if (e >= use) { to[n] = S->nx - 1; continue; } FyBone *b = &S->x[S->nx]; memset(b, 0, sizeof *b); snprintf(b->name, sizeof b->name, "cape_%d_%d", c, e); b->role = fk_gta("SKEL_Spine3"); b->up = prev; fy_at(&m->n[n], b->p); const int z = fy_node(m, "cape", c, e + 1), y = fy_node(m, "cape", c, e - 1);
            if (z >= 0) fy_at(&m->n[z], b->q); else { float a[3] = {b->p[0], b->p[1], b->p[2] + .2f}; if (y >= 0) fy_at(&m->n[y], a); for (int k = 0; k < 3; k++) b->q[k] = 2 * b->p[k] - a[k]; } if (e == use - 1 && nl > use) for (int k = 0; k < 3; k++) b->q[k] += (b->q[k] - b->p[k]) * (float)(nl - use); to[n] = prev = S->nx++; } }
    int nc = 0; while (fy_node(m, "skirt", nc, 0) >= 0) nc++; const int lt = fk_gta("SKEL_L_Thigh"), rt = fk_gta("SKEL_R_Thigh"); const float *hl = o->p[lt], *hr = o->p[rt]; float mid[3], wide = fk_len(hl, hr) / 2; for (int k = 0; k < 3; k++) mid[k] = (hl[k] + hr[k]) / 2;
    if (nc && S->nx + nc <= FY_MAX) for (int c = 0; c < nc; c++) {
        const int a = fy_node(m, "skirt", c, 1), z = fy_node(m, "skirt", c, 2); if (a < 0) break; FyBone *b = &S->x[S->nx]; memset(b, 0, sizeof *b); b->kind = 1; b->up = -1; snprintf(b->name, sizeof b->name, "skirt_%d", c); fy_at(&m->n[a], b->p); if (z >= 0) fy_at(&m->n[z], b->q); else { memcpy(b->q, b->p, 12); b->q[2] -= .2f; } for (int k = 0; k < 3; k++) b->q[k] += z >= 0 ? b->q[k] - b->p[k] : 0;
        float s = 0; for (int k = 0; k < 3; k++) s += (b->p[k] - mid[k]) * (hl[k] - hr[k]) / fmaxf(2 * wide, .01f); b->role = s > .6f * wide ? lt : s < -.6f * wide ? rt : fk_gta("SKEL_Pelvis"); for (int k = 0; k < 2; k++) b->out[k] = b->p[k] - mid[k];
        for (int e = 0; ; e++) { const int n = fy_node(m, "skirt", c, e); if (n < 0) break; col[n] = S->nx; part[n] = e > 1 ? .6f : e ? .35f : 0; } S->nx++;
    }
    if (!S->nx) { free(to); free(col); free(part); return 0; }
    SkW **was = calloc((size_t)S->g.np + 1, sizeof *was); if (!was) abort(); for (int i = 0; i < S->g.np; i++) { const size_t z = ((size_t)S->g.p[i].nv + 1) * sizeof **was; was[i] = malloc(z); if (!was[i]) abort(); memcpy(was[i], S->w[i], z - sizeof **was); } sk_cloth(S, 1);
    S->role = realloc(S->role, ((size_t)m->nn + FY_MAX + 1) * sizeof *S->role); if (!S->role) abort(); for (int i = 0; i < FY_MAX; i++) S->role[m->nn + i] = FK_N + i;      /* juntas a mais: a de numero nn + i e o osso novo i */
    for (int i = 0; i < S->g.np; i++) { for (uint32_t v = 0; v < S->g.p[i].nv; v++) {
        float a[12]; int j[12], n = 0, any = 0; float s = 0; const SkW *w0 = &was[i][v], *w1 = &S->w[i][v]; for (int k = 0; k < 4; k++) if (w0->w[k] > 0 && col[w0->j[k]] >= 0 && part[w0->j[k]] > 0) { a[n] = w0->w[k] * part[w0->j[k]]; s += a[n]; j[n++] = m->nn + col[w0->j[k]]; any = 1; }
        for (int k = 0; k < 4; k++) if (w1->w[k] > 0) { a[n] = w1->w[k] * (1 - s); j[n] = to[w1->j[k]] >= 0 ? m->nn + to[w1->j[k]] : w1->j[k]; any |= to[w1->j[k]] >= 0; n++; } if (!any) continue;
        for (int x = 0; x < n; x++) for (int y = x + 1; y < n; y++) if (j[x] == j[y]) { a[x] += a[y]; a[y] = 0; } fy_top4(&S->w[i][v], a, j, n); } free(was[i]); }
    free(was); free(to); free(col); free(part); return S->nx;
}
/* o cabelo que passa do queixo: cinco colunas de dois elos, de um lado do rosto ao outro por tras. H: a malha do cabelo, no espaco do arquivo */
static int fy_hair(SkSrc *S, SkSrc *H, const uint8_t *face) {
    if (S->nx + FY_HC * FY_HL > FY_MAX) return 0; const FkPose *o = &S->pose; const float *hd = o->p[fk_gta("SKEL_Head")], *l = o->p[fk_gta("SKEL_L_UpperArm")], *r = o->p[fk_gta("SKEL_R_UpperArm")]; const float sl = atan2f(l[1] - r[1], l[0] - r[0]); long n = 0; int hist[200] = {0};
    for (int i = 0; i < H->g.np; i++) if (!face[i]) for (uint32_t v = 0; v < H->g.p[i].nv; v++) { const float d = hd[2] - H->g.p[i].v[v].p[2]; if (d > .02f) { n++; hist[(int)fminf(199, d * 100)]++; } } long k = 0; int far = 199; while (far > 0 && (k += hist[far]) < n / 50) far--; const float top = hd[2] - .02f, len = (float)far / 100 - .02f; if (n < 200 || len < .08f) return 0;
#define FY_AT(P_, C_, T_) do { float a_ = (sl - atan2f((P_)[1] - hd[1], (P_)[0] - hd[0])) * 57.29578f + 90; a_ -= 360 * floorf(a_ / 360); (C_) = fminf(FY_HC - 1, fmaxf(0, (a_ - 70) / 220 * (FY_HC - 1))); (T_) = (top - (P_)[2]) / len * FY_HL; } while (0)      /* angulo desde a frente, pela esquerda */
    for (int c = 0; c < FY_HC; c++) {
        float at[FY_HL + 1][3]; const float an = (70 + 220.f * (float)c / (FY_HC - 1) - 90) / 57.29578f, ox = cosf(sl - an), oy = sinf(sl - an);
        for (int e = 0; e <= FY_HL; e++) { double q[2] = {0}, w = 0; for (int i = 0; i < H->g.np; i++) if (!face[i]) for (uint32_t v = 0; v < H->g.p[i].nv; v++) { const float *p = H->g.p[i].v[v].p; if (p[2] > top + .05f) continue; float cc, t; FY_AT(p, cc, t); const float z = (cc - (float)c) * (cc - (float)c) / .12f + (t - (float)e) * (t - (float)e) / .02f; if (z > 10) continue; const double g = exp(-z); q[0] += g * p[0]; q[1] += g * p[1]; w += g; }
            if (w > .5) { at[e][0] = (float)(q[0] / w); at[e][1] = (float)(q[1] / w); } else if (e) memcpy(at[e], at[e - 1], 8); else { at[e][0] = hd[0] + .09f * ox; at[e][1] = hd[1] + .09f * oy; } at[e][2] = top - len * (float)e / FY_HL; }
        for (int e = 0; e < FY_HL; e++) { FyBone *b = &S->x[S->nx + c * FY_HL + e]; memset(b, 0, sizeof *b); b->kind = 2; snprintf(b->name, sizeof b->name, "hair_%d_%d", c, e); b->role = fk_gta("SKEL_Head"); b->up = e ? S->nx + c * FY_HL + e - 1 : -1; memcpy(b->p, at[e], 12); memcpy(b->q, at[e + 1], 12); b->out[0] = ox; b->out[1] = oy; }
    }
    if (!S->nx) { S->role = realloc(S->role, ((size_t)S->m.nn + FY_MAX + 1) * sizeof *S->role); if (!S->role) abort(); for (int i = 0; i < FY_MAX; i++) S->role[S->m.nn + i] = FK_N + i; } const int b0 = S->m.nn + S->nx;
    for (int i = 0; i < H->g.np; i++) if (!face[i]) for (uint32_t v = 0; v < H->g.p[i].nv; v++) {
        float c, t; FY_AT(H->g.p[i].v[v].p, c, t); const float in = .65f * sk_ramp(0, .9f, t); const SkW was = H->w[i][v]; const int c0 = (int)fminf(c, FY_HC - 2); const float f = sk_ramp(.1f, .9f, c - (float)c0), h = sk_ramp(.6f, 1.4f, t), g[4] = {in * (1 - f) * (1 - h), in * (1 - f) * h, in * f * (1 - h), in * f * h}; const int u[4] = {b0 + c0 * FY_HL, b0 + c0 * FY_HL + 1, b0 + (c0 + 1) * FY_HL, b0 + (c0 + 1) * FY_HL + 1}; float a[8]; int j[8]; for (int k = 0; k < 4; k++) { a[k] = g[k]; j[k] = u[k]; a[4 + k] = (1 - in) * was.w[k]; j[4 + k] = was.j[k]; } fy_top4(&H->w[i][v], a, j, 8); }
#undef FY_AT
    S->nx += FY_HC * FY_HL; return 1;
}
/* depois do corpo de pe: os ossos novos entram no esqueleto, x ao longo do pano e y para fora do corpo, que e o lado para onde ele pode abrir */
static void fy_skel(SkSrc *S, FvSkel *k, int *at) {
    for (int i = 0; i < S->nx; i++) {
        FyBone *b = &S->x[i]; float d[3]; const float back[3] = {0, -1, 0}; for (int c = 0; c < 3; c++) d[c] = b->q[c] - b->p[c]; fk_axes(&b->w, d, b->kind ? b->out : back, 0); memcpy(b->w.t, b->p, 12);
        FvBone *n = &k->b[k->n]; memset(n, 0, sizeof *n); snprintf(n->name, sizeof n->name, "%s", b->name); n->parent = b->up >= 0 ? at[FK_N + b->up] : at[b->role]; n->tag = fv_tag(b->name); n->flags = 7; n->w = b->w; n->l = fx_rel(&n->w, &k->b[n->parent].w); k->b[n->parent].flags |= 0x1000; at[FK_N + i] = k->n++;
    }
}
/* a mola de um osso, 160 bytes: para o lugar e depois para o giro, rigidez, freio, minimo e maximo por eixo; direcao do osso; peso; numero do osso */
static void fy_spring(const FyBone *b, uint8_t *o) {
    const float G = 3.14159265f / 180, s = FY_KIND[b->kind].hard, d = .7f * sqrtf(s), in = -FY_KIND[b->kind].in * G, up = FY_KIND[b->kind].away * G, sd = FY_KIND[b->kind].side * G; const int far = b->up >= 0;      /* do segundo elo em diante abre menos: o giro soma */
    const float V[10][3] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {s, s, s}, {d, d, d}, {-.05f, -sd, far ? in / 3 : in}, {.05f, sd, far ? up * .45f : up}, {1, 0, 0}, {0, 0, -9.81f}}; memset(o, 0, 160); for (int i = 0; i < 10; i++) memcpy(o + 16 * i, V[i], 12); const int t = fv_tag(b->name); o[0x9C] = (uint8_t)t; o[0x9D] = (uint8_t)(t >> 8);
}
static uint32_t fy_crc(uint32_t c, uint32_t v) { c = ~c; for (int i = 0; i < 4; i++) { c ^= v >> 8 * i & 255; for (int k = 0; k < 8; k++) c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1))); } return ~c; }
static size_t fy_save(const char *path, const char *name, const FyBone *x, int n, char *err, size_t cap) {      /* um dicionario com um programa: uma mola por osso e o fim */
    FrOut r = {0}; const int d = fr_new(&r, 0x40, 0), e = fr_new(&r, 0x90, 0), hs = fr_new(&r, 4, 0), ls = fr_new(&r, 8, 0), sl = fr_new(&r, 8, 0), st = fr_new(&r, 16 + 177 * (size_t)n + 1, 0), tr = fr_new(&r, 8 * (size_t)n, 0), sp = fr_new(&r, 160 * (size_t)n, 0); uint32_t sig = 0; char nm[80]; snprintf(nm, sizeof nm, "pack:/%s.expr", name);
    fr_head(&r, d, 0x40573540); fr_u32(&r, d, 0x18, 1); fr_list(&r, d, 0x20, hs, 0, 1); fr_list(&r, d, 0x30, ls, 0, 1); fr_u32(&r, hs, 0, fr_hash(name)); fr_ptr(&r, ls, 0, e, 0); fr_ptr(&r, sl, 0, st, 0);
    fr_u32(&r, st, 0, fr_hash(name)); fr_u32(&r, st, 4, (uint32_t)(176 * n)); fr_u16(&r, st, 12, (unsigned)n + 1); fr_u16(&r, st, 14, 1);
    for (int i = 0; i < n; i++) {      /* as pistas que o programa escreve: giro (1, quaternio) e lugar (0, vetor) de cada osso; a assinatura e a conta delas nesta ordem */
        uint8_t b[160]; fy_spring(&x[i], b); const unsigned t = (unsigned)fv_tag(x[i].name); const size_t o = 16 + 176 * (size_t)i; fr_put(&r, sp, 160 * (size_t)i, b, 160); fr_put(&r, st, o, b, 160); fr_u32(&r, st, o + 160, (uint32_t)(2 * i)); fr_u32(&r, st, o + 164, (uint32_t)(2 * i + 1)); fr_u8(&r, st, 16 + 176 * (size_t)n + (size_t)i, 0x0E);
        fr_u16(&r, tr, 8 * (size_t)i, t); fr_u8(&r, tr, 8 * (size_t)i + 2, 1); fr_u8(&r, tr, 8 * (size_t)i + 3, 1); fr_u16(&r, tr, 8 * (size_t)i + 4, t); sig = fy_crc(fy_crc(sig, 1u << 16 | t), t);
    }
    fr_head(&r, e, 0x405A3548); fr_list(&r, e, 0x20, sl, 0, 1); fr_list(&r, e, 0x30, tr, 0, 2 * n); fr_list(&r, e, 0x40, sp, 0, n); fr_ptr(&r, e, 0x60, fr_str(&r, nm), 0); fr_u16(&r, e, 0x68, (unsigned)strlen(nm)); fr_u16(&r, e, 0x6A, (unsigned)strlen(nm) + 1); fr_u32(&r, e, 0x70, 1); fr_u32(&r, e, 0x74, sig); fr_u32(&r, e, 0x78, (uint32_t)(16 + 177 * n + 1)); fr_u32(&r, e, 0x7C, 2);
    const size_t z = fr_save(&r, 25, path, err, cap); fr_free(&r); return z;
}
/* le de volta: contas, assinatura, limites, e se cada osso com mola existe no esqueleto (tags, nt) */
static void fy_check(const char *path, const char *what, const int *tags, int nt, FvSay *s) {
    FrIn r; char er[200]; if (!fi_open(path, &r, er, sizeof er)) { fv_say(s, 2, "%s %s", what, er); return; } const uint8_t *d = fi_at(&r, FR_SYS, 0x40), *l = d ? fi_at(&r, fi_u64(d + 0x30), 8) : NULL, *e = l ? fi_at(&r, fi_u64(l), 0x90) : NULL; const int n = e ? (int)fi_u16(e + 0x48) : 0; const uint8_t *q = n ? fi_at(&r, fi_u64(e + 0x20), 8) : NULL, *st = q ? fi_at(&r, fi_u64(q), 16 + 177 * (size_t)n + 1) : NULL, *sp = n ? fi_at(&r, fi_u64(e + 0x40), 160 * (size_t)n) : NULL, *tr = n ? fi_at(&r, fi_u64(e + 0x30), 8 * (size_t)n) : NULL;
    if (!st || !sp || !tr || fi_u16(e + 0x38) != 2 * n || sg_u32(st + 4) != (uint32_t)(176 * n) || fi_u16(st + 12) != n + 1 || sg_u32(e + 0x78) < (uint32_t)(16 + 177 * n + 1)) { fv_say(s, 2, "%s: the springs are damaged", what); fi_free(&r); return; } uint32_t sig = 0; int lost = 0, odd = 0;
    for (int i = 0; i < n; i++) { const uint8_t *b = sp + 160 * i; const uint32_t t = fi_u16(b + 0x9C); int has = 0; for (int k = 0; k < nt; k++) has |= tags[k] == (int)t; lost += !has; odd += memcmp(b, st + 16 + 176 * i, 160) != 0 || fi_u16(tr + 8 * i) != t; for (int k = 0; k < 3; k++) odd += !(fi_f(b + 0x60 + 4 * k) <= 0 && fi_f(b + 0x70 + 4 * k) >= 0 && fi_f(b + 0x40 + 4 * k) > 0); sig = fy_crc(fy_crc(sig, 1u << 16 | t), t); }
    if (lost) fv_say(s, 2, "%s: %d springs on bones that the skeleton does not have", what, lost); if (odd) fv_say(s, 2, "%s: %d springs do not agree with the program", what, odd); if (sig != sg_u32(e + 0x74)) fv_say(s, 2, "%s: the signature is wrong", what); fi_free(&r);
}
