/* ---------- studio/fivem/skin.c: um .glb com pele (pessoa ou roupa) no esqueleto do jogo ----------
 * Le a malha na pose em que o arquivo a mostra, acha qual osso do jogo cada junta e (fk_role), vira o corpo para +Y com a bacia na origem e,
 * para roupa, leva cada ponto do nosso corpo para o do jogo: um movimento por osso (lugar, direcao e tamanho dele), misturado pelos pesos. */
typedef struct { float w[4]; int j[4]; } SkW;      /* j: no do .glb; w somam 1; tudo zero = malha sem pele */
enum { FY_MAX = 30 };      /* ossos a mais, os que balancam (yed.c): 98 + 30 = 128, o teto que o resto do exportador usa */
typedef struct { char name[24]; int role, up, kind; float p[3], q[3], out[3]; FvXf w; } FyBone;      /* role: osso do jogo que o segura; up: outro destes, ou -1; p, q: comeco e fim; out: para fora do corpo; kind: 0 capa, 1 saia, 2 cabelo */
typedef struct { FvSrc g; SkW **w; FvModel m; int *role; int skinned, native; FkPose pose; float ground; FyBone x[FY_MAX]; int nx; } SkSrc;      /* role: osso do jogo de cada no; native: o arquivo ja usa os ossos do jogo */
static void sk_free(SkSrc *s) { for (int i = 0; s->w && i < s->g.np; i++) free(s->w[i]); free(s->w); free(s->role); fs_free(&s->g); fv_free(&s->m); memset(s, 0, sizeof *s); }
static int sk_load(const char *path, SkSrc *S, FvSay *s) {
    memset(S, 0, sizeof *S); FvModel *m = &S->m; FvSrc *g = &S->g; if (!fv_load(path, m, s)) return 0;
    size_t n; char *f = stu_slurp(path, &n), er[200] = ""; if (!f) return 0; const size_t jn = sg_u32((const uint8_t *)f + 12); StJ *r = sj_parse(f + 20, jn, er, sizeof er); const uint8_t *bin = 28 + jn <= n ? (const uint8_t *)f + 28 + jn : NULL; const size_t nb = bin ? n - 28 - jn : 0;
    fs_mats(r, g, 0); StGlb e; memset(&e, 0, sizeof e); int more = 0; const int nn = m->nn;
    const StJ *im = sj_get(r, "images"); g->nim = (int)sj_len(im); g->im = calloc((size_t)g->nim + 1, sizeof *g->im); if (!g->im) abort();
    for (int i = 0; i < g->nim; i++) { const StJ *v = sj_at(sj_get(r, "bufferViews"), (long)sj_d(sj_at(im, i), "bufferView", -1)); const double o = sj_d(v, "byteOffset", 0), l = sj_d(v, "byteLength", 0); if (v && o >= 0 && l > 0 && o + l <= (double)nb) { g->im[i].f = malloc((size_t)l); if (!g->im[i].f) abort(); memcpy(g->im[i].f, bin + (size_t)o, (size_t)l); g->im[i].n = (size_t)l; } }
    for (int i = 0; i < nn; i++) {
        if (m->n[i].mesh < 0) continue; const StJ *no = sj_at(sj_get(r, "nodes"), i), *sk = sj_get(no, "skin") ? sj_at(sj_get(r, "skins"), (long)sj_d(no, "skin", -1)) : NULL, *js = sj_get(sk, "joints"); const int nj = (int)sj_len(js); double (*A)[16] = calloc((size_t)nj + 1, sizeof *A); int *J = calloc((size_t)nj + 1, sizeof *J); if (!A || !J) abort(); StAcc B; const int hb = sk && sg_acc(&e, r, bin, nb, sj_get(sk, "inverseBindMatrices"), "inverseBindMatrices", &B) && B.type == 16 && B.n >= nj;
        for (int j = 0; j < nj; j++) { J[j] = (int)sj_at(js, j)->n; if (J[j] < 0 || J[j] >= nn) { fv_say(s, 2, "%s: the joint %d does not exist", m->n[i].name, j); J[j] = 0; } double v[16]; for (int k = 0; k < 16; k++) v[k] = hb ? sg_val(&B, j, k) : k % 5 == 0; fv_mul(m->n[J[j]].m, v, A[j]); }
        const StJ *ps = sj_get(sj_at(sj_get(r, "meshes"), m->n[i].mesh), "primitives");
        for (const StJ *q = ps ? ps->kid : NULL; q; q = q->next) {
            const StJ *at = sj_get(q, "attributes"); StAcc P, N, U, I, W, K; if (sj_d(q, "mode", 4) != 4) { fv_say(s, 1, "%s: a primitive that is not triangles was left out", m->n[i].name); continue; } if (!sg_acc(&e, r, bin, nb, sj_get(at, "POSITION"), "POSITION", &P) || P.type != 3) continue;
            const int hn = sg_acc(&e, r, bin, nb, sj_get(at, "NORMAL"), "NORMAL", &N) && N.n == P.n && N.type == 3, hu = sg_acc(&e, r, bin, nb, sj_get(at, "TEXCOORD_0"), "TEXCOORD_0", &U) && U.n == P.n && U.type == 2, hi = sj_get(q, "indices") && sg_acc(&e, r, bin, nb, sj_get(q, "indices"), "indices", &I); if (sj_get(q, "indices") && !hi) continue;
            const int hw = nj && sg_acc(&e, r, bin, nb, sj_get(at, "WEIGHTS_0"), "WEIGHTS_0", &W) && W.n == P.n && W.type == 4 && sg_acc(&e, r, bin, nb, sj_get(at, "JOINTS_0"), "JOINTS_0", &K) && K.n == P.n && K.type == 4; more += hw && sj_get(at, "JOINTS_1");
            if (g->np == g->cp) { g->cp = g->cp * 2 + 32; g->p = realloc(g->p, (size_t)g->cp * sizeof *g->p); S->w = realloc(S->w, (size_t)g->cp * sizeof *S->w); if (!g->p || !S->w) abort(); }
            FvPrim *o = &g->p[g->np]; memset(o, 0, sizeof *o); o->mat = (int)sj_d(q, "material", 0); if (o->mat < 0 || o->mat >= g->nm) o->mat = 0; o->node = i; o->uv = hu; o->nv = (uint32_t)P.n; o->ni = (uint32_t)((hi ? I.n : P.n) / 3 * 3); o->v = calloc((size_t)o->nv + 1, sizeof *o->v); o->ix = malloc(((size_t)o->ni + 1) * 4); SkW *w = calloc((size_t)o->nv + 1, sizeof *w); if (!o->v || !o->ix || !w) abort(); int flip = 0, loose = 0; S->skinned |= hw;
            for (uint32_t v = 0; v < o->nv; v++) {
                double M[16] = {0}, sum = 0; if (hw) { double x[4]; for (int c = 0; c < 4; c++) { x[c] = fmax(0, sg_val(&W, v, c)); const int j = (int)sg_val(&K, v, c); if (j < 0 || j >= nj) x[c] = 0; sum += x[c]; } if (sum > 1e-6) for (int c = 0; c < 4; c++) if (x[c] > 0) { const int j = (int)sg_val(&K, v, c); w[v].w[c] = (float)(x[c] / sum); w[v].j[c] = J[j]; for (int k = 0; k < 16; k++) M[k] += x[c] / sum * A[j][k]; } else {} else loose++; }
                if (sum <= 1e-6) { memcpy(M, m->n[i].m, sizeof M); if (hw) { w[v].w[0] = 1; w[v].j[0] = J[0]; } }
                double a[3], b[3]; for (int c = 0; c < 3; c++) a[c] = sg_val(&P, v, c); for (int c = 0; c < 3; c++) b[c] = M[c] * a[0] + M[4 + c] * a[1] + M[8 + c] * a[2] + M[12 + c]; FvVx *x = &o->v[v]; x->p[0] = (float)b[0]; x->p[1] = (float)-b[2]; x->p[2] = (float)b[1];
                const double C[3][3] = {{M[5] * M[10] - M[6] * M[9], M[6] * M[8] - M[4] * M[10], M[4] * M[9] - M[5] * M[8]}, {M[9] * M[2] - M[10] * M[1], M[10] * M[0] - M[8] * M[2], M[8] * M[1] - M[9] * M[0]}, {M[1] * M[6] - M[2] * M[5], M[2] * M[4] - M[0] * M[6], M[0] * M[5] - M[1] * M[4]}}; if (!v) flip = M[0] * C[0][0] + M[1] * C[0][1] + M[2] * C[0][2] < 0;
                if (hn) { for (int c = 0; c < 3; c++) a[c] = sg_val(&N, v, c); for (int c = 0; c < 3; c++) b[c] = (C[0][c] * a[0] + C[1][c] * a[1] + C[2][c] * a[2]) * (flip ? -1 : 1); x->n[0] = (float)b[0]; x->n[1] = (float)-b[2]; x->n[2] = (float)b[1]; } if (hu) { x->uv[0] = (float)sg_val(&U, v, 0); x->uv[1] = (float)sg_val(&U, v, 1); }
            }
            uint32_t k = 0; for (uint32_t t = 0; t + 2 < o->ni; t += 3) { uint32_t a[3]; for (int c = 0; c < 3; c++) a[c] = hi ? (uint32_t)sg_val(&I, t + (uint32_t)c, 0) : t + (uint32_t)c; if (a[0] >= o->nv || a[1] >= o->nv || a[2] >= o->nv || a[0] == a[1] || a[1] == a[2] || a[0] == a[2]) continue; o->ix[k] = a[0]; o->ix[k + 1] = a[flip ? 2 : 1]; o->ix[k + 2] = a[flip ? 1 : 2]; k += 3; } o->ni = k;
            if (!k) { free(o->v); free(o->ix); free(w); continue; } if (!hn) fs_normals(o); for (uint32_t v = 0; v < o->nv; v++) if (f3_norm(o->v[v].n) < 1e-12f) { o->v[v].n[0] = o->v[v].n[1] = 0; o->v[v].n[2] = 1; } if (loose) fv_say(s, 1, "%s: %d points without weights went to the first joint", m->n[i].name, loose);
            fs_tangents(o); S->w[g->np++] = w;
        }
        free(A); free(J);
    }
    if (more) fv_say(s, 1, "more than 4 bones per point: only the first 4 are used, which is the limit of the game"); for (int i = 0; i < e.nerr && i < 8; i++) fv_say(s, 2, "%s", e.err[i]);
    sj_free(r); free(f); return !e.nerr;
}
/* juntas -> ossos do jogo, e as posicoes delas (ainda no espaco do arquivo). Devolve quantos ossos do corpo achou */
static int sk_roles(SkSrc *S) {
    const FvModel *m = &S->m; const int nn = m->nn, s0 = fk_gta("SKEL_Spine0"); S->role = malloc(((size_t)nn + 1) * sizeof *S->role); if (!S->role) abort(); int sp[16], ns = 0, found = 0; FkPose *o = &S->pose; memset(o, 0, sizeof *o);
    for (int i = 0; i < nn; i++) { int k = S->role[i] = m->n[i].mesh < 0 && m->n[i].name[0] ? fk_role(m->n[i].name) : -1; if (k == FK_SPINE && ns < 16) { int d = 0, p = i, left = FV_NODES; while (p >= 0 && left--) { p = m->n[p].parent; d++; } int at = ns++; while (at > 0) { int e = 0, q = sp[at - 1]; left = FV_NODES; while (q >= 0 && left--) { q = m->n[q].parent; e++; } if (e <= d) break; sp[at] = sp[at - 1]; at--; } sp[at] = i; } else if (k == FK_SPINE) S->role[i] = -1; }
    for (int i = 0; i < ns; i++) S->role[sp[i]] = s0 + (ns == 1 ? 3 : (int)(i * 3.f / (float)(ns - 1) + .5f));
    for (int i = 0; i < nn; i++) { const int k = S->role[i]; if (k < 0) continue; S->native |= !strncasecmp(m->n[i].name, "SKEL_", 5); if (o->has[k]) continue; o->has[k] = 1; found += !strncmp(FK_GTA[k].n, "SKEL_", 5); o->p[k][0] = (float)m->n[i].at[0]; o->p[k][1] = (float)-m->n[i].at[2]; o->p[k][2] = (float)m->n[i].at[1]; }
    const int pel = fk_gta("SKEL_Pelvis"), root = 0; int any = 0; for (int i = 0; i < nn; i++) any |= S->role[i] >= 0;      /* o resto vai com o antepassado mais perto que tem lugar */
    for (int i = 0; i < nn; i++) { int p = i, left = FV_NODES; while (p >= 0 && S->role[p] < 0 && left--) p = m->n[p].parent; if (S->role[i] < 0 && p >= 0) S->role[i] = -2 - S->role[p]; } for (int i = 0; i < nn; i++) { if (S->role[i] <= -2) S->role[i] = -2 - S->role[i]; if (any && (S->role[i] < 0 || S->role[i] == root)) S->role[i] = pel; }
    return found;
}
/* o jogo nao move os ossos de pano (cape_c_e, skirt_c_e: body/wear_swing.c): la a capa e a saia seguem o tronco e as pernas, conforme a altura do ponto.
 * Devolve quantos pontos mudaram */
static float sk_ramp(float a, float b, float x) { x = fminf(1, fmaxf(0, (x - a) / (b - a))); return x * x * (3 - 2 * x); }
static long sk_cloth(SkSrc *S, int skirt) {      /* skirt: so a saia; a capa fica nos ossos dela */
    const FvModel *m = &S->m; const FkPose *o = &S->pose; static const char *const N[] = {"SKEL_Pelvis", "SKEL_L_Thigh", "SKEL_R_Thigh", "SKEL_L_Calf", "SKEL_R_Calf", "SKEL_Spine3"}; int nd[6]; uint8_t *kind = calloc((size_t)m->nn + 1, 1); if (!kind) abort(); int any = 0; long n = 0;
    for (int i = 0; i < m->nn; i++) any |= kind[i] = !strncmp(m->n[i].name, "skirt_", 6) ? 1 : !skirt && !strncmp(m->n[i].name, "cape_", 5) ? 2 : 0; for (int k = 0; k < 6; k++) { nd[k] = -1; for (int i = 0; i < m->nn && nd[k] < 0; i++) if (!kind[i] && S->role[i] == fk_gta(N[k])) nd[k] = i; if (nd[k] < 0) any = 0; } if (!any) { free(kind); return 0; }
    const float *hl = o->p[fk_gta(N[1])], *hr = o->p[fk_gta(N[2])]; const float hip = hl[2], kn = o->p[fk_gta(N[3])][2], top = o->p[fk_gta(N[5])][2], mid = (hl[0] + hr[0]) / 2, sg = hl[0] > hr[0] ? 1.f : -1.f;
    for (int i = 0; i < S->g.np; i++) for (uint32_t v = 0; v < S->g.p[i].nv; v++) {
        SkW *w = &S->w[i][v]; float c[2] = {0}, a[6] = {0}, bw[10]; int bj[10], nb = 0; for (int k = 0; k < 4; k++) if (w->w[k] > 0) { const int q = kind[w->j[k]]; if (q) c[q - 1] += w->w[k]; else { bj[nb] = w->j[k]; bw[nb++] = w->w[k]; } } if (c[0] + c[1] <= 0) continue; n++;
        const float x = (S->g.p[i].v[v].p[0] - mid) * sg, z = S->g.p[i].v[v].p[2], L = sk_ramp(-.09f, .09f, x); float leg = sk_ramp(hip + .10f, hip - .12f, z), low = .72f * sk_ramp(kn + .10f, kn - .20f, z); a[0] = c[0] * (1 - leg); a[1] = c[0] * leg * L * (1 - low); a[2] = c[0] * leg * (1 - L) * (1 - low); a[3] = c[0] * leg * L * low; a[4] = c[0] * leg * (1 - L) * low;
        const float LC = sk_ramp(-.18f, .18f, x), d = sk_ramp(top - .05f, hip, z), e = .6f * sk_ramp(hip, kn, z); a[5] += c[1] * (1 - d); a[0] += c[1] * d * (1 - e); a[1] += c[1] * d * e * LC; a[2] += c[1] * d * e * (1 - LC);
        for (int k = 0; k < 6; k++) if (a[k] > 0) { int q = 0; while (q < nb && bj[q] != nd[k]) q++; if (q == nb) { bj[nb] = nd[k]; bw[nb++] = a[k]; } else bw[q] += a[k]; }
        float sum = 0; memset(w, 0, sizeof *w); for (int k = 0; k < 4; k++) { int b = 0; for (int q = 1; q < nb; q++) if (bw[q] > bw[b]) b = q; if (bw[b] <= 0) break; w->j[k] = bj[b]; w->w[k] = bw[b]; sum += bw[b]; bw[b] = 0; } for (int k = 0; k < 4; k++) w->w[k] /= sum;
    }
    free(kind); return n;
}
/* corpo de pe, frente +Y, bacia na origem. need: juntas sem as quais nao ha pessoa */
static int sk_stand(SkSrc *S, const char *what, FvSay *s) {
    static const char *const NEED[] = {"SKEL_Pelvis", "SKEL_Head", "SKEL_L_Thigh", "SKEL_R_Thigh", "SKEL_L_Calf", "SKEL_R_Calf", "SKEL_L_Foot", "SKEL_R_Foot", "SKEL_L_UpperArm", "SKEL_R_UpperArm", "SKEL_L_Forearm", "SKEL_R_Forearm", "SKEL_L_Hand", "SKEL_R_Hand"}; FkPose *o = &S->pose; StB b = {0}; for (size_t i = 0; i < sizeof NEED / sizeof *NEED; i++) if (!o->has[fk_gta(NEED[i])]) sb_f(&b, " %s", NEED[i]);
    int spine = 0; for (int i = 0; i < 4; i++) spine |= o->has[fk_gta("SKEL_Spine0") + i]; if (!spine) sb_s(&b, " SKEL_Spine0"); if (b.n) { fv_say(s, 2, "%s: no joint for:%s (names understood: pelvis, spine_1, chest, thigh_L, shin_L, upper_arm_L, forearm_L, hand_L... and those of UE, VRM, Mixamo and the game)", what, b.p); free(b.p); return 0; }
#define SP(N_) o->p[fk_gta(N_)]
    float l[2], c[3]; memcpy(c, SP("SKEL_Pelvis"), 12); for (int k = 0; k < 2; k++) l[k] = SP("SKEL_L_Thigh")[k] - SP("SKEL_R_Thigh")[k] + SP("SKEL_L_UpperArm")[k] - SP("SKEL_R_UpperArm")[k]; const float ln = sqrtf(l[0] * l[0] + l[1] * l[1]), hh = SP("SKEL_Head")[2] - SP("SKEL_L_Foot")[2];
    if (ln < .05f || hh < 2 * fabsf(SP("SKEL_Head")[0] - c[0]) || SP("SKEL_Head")[2] < c[2] || SP("SKEL_L_Foot")[2] > c[2]) { fv_say(s, 2, "%s: the body is not standing with Y up", what); return 0; } if (hh < .8f || hh > 2.6f) { fv_say(s, 2, "%s: %.2f m from foot to head: the model must be a person in metres", what, hh); return 0; }
    double a = atan2(l[1], l[0]); const double q = floor(a / 1.5707963267948966 + .5) * 1.5707963267948966; if (fabs(a - q) < .17) a = q; a = 3.141592653589793 - a; const float ca = (float)cos(a), sa = (float)sin(a); float lo = 1e9f;
#define TURN(V_) do { const float x_ = (V_)[0], y_ = (V_)[1]; (V_)[0] = ca * x_ - sa * y_; (V_)[1] = sa * x_ + ca * y_; } while (0)
    for (int i = 0; i < FK_N; i++) if (o->has[i]) { for (int k = 0; k < 3; k++) o->p[i][k] -= c[k]; TURN(o->p[i]); }
    for (int i = 0; i < S->nx; i++) { FyBone *x = &S->x[i]; for (int k = 0; k < 3; k++) { x->p[k] -= c[k]; x->q[k] -= c[k]; } TURN(x->p); TURN(x->q); TURN(x->out); }
    for (int i = 0; i < S->g.np; i++) for (uint32_t v = 0; v < S->g.p[i].nv; v++) { FvVx *x = &S->g.p[i].v[v]; for (int k = 0; k < 3; k++) x->p[k] -= c[k]; TURN(x->p); TURN(x->n); TURN(x->t); lo = fminf(lo, x->p[2]); }
    S->ground = lo; for (int r = 0; r < 2; r++) { const int f = fk_side("SKEL_%c_Foot", r); if (o->has[f + 1] && o->p[f + 1][1] < o->p[f][1]) { fv_say(s, 2, "%s: the toes point backwards: left and right are swapped in the names", what); return 0; } }
#undef TURN
#undef SP
    fk_pose(o); return 1;
}
/* leva a malha e os pesos do corpo S para o corpo to */
static void sk_fit(SkSrc *S, const FkPose *to, FvSay *s) {
    const FkPose *a = &S->pose; float K[FK_N][3]; const int nk = fk_gta("SKEL_Neck_1"), lf = fk_gta("SKEL_L_Foot"), lu = fk_gta("SKEL_L_UpperArm"), ru = fk_gta("SKEL_R_UpperArm"), s0 = fk_gta("SKEL_Spine0"); const float g = (to->p[nk][2] - to->p[lf][2]) / (a->p[nk][2] - a->p[lf][2]), sh = fmaxf(.75f, fminf(1.35f, fk_len(to->p[lu], to->p[ru]) / fk_len(a->p[lu], a->p[ru])));
    for (int i = 0; i < FK_N; i++) K[i][0] = K[i][1] = K[i][2] = g; for (int i = 0; i < 4; i++) { K[s0 + i][0] = fk_len(to->p[s0 + i], i < 3 ? to->p[s0 + i + 1] : to->p[nk]) / fmaxf(.01f, fk_len(a->p[s0 + i], i < 3 ? a->p[s0 + i + 1] : a->p[nk])); K[s0 + i][2] = g + (sh - g) * (float)(i + 1) / 4; }
    for (int r = 0; r < 2; r++) { const int c[] = {fk_side("SKEL_%c_Clavicle", r), fk_side("SKEL_%c_UpperArm", r), fk_side("SKEL_%c_Forearm", r), fk_side("SKEL_%c_Thigh", r), fk_side("SKEL_%c_Calf", r)}; for (int i = 0; i < 5; i++) K[c[i]][0] = fk_len(to->p[c[i]], to->p[c[i] + 1]) / fmaxf(.01f, fk_len(a->p[c[i]], a->p[c[i] + 1])); }
    float far = 0; for (int i = 0; i < FK_N; i++) if (a->has[i] == 1) far = fmaxf(far, fk_len(a->p[i], to->p[i]));
    for (int i = 0; i < S->g.np; i++) {
        FvPrim *p = &S->g.p[i]; for (uint32_t v = 0; v < p->nv; v++) {
            const SkW *w = &S->w[i][v]; FvVx *x = &p->v[v]; float o[3] = {0}, n[3] = {0}, t[3] = {0}, sum = 0;
            for (int c = 0; c < 4; c++) if (w->w[c] > 0) { const int b = S->role[w->j[c]]; const FvXf *A = &a->w[b], *D = &to->w[b]; float q[3], u[3], z[3]; fx_inv(A, x->p, q); fx_inv_dir(A, x->n, u); fx_inv_dir(A, x->t, z); sum += w->w[c]; for (int k = 0; k < 3; k++) { o[k] += w->w[c] * D->t[k]; for (int e = 0; e < 3; e++) { o[k] += w->w[c] * K[b][e] * q[e] * D->r[e][k]; n[k] += w->w[c] * u[e] * D->r[e][k]; t[k] += w->w[c] * z[e] * D->r[e][k]; } } }
            if (sum <= 0) continue; memcpy(x->p, o, 12); if (f3_norm(n) > 1e-6f) memcpy(x->n, n, 12); const float d = f3_dot(x->n, t); for (int k = 0; k < 3; k++) t[k] -= d * x->n[k]; if (f3_norm(t) > 1e-6f) memcpy(x->t, t, 12);
        }
    }
    fv_say(s, 0, "moved to the body of the game: size x %.3f, shoulders x %.3f, the farthest joint moved %.1f cm", g, sh, 100 * far); S->pose = *to;
}
/* os 4 ossos de um ponto como o arquivo guarda: pesos e depois lugares na lista, somando 255. O mais forte fica no terceiro lugar */
static int sk_pack(const SkSrc *S, int p, uint32_t v, const int *at, int one, uint8_t *o) {
    const int nb = FK_N + S->nx; float b[FK_N + FY_MAX] = {0}; const SkW *w = &S->w[p][v]; if (one >= 0) b[one] = 1; else for (int c = 0; c < 4; c++) if (w->w[c] > 0) { int r = S->role[w->j[c]]; while (at && at[r] < 0) r = FK_GTA[r].up; b[r] += w->w[c]; }
    static const int SL[4] = {2, 1, 0, 3}; int left = 255, top = 0, ix[4], q[4]; memset(o, 0, 8); for (int c = 0; c < 4; c++) { int m = 0; for (int i = 1; i < nb; i++) if (b[i] > b[m]) m = i; ix[c] = m; q[c] = b[m] > 0 ? (int)(b[m] * 255 + .5f) : 0; if (!c) top = m; b[m] = 0; } if (!q[0]) q[0] = 255;
    int sum = 0; for (int c = 0; c < 4; c++) sum += q[c]; for (int c = 1; c < 4; c++) { q[c] = q[c] * 255 / sum; left -= q[c]; } q[0] = left; for (int c = 0; c < 4; c++) { o[SL[c]] = (uint8_t)q[c]; o[4 + SL[c]] = (uint8_t)(q[c] ? at ? at[ix[c]] : ix[c] : 0); } return top < FK_N ? top : S->x[top - FK_N].role;
}
/* onde as juntas do corpo do jogo estao: um .json {"SKEL_L_Hand": [x, y, z]} em metros no espaco do ped, ou um .glb com os ossos dele */
static int sk_target(const char *path, FkPose *o, FvSay *s) {
    fk_rest(o); if (!path) { fk_pose(o); return 1; } const size_t n = strlen(path);
    if (n > 4 && !strcmp(path + n - 4, ".glb")) { SkSrc t; if (!sk_load(path, &t, s)) { sk_free(&t); return 0; } sk_roles(&t); if (!t.native) fv_say(s, 1, "%s does not use the bone names of the game (SKEL_...): it is taken as a body anyway", path); const int ok = sk_stand(&t, path, s); if (ok) *o = t.pose; sk_free(&t); return ok; }
    size_t z; char *f = stu_slurp(path, &z), er[200] = ""; StJ *j = f ? sj_parse(f, z, er, sizeof er) : NULL; free(f); if (!j || j->t != SJ_OBJ) { fv_say(s, 2, "%s: %s", path, er[0] ? er : "it must be {\"SKEL_L_Hand\": [x, y, z], ...}"); sj_free(j); return 0; } int k = 0;
    for (int i = 0; i < FK_N; i++) { const StJ *v = sj_get(j, FK_GTA[i].n); if (!v) continue; if (sj_len(v) != 3) { fv_say(s, 2, "%s: %s must be three numbers", path, FK_GTA[i].n); continue; } fs_nums(v, o->p[i], 3); for (int a = 0; a < 3; a++) if (!(fabsf(o->p[i][a]) < 3)) { fv_say(s, 2, "%s: %s is out of the body", path, FK_GTA[i].n); o->p[i][a] = 0; } o->has[i] = 1; k++; }
    sj_free(j); if (!k) fv_say(s, 2, "%s names no bone of the game (SKEL_...)", path); else fv_say(s, 0, "body of the game: %d joints from %s, the others estimated", k, path); fk_pose(o); return !s->bad;
}
