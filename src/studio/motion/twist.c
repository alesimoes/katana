/* ---------- studio/motion/twist.c: ossos auxiliares que guardam o volume do braco e do joelho (docs/studio/motion.md, Skin of the arm) ----------
 * A pele mistura matrizes (e o que Godot, Unreal, FiveM e o navegador fazem). Entre dois ossos que giram muito um contra o outro ela encolhe: dobra de 90 graus perde 30% da
 * volta, e torcao de 120 perde metade, a "embalagem de bala". E o osso do antebraco girava inteiro com a palma, levando a dobra do cotovelo para o lado: o braco parecia quebrado.
 * Aqui entra osso no meio, com nome, pai e trilha comuns, entao qualquer programa que toca o clipe mostra certo:
 *   shoulder_twist   no ombro, filho da clavicula: metade da abertura do braco            elbow_twist, knee_twist   metade da dobra
 *   upper_arm_twist_1, _2   no umero: a abertura inteira com pouca e com meia torcao      forearm_twist_1, _2       40% e 85% do giro da palma; o cotovelo so dobra
 * "twist" no nome: o FiveM ignora o osso e junta o peso dele ao pai (fivem/bones.c). Quem ja tem os ossos recebe os pesos de novo, sem somar */
enum { MVT_SHO, MVT_UP1, MVT_UP2, MVT_ELB, MVT_FO1, MVT_FO2, MVT_KNE, MVT_N };
static const struct { const char *name; int parent, at; double t; } MVT_B[MVT_N] = {      /* parent, at: osso do lado esquerdo; t: onde fica, do osso at ao seguinte */
    {"shoulder_twist", SH_LSHO, SH_LUA, 0}, {"upper_arm_twist_1", SH_LUA, SH_LUA, 0}, {"upper_arm_twist_2", SH_LUA, SH_LUA, 0.35}, {"elbow_twist", SH_LUA, SH_LLA, 0}, {"forearm_twist_1", SH_LLA, SH_LLA, 0.5}, {"forearm_twist_2", SH_LLA, SH_LLA, 0.8}, {"knee_twist", SH_LUL, SH_LLL, 0}};
static int mvt_side(int b, int s) { return b + (s ? 4 : 0); }      /* SH_L* e SH_R* andam de quatro em quatro */
static int mvt_find(const SiModel *m, int k, int s) { char n[64]; snprintf(n, sizeof n, "%s_%c", MVT_B[k].name, "LR"[s]); for (int i = 0; i < m->nb; i++) if (!strcmp(m->B[i].name, n)) return i; return -1; }
static double mvt_tent(double t, double a, double b, double c) { return t <= a || t >= c ? 0 : t < b ? (t - a) / (b - a) : (c - t) / (c - b); }
/* poe os ossos e reparte os pesos. O modelo entra como veio do arquivo; chamar antes de mv_rig */
static void mvt_add(SiModel *m) {
    int q[SH_N], id[2][MVT_N]; if (!m->nb || mv_map(m, q)) return; int had = 1; for (int s = 0; s < 2; s++) for (int k = 0; k < MVT_N; k++) { id[s][k] = mvt_find(m, k, s); had &= id[s][k] >= 0; } if (had || m->nb + 2 * MVT_N > MV_MAXB) return;
    for (int i = 0; i < m->nb; i++) { const char *n = m->B[i].name; if (strstr(n, "twist") || strstr(n, "Twist")) return; }      /* o esqueleto de fora ja tem os dele */
    for (int s = 0; s < 2; s++) if (q[mvt_side(SH_LSHO, s)] < 0) return;
    const int nb = m->nb; m->B = realloc(m->B, (size_t)(nb + 2 * MVT_N) * sizeof *m->B); if (!m->B) die("out of memory"); SiM *G = xalloc((size_t)nb, sizeof *G); si_globals(m, G);
    for (int s = 0; s < 2; s++) for (int k = 0; k < MVT_N; k++) { const int p = q[mvt_side(MVT_B[k].parent, s)], a = q[mvt_side(MVT_B[k].at, s)], z = q[mvt_side(MVT_B[k].at, s) + 1]; SiBone *b = &m->B[m->nb]; memset(b, 0, sizeof *b); snprintf(b->name, sizeof b->name, "%s_%c", MVT_B[k].name, "LR"[s]); b->parent = p; b->s[0] = b->s[1] = b->s[2] = 1; b->q[3] = 1; const SiM iv = si_minv(G[p]); si_put3(b->t, si_mp(&iv, si_mix(si_col(&G[a], 3), si_col(&G[z], 3), MVT_B[k].t))); id[s][k] = m->nb++; }
    char *torso = xalloc((size_t)nb, 1); for (int b = 0; b < nb; b++) { int in = 1; for (int a = b, u = 0; a >= 0 && u < 40; a = m->B[a].parent, u++) for (int s = 0; s < 2; s++) in &= a != q[mvt_side(SH_LUA, s)] && a != q[mvt_side(SH_LUL, s)]; torso[b] = (char)in; }
    for (int i = 0; i < m->nv; i++) { SiVx *x = &m->V[i]; const SiV p = si_f3(x->p); struct { int b; double w; } a[12]; int n = 0; double sum = 0; for (int k = 0; k < 4; k++) if (x->w[k] > 0) { int e = 0; while (e < n && a[e].b != x->j[k]) e++; if (e == n) a[n].b = x->j[k], a[n++].w = 0; a[e].w += x->w[k]; sum += x->w[k]; } if (sum <= 0) continue; for (int k = 0; k < n; k++) a[k].w /= sum;
        #define MVT_W(b_) ({ double w_ = 0; for (int e_ = 0; e_ < n; e_++) if (a[e_].b == (b_)) w_ = a[e_].w; w_; })
        #define MVT_ADD(b_, d_) do { const int B_ = (b_); int e_ = 0; while (e_ < n && a[e_].b != B_) e_++; if (e_ == n) a[n].b = B_, a[n++].w = 0; a[e_].w += (d_); } while (0)
        int hit = 0; for (int s = 0; s < 2; s++) {
            const int ua = q[mvt_side(SH_LUA, s)], fa = q[mvt_side(SH_LLA, s)], ha = q[mvt_side(SH_LHAND, s)], ul = q[mvt_side(SH_LUL, s)], ll = q[mvt_side(SH_LLL, s)]; const double u = MVT_W(ua), f = MVT_W(fa), th = MVT_W(ul), sh = MVT_W(ll);
            if (th > 0 && sh > 0) { const double h = 2 * si_min(th, sh); MVT_ADD(ul, -h / 2); MVT_ADD(ll, -h / 2); MVT_ADD(id[s][MVT_KNE], h); hit = 1; }
            if (u <= 0 && f <= 0) continue; hit = 1; double u2 = u, f2 = f; if (u > 0 && f > 0) { const double h = 2 * si_min(u, f); u2 -= h / 2; f2 -= h / 2; MVT_ADD(id[s][MVT_ELB], h); }
            if (u2 > 0) { double t = 0; for (int e = 0; e < n; e++) if (a[e].b < nb && torso[a[e].b]) t += a[e].w; if (t > 0) { const double h = 0.5 * si_min(u2, t);      /* inteira, o ombro do braco erguido virava uma quina */ for (int e = 0; e < n; e++) if (a[e].b < nb && torso[a[e].b]) a[e].w *= 1 - h / 2 / t; u2 -= h / 2; MVT_ADD(id[s][MVT_SHO], h); } }
            if (u > 0) { const SiV A = si_col(&G[ua], 3), d = si_sub(si_col(&G[fa], 3), A); const double t = si_dot(si_sub(p, A), d) / si_dot(d, d), w1 = si_clamp((0.38 - t) / 0.28, 0, 1), w2 = mvt_tent(t, 0.10, 0.38, 0.70); MVT_ADD(ua, u2 * (1 - w1 - w2) - u); if (w1 > 0) MVT_ADD(id[s][MVT_UP1], u2 * w1); if (w2 > 0) MVT_ADD(id[s][MVT_UP2], u2 * w2); }
            if (f > 0) { const SiV A = si_col(&G[fa], 3), d = si_sub(si_col(&G[ha], 3), A); const double t = si_dot(si_sub(p, A), d) / si_dot(d, d), w1 = mvt_tent(t, 0.14, 0.48, 0.84), w2 = si_clamp((t - 0.48) / 0.36, 0, 1); MVT_ADD(fa, f2 * (1 - w1 - w2) - f); if (w1 > 0) MVT_ADD(id[s][MVT_FO1], f2 * w1); if (w2 > 0) MVT_ADD(id[s][MVT_FO2], f2 * w2); }
        }
        #undef MVT_W
        #undef MVT_ADD
        if (!hit) continue; sum = 0; for (int k = 0; k < 4; k++) { int b = -1; for (int e = 0; e < n; e++) if (a[e].w > 1e-4 && (b < 0 || a[e].w > a[b].w)) b = e; x->j[k] = (uint16_t)(b >= 0 ? a[b].b : 0); x->w[k] = (float)(b >= 0 ? a[b].w : 0); if (b >= 0) { sum += a[b].w; a[b].w = 0; } } for (int k = 0; k < 4; k++) x->w[k] = (float)(x->w[k] / sum); }
    free(torso); free(G);
}
static void mvt_ids(MvRig *r, const SiModel *m) { int all = 1; for (int s = 0; s < 2; s++) for (int k = 0; k < MVT_N; k++) all &= (r->tw[s][k] = mvt_find(m, k, s)) > 0; if (!all) memset(r->tw, 0, sizeof r->tw); }
/* o osso de que a pele do auxiliar conta como parte: umero ou antebraco; -1 = a dobra, que ja nao contava */
static int mvt_home(const MvRig *r, int b) { if (r->tw[0][0] > 0) for (int s = 0; s < 2; s++) for (int k = 0; k < MVT_N; k++) if (r->tw[s][k] == b) return k == MVT_UP1 || k == MVT_UP2 ? r->map[mvt_side(SH_LUA, s)] : k == MVT_FO1 || k == MVT_FO2 ? r->map[mvt_side(SH_LLA, s)] : -1; return b; }
/* a pose pronta ganha os ossos auxiliares: o antebraco so dobra, e o giro da palma se espalha dele ate o pulso. was: giro do quadro anterior, para nao dar a volta; done 0: a conta ainda anda, o antebraco fica como esta */
static void mvt_pose(const MvRig *r, const SiBone *B, MvPose *o, double *was, int first, int done) {
    const int *q = r->map, (*id)[8] = r->tw; const SiQ no = {0, 0, 0, 1}; for (int s = 0; s < 2; s++) {
        const int cl = q[mvt_side(SH_LSHO, s)], ua = q[mvt_side(SH_LUA, s)], fa = q[mvt_side(SH_LLA, s)], ha = q[mvt_side(SH_LHAND, s)], ul = q[mvt_side(SH_LUL, s)], ll = q[mvt_side(SH_LLL, s)]; const SiV u0 = si_unit(si_sub(r->J[fa], r->J[ua])), f0 = si_unit(si_sub(r->J[ha], r->J[fa]));
        const SiQ rel = si_qmul(si_qinv(o->D[cl]), o->D[ua]), sw = si_qarc(u0, si_qrot(rel, u0)), tw = si_qmul(si_qinv(sw), rel); double a = 2 * atan2(tw.x * u0.x + tw.y * u0.y + tw.z * u0.z, tw.w); a -= 2 * SI_PI * floor(a / (2 * SI_PI) + 0.5);
        const SiQ full = si_qmul(o->D[cl], sw); o->D[id[s][MVT_SHO]] = si_qmul(o->D[cl], mv_slerp(no, sw, 0.5)); o->D[id[s][MVT_UP1]] = si_qmul(full, si_qaxis(u0, 0.15 * a)); o->D[id[s][MVT_UP2]] = si_qmul(full, si_qaxis(u0, 0.55 * a));
        const SiQ bend = si_qarc(f0, si_qrot(si_qmul(si_qinv(o->D[ua]), o->D[fa]), f0)), fore = si_qmul(o->D[ua], bend), hr = si_qmul(si_qinv(fore), o->D[ha]); const SiQ ht = si_qmul(si_qinv(si_qarc(f0, si_qrot(hr, f0))), hr); double p = 2 * atan2(ht.x * f0.x + ht.y * f0.y + ht.z * f0.z, ht.w); p -= 2 * SI_PI * floor(p / (2 * SI_PI) + 0.5); if (!first) p += 2 * SI_PI * floor((was[s] - p) / (2 * SI_PI) + 0.5); was[s] = p;
        if (done) o->D[fa] = fore; o->D[id[s][MVT_ELB]] = si_qmul(o->D[ua], mv_slerp(no, bend, 0.5)); o->D[id[s][MVT_FO1]] = si_qmul(fore, si_qaxis(f0, 0.40 * p)); o->D[id[s][MVT_FO2]] = si_qmul(fore, si_qaxis(f0, 0.85 * p));
        o->D[id[s][MVT_KNE]] = mv_slerp(o->D[ul], o->D[ll], 0.5); for (int k = 0; k < MVT_N; k++) { const int b = id[s][k], z = B[b].parent; o->on[b] = 1; o->P[b] = si_add(o->P[z], si_qrot(o->D[z], si_sub(r->J[b], r->J[z]))); } }
}
static void mvt_clip(const MvRig *r, const SiModel *m, MvClip *c) {
    if (r->tw[0][0] <= 0) return; double was[2] = {0}; for (int i = 0; i < c->n; i++) mvt_pose(r, m->B, &c->f[i], was, !i, 1);
}
