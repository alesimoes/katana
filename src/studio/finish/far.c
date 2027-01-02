/* ---------- studio/finish/far.c: copias para distancia de uma figura pronta (pessoa, criatura), com o esqueleto: katana studio finish lods ----------
 * Saem sempre do arquivo final: a mesma cabeca, as mesmas maos e os mesmos ossos, na mesma ordem. Nao levam animacao: o jogo troca so a malha, e o esqueleto do
 * arquivo inteiro continua a mover. Reduzir com a UV da figura nao serve: ela vem em milhares de recortes, e juntar dois pontos por cima de um corte borra o rosto.
 * Aqui a malha e reduzida sem UV, ganha UV nova, e a cor, o relevo e a rugosidade da figura sao assados nela; a mesma imagem vale para a pele, a mao e o punho. */
static const double SMF_FAR[3] = {0.4, 0.12, 0.04}; static const int SMF_FAR_LEAST[3] = {600, 250, 100}, SMF_FAR_FLOOR[3] = {0, 5000, 2600}, SMF_FAR_HAIR[3] = {9000, 3500, 1400};      /* parte dos triangulos; o minimo de uma peca; o minimo da pessoa inteira; o cabelo de fios */
/* os ossos na ordem do arquivo: a leitura poe a raiz como mais um osso e muda a ordem, e um jogo que liga a malha pelo numero do osso torceria a pessoa */
static int smf_far_bones(SiModel *m, const StJ *j) {
    const StJ *nd = sj_get(j, "nodes"), *k = sj_get(sj_at(sj_get(j, "skins"), 0), "joints"); const int n = (int)sj_len(k); int *to = xalloc((size_t)m->nb + 1, sizeof *to), *from = xalloc((size_t)n + 1, sizeof *from), ok = n > 0, i = 0; for (int b = 0; b < m->nb; b++) to[b] = -1;
    for (k = k ? k->kid : NULL; k && ok; k = k->next, i++) { const char *w = sj_s(sj_at(nd, (long)k->n), "name", ""); from[i] = -1; for (int b = 0; b < m->nb; b++) if (to[b] < 0 && !strcmp(m->B[b].name, w)) { from[i] = b; to[b] = i; break; } ok = from[i] >= 0; }
    for (int b = 0; b < m->nb && ok; b++) if (to[b] < 0) { const SiBone *q = &m->B[b]; ok = q->parent < 0 && fabsf(q->t[0]) + fabsf(q->t[1]) + fabsf(q->t[2]) < 1e-6f && fabsf(q->q[3]) > .999999f && fabsf(q->s[0] - 1) + fabsf(q->s[1] - 1) + fabsf(q->s[2] - 1) < 1e-5f; }      /* so a raiz, parada, pode sair */
    for (i = 0; i < n && ok; i++) { const int p = m->B[from[i]].parent; ok = p < 0 || to[p] < i; }
    for (int v = 0; v < m->nv && ok; v++) for (int e = 0; e < 4; e++) if (m->V[v].w[e] > 0 && to[m->V[v].j[e]] < 0) ok = 0;
    if (ok) { SiBone *B = xalloc((size_t)n, sizeof *B); for (i = 0; i < n; i++) { B[i] = m->B[from[i]]; B[i].parent = B[i].parent < 0 ? -1 : to[B[i].parent]; } for (int v = 0; v < m->nv; v++) for (int e = 0; e < 4; e++) m->V[v].j[e] = (uint16_t)(m->V[v].w[e] > 0 ? to[m->V[v].j[e]] : 0); free(m->B); m->B = B; m->nb = n; }
    free(to); free(from); return ok;
}
/* pesos do ponto da figura que esta ali: a reducao so usa pontos que ja existiam, entao sao os mesmos */
static void smf_far_skin(const SmfHigh *h, const SmfTree *tr, int code, GV3 p, SiVx *o) {
    GeoHit g; const SiModel *m = &h->m; int id[12], n = 0; double w[12], all = 0; if (!tr->b[code] || geo_nearest(tr->b[code], p, 0, &g) < 0) return; const int *v = m->T[tr->map[code][g.tri]].v; const double L[3] = {1 - g.u - g.v, g.u, g.v};
    for (int k = 0; k < 3; k++) for (int e = 0; e < 4; e++) { const double x = L[k] * m->V[v[k]].w[e]; int i = 0; if (!(x > 1e-6)) continue; while (i < n && id[i] != m->V[v[k]].j[e]) i++; if (i == n) { id[n] = m->V[v[k]].j[e]; w[n++] = 0; } w[i] += x; }
    for (int e = 0; e < 4; e++) { int b = -1; for (int i = 0; i < n; i++) if (w[i] > 0 && (b < 0 || w[i] > w[b])) b = i; if (b < 0) break; o->j[e] = (uint16_t)id[b]; o->w[e] = (float)w[b]; all += w[b]; w[b] = 0; } for (int e = 0; e < 4 && all > 0; e++) o->w[e] /= (float)all;
}
/* o grupo g tem camadas (rosto, cabelo por cima, nuca por baixo): sai o que ninguem ve de fora. Com poucos triangulos as camadas se cortam, e a de dentro ainda
 * daria a cor dela ao rosto. Devolve quantos triangulos sairam */
static int smf_far_hidden(SmfHigh *h, const int *grp, int g) {
    SiModel *m = &h->m; float (*p)[3] = xalloc((size_t)m->nv + 1, 12); int (*t)[3] = xalloc((size_t)m->nt + 1, 12), n = 0, k = 0, gone = 0; uint8_t *gl = xalloc((size_t)m->nt + 1, 1); SiV lo = si_v(1e30, 1e30, 1e30), hi = si_v(-1e30, -1e30, -1e30);
    for (int i = 0; i < m->nv; i++) memcpy(p[i], m->V[i].p, 12);
    for (int i = 0; i < m->nt; i++) if (grp[m->T[i].mat] == g) { memcpy(t[n++], m->T[i].v, 12); for (int e = 0; e < 3; e++) { const float *q = p[m->T[i].v[e]]; lo = si_v(si_min(lo.x, q[0]), si_min(lo.y, q[1]), si_min(lo.z, q[2])); hi = si_v(si_max(hi.x, q[0]), si_max(hi.y, q[1]), si_max(hi.z, q[2])); } }
    const SiV c = si_mul(si_add(lo, hi), .5); SmfSee s = {n, (const float (*)[3])p, (const int (*)[3])t, gl, {(float)c.x, (float)c.y, (float)c.z}, (float)(si_len(si_sub(hi, lo)) / 2), NULL, NULL}; smf_see(&s);
    n = 0; for (int i = 0; i < m->nt; i++) { const int mine = grp[m->T[i].mat] == g, see = !mine || s.front[n] || s.back[n]; n += mine; if (!see) { gone++; continue; } m->T[k] = m->T[i]; h->code[k++] = h->code[i]; } m->nt = k; free(p); free(t); free(gl); free(s.front); free(s.back); return gone;
}
/* o que se ve de fora, com uma fileira de folga, em k (1 = fica). stay: por triangulo, fica sempre */
static int smf_far_seen(const GeoMesh *a, const uint8_t *stay, uint8_t *k, int turn) {
    float (*p)[3] = xalloc((size_t)a->nv + 1, 12); uint8_t *gl = xalloc((size_t)a->nt + 1, 1), *on = xalloc((size_t)a->nv + 1, 1); GV3 lo, hi; geo_bounds(a, &lo, &hi); const GV3 c = gv_mul(gv_add(lo, hi), .5); for (int i = 0; i < a->nv; i++) { p[i][0] = (float)a->p[i].x; p[i][1] = (float)a->p[i].y; p[i][2] = (float)a->p[i].z; }
    SmfSee s = {a->nt, (const float (*)[3])p, (const int (*)[3])a->t, gl, {(float)c.x, (float)c.y, (float)c.z}, (float)(gv_len(gv_sub(hi, lo)) / 2), NULL, NULL}; smf_see(&s); int n = 0;
    if (turn) for (int t = 0; t < a->nt; t++) { k[t] = s.back[t] > 4 * s.front[t]; n += k[t]; }      /* turn: em vez disso, 1 = so se ve por tras */
    else { for (int t = 0; t < a->nt; t++) if (s.front[t] || s.back[t]) for (int e = 0; e < 3; e++) on[a->t[t][e]] = 1; for (int t = 0; t < a->nt; t++) n += k[t] = (stay && stay[t]) || on[a->t[t][0]] || on[a->t[t][1]] || on[a->t[t][2]]; }
    free(p); free(gl); free(on); free(s.front); free(s.back); return n;
}
/* turn 0: a malha fechada tem avesso (o cabelo por baixo, a testa atras dele), que sai: com poucos triangulos ele furava a pele, e as manchas escuras no
 * rosto eram ele. turn 1: depois da reducao, um triangulo que so se ve por tras dobrou, e vira para fora */
static void smf_far_open(GeoMesh *a, int turn) {
    uint8_t *k = GEO_NEW(uint8_t, a->nt); const int n = smf_far_seen(a, NULL, k, turn); if (turn) { for (int t = 0; t < a->nt; t++) if (k[t]) { const int q = a->t[t][1]; a->t[t][1] = a->t[t][2]; a->t[t][2] = q; } } else if (n) { geo_keep(a, k); geo_compact(a); } free(k);
}
/* a reducao de pessoa inteira poe triangulos onde a forma muda mais em metros, e o rosto perdia para a saia. A cabeca entra nela com o dobro do tamanho e
 * as maos com uma vez e meia; na volta isso se desfaz, porque a reducao so usa pontos que ja existiam */
typedef struct { GV3 at, was; } SmfSpot;
static int smf_spot_cmp(const void *x, const void *y) { const GV3 *a = &((const SmfSpot *)x)->at, *b = &((const SmfSpot *)y)->at; return a->x != b->x ? a->x < b->x ? -1 : 1 : a->y != b->y ? a->y < b->y ? -1 : 1 : a->z != b->z ? a->z < b->z ? -1 : 1 : 0; }
static SmfSpot *smf_far_grow(const SiModel *m, GeoMesh *a) {      /* a: os mesmos pontos de m, na mesma ordem */
    int *tag = xalloc((size_t)m->nb + 1, sizeof *tag), nt = 0, np, *pid = si_posid(m, &np); double grow[16]; 
    for (int b = 0; b < m->nb; b++) {      /* a mao leva os dedos: vale o osso mais de cima que tem o nome */
        int top = -1, hand = 0; for (int q = b, up = 0; q >= 0 && up < 99; q = m->B[q].parent, up++) { char w[64]; int i = 0; for (; m->B[q].name[i] && i < 63; i++) w[i] = (char)tolower((unsigned char)m->B[q].name[i]); w[i] = 0; const int y = strstr(w, "hand") != NULL; if (y || !strcmp(w, "head")) { top = q; hand = y; } }
        if (top < 0) continue; if (!tag[top]) { if (nt == 15) continue; tag[top] = ++nt; grow[nt] = hand ? 1.5 : 2; } tag[b] = tag[top];
    }
    GV3 mid[16]; double all[16] = {0}; memset(mid, 0, sizeof mid); float (*w)[16] = xalloc((size_t)np + 1, sizeof *w);
    for (int v = 0; v < m->nv; v++) for (int e = 0; e < 4; e++) { const SiVx *x = &m->V[v]; const int g = x->w[e] > 0 && x->j[e] < m->nb ? tag[x->j[e]] : 0; if (!g) continue; float s = 0; for (int f = 0; f < 4; f++) if (x->w[f] > 0 && x->j[f] < m->nb && tag[x->j[f]] == g) s += x->w[f]; if (s > w[pid[v]][g]) w[pid[v]][g] = s; mid[g] = gv_mad(mid[g], a->p[v], x->w[e]); all[g] += x->w[e]; }
    for (int g = 1; g <= nt; g++) if (all[g] > 0) mid[g] = gv_mul(mid[g], 1 / all[g]); SmfSpot *s = xalloc((size_t)m->nv + 1, sizeof *s);
    for (int v = 0; v < m->nv; v++) { const GV3 p = a->p[v]; GV3 q = p; for (int g = 1; g <= nt; g++) q = gv_mad(q, gv_sub(p, mid[g]), w[pid[v]][g] * (grow[g] - 1)); s[v] = (SmfSpot){q, p}; a->p[v] = q; } qsort(s, (size_t)m->nv, sizeof *s, smf_spot_cmp); free(tag); free(pid); free(w); return s;
}
static void smf_far_shrink(GeoMesh *a, const SmfSpot *s, int n) { for (int v = 0; v < a->nv; v++) { const SmfSpot k = {a->p[v], a->p[v]}, *f = bsearch(&k, s, (size_t)n, sizeof *s, smf_spot_cmp); if (f) a->p[v] = f->was; else { double bd = 1e300; for (int i = 0; i < n; i++) { const double d = gv_dist(s[i].at, k.at); if (d < bd) { bd = d; f = &s[i]; } } if (f) a->p[v] = f->was; } } }
static void smf_far_cut(GeoMesh *a, int to, double D) { GeoSimplify q = {to, 0, 0}; if (a->nt > to) geo_simplify(a, &q, NULL); if (a->nt > 1.3 * to) { smf_crumbs(a, .012 * D, 0); geo_simplify(a, &q, NULL); } }
static void smf_far_split(const GeoMesh *a, int nm, const int *grp, GeoMesh **out) {      /* cada material vai para a imagem do grupo dele */
    for (int i = 0; i < nm; i++) { int any = 0; uint8_t *c = GEO_NEW(uint8_t, a->nt); for (int t = 0; t < a->nt; t++) any |= c[t] = a->mat[t] / 4 == i; if (any) { GeoMesh *b = geo_copy(a); geo_keep(b, c); geo_compact(b); if (!out[grp[i]]) out[grp[i]] = geo_new(); geo_append(out[grp[i]], b, NULL); geo_free(b); } free(c); }
}
static void smf_far_tidy(GeoMesh *a, double D) { geo_compact(a); geo_weld(a, 1e-5 * D); geo_drop_bad(a, NULL, NULL); geo_split_nonmanifold(a); }
/* o grupo g fica na cabeca? So ali ha camadas (rosto, cabelo por cima, pele do pescoco); camisa e calca presas na mesma imagem sao pano aberto, e
 * embrulhadas como camadas ficavam mais pesadas que a copia anterior */
static int smf_far_head(const SiModel *m, const int *grp, int g) {
    uint8_t *up = xalloc((size_t)m->nb + 1, 1); for (int b = 0; b < m->nb; b++) for (int q = b, n = 0; q >= 0 && n < 99; q = m->B[q].parent, n++) up[b] |= !strcasecmp(m->B[q].name, "head");
    double in = 0, all = 0; for (int t = 0; t < m->nt; t++) if (grp[m->T[t].mat] == g) for (int c = 0; c < 3; c++) for (int e = 0; e < 4; e++) { const SiVx *v = &m->V[m->T[t].v[c]]; if (v->w[e] <= 0 || v->j[e] >= m->nb) continue; all += v->w[e]; in += up[v->j[e]] ? v->w[e] : 0; }
    free(up); return in > .5 * all;
}
/* a copia l (0 = a mais perto). lay, por grupo: 1 = camadas, que de longe viram uma superficie so; 2 = cabelo de fios, que vira em todas */
static void smf_far_mesh(const SmfHigh *h, int l, const int *set, int ns, const int *grp, const int *lay, GeoMesh **out) {
    const SiModel *m = &h->m; const int nm = m->nm; GeoMesh *all = geo_new(); geo_reserve(all, m->nv, m->nt); for (int i = 0; i < m->nv; i++) geo_vert(all, gv(m->V[i].p[0], m->V[i].p[1], m->V[i].p[2])); for (int t = 0; t < m->nt; t++) geo_tri(all, m->T[t].v[0], m->T[t].v[1], m->T[t].v[2], h->code[t]);
    const double D = geo_diag(all); uint8_t *k = GEO_NEW(uint8_t, all->nt), *stay = GEO_NEW(uint8_t, all->nt); int *n = xalloc((size_t)ns + 1, sizeof *n), *one = xalloc((size_t)ns + 1, sizeof *one), body = 0;
    for (int t = 0; t < all->nt; t++) { const int i = all->mat[t] / 4, y = lay[grp[i]], s = set[i]; n[s]++; one[s] = y == 2 ? 2 : y && l > 0; stay[t] = one[s] > 0; body += y != 2; }
    int left = (int)(body * SMF_FAR[l]), most = left > SMF_FAR_FLOOR[l] ? left : SMF_FAR_FLOOR[l]; if (most > body) most = body; left = most;
    for (int s = 0; s < ns; s++) {
        if (!n[s] || !one[s]) continue; const int want = one[s] == 2 ? SMF_FAR_HAIR[l] : (int)si_max((double)most * n[s] / body, SMF_FAR_LEAST[l]); if (one[s] != 2) left -= want; for (int t = 0; t < all->nt; t++) k[t] = set[all->mat[t] / 4] == s; GeoMesh *a = geo_copy(all); geo_keep(a, k); smf_far_tidy(a, D);
        const int c = a->mat[0]; double shut; int open = 0; for (int t = 0; t < a->nt; t++) a->mat[t] = 0; if (smf_shell(&a, 1, 256, 1, want, &shut, 1)) smf_far_open(a, 0), open = 1; else g_si_err[0] = 0; for (int t = 0; t < a->nt; t++) a->mat[t] = c;
        smf_far_cut(a, want, D); if (one[s] == 1 && a->nt > 2 * want) { for (int t = 0; t < all->nt; t++) if (set[all->mat[t] / 4] == s) stay[t] = 0; left += want; geo_free(a); continue; }      /* a casca nao desceu ao peso: vai com o resto, sem ela */
        if (open) smf_far_open(a, 1); smf_far_split(a, nm, grp, out); geo_free(a);
    }
    int rest = 0; if (l > 0) smf_far_seen(all, stay, k, 0); else memset(k, 1, (size_t)all->nt); for (int t = 0; t < all->nt; t++) rest += k[t] = k[t] && !stay[t];      /* a pele por baixo da roupa e os dentes nao gastam triangulos de longe */
    if (rest) { SmfSpot *s = smf_far_grow(m, all); geo_keep(all, k); smf_far_tidy(all, D); smf_far_cut(all, left > SMF_FAR_LEAST[l] ? left : SMF_FAR_LEAST[l], D); smf_far_shrink(all, s, m->nv); free(s); smf_far_split(all, nm, grp, out); }
    free(n); free(one); free(k); free(stay); geo_free(all);
}
static int smf_far(const char *in, const char *base) {
    SmfHigh h; memset(&h, 0, sizeof h); SiModel *m = &h.m; SmfTree tr = {0}; char p[1500], er[200]; const char *name = strrchr(base, '/'); name = name ? name + 1 : base; size_t z; char *d = stu_slurp(in, &z); uint32_t len = 0; StJ *j = NULL; int ok = 0, done = 0;
    for (int l = 1; l < 6; l++) { snprintf(p, sizeof p, "%s_lod%d.glb", base, l); remove(p); } if (d && z > 20) memcpy(&len, d + 12, 4); if (d && z > 20 && len <= z - 20) j = sj_parse(d + 20, len, er, sizeof er); free(d); if (!j) return si_fail("give a .glb file", "%s cannot be read", in); g_si_lines = .003; g_si_line_mat[0] = 0; const int got = si_load(in, m); g_si_lines = 0; if (!got) { sj_free(j); return 0; }
    StJ *ex = NULL; { const StJ *o = sj_at(sj_get(sj_at(sj_get(j, "scenes"), 0), "nodes"), 0), *r = sj_at(sj_get(j, "nodes"), o ? (long)o->n : 0); if (sj_get(r, "extras")) ex = sj_copy(sj_get(r, "extras")); } if (ex) { sj_del(ex, "motion"); sj_del(ex, "life"); } StB xs = {0}; if (ex) sj_write(&xs, ex, -1); sj_free(ex);
    if (m->nb && !smf_far_bones(m, j)) si_note(m, "DEFECT: the copies for distance have the bones in another order: bind them by name"); sj_free(j); for (int i = 0; i < m->nc; i++) si_clipfree(&m->C[i]); m->nc = m->nmo = 0;
    const int nm = m->nm; int *set = xalloc((size_t)nm + 1, sizeof *set), *grp = xalloc((size_t)nm + 1, sizeof *grp), *lead = xalloc((size_t)nm + 1, sizeof *lead), *lay = xalloc((size_t)nm + 1, sizeof *lay), ns = 0, ng = 0, had = m->nt; double *A = xalloc((size_t)nm + 1, 8);
    /* uma "parte" por material: o raio so toca o mesmo material, e a mao nao pega a cor da roupa */
    si_clean(m, 0); h.np = nm; h.code = xalloc((size_t)m->nt + 1, sizeof *h.code); for (int t = 0; t < m->nt; t++) { h.code[t] = 4 * m->T[t].mat; A[m->T[t].mat] += si_len(si_tn(m, t)); } smf_open(&h);
    int hair = -1; for (int i = 0; i < nm; i++) if (g_si_line_mat[0] && !strcmp(m->M[i].name, g_si_line_mat)) hair = i;
    { int np, *pid = si_posid(m, &np), *f = xalloc((size_t)np + 1, sizeof *f); for (int i = 0; i < nm; i++) set[i] = i; for (int t = 0; t < m->nt; t++) for (int c = 0; c < 3; c++) { int *q = &f[pid[m->T[t].v[c]]]; if (!*q) *q = 1 + m->T[t].mat; int a = set[*q - 1], b = set[m->T[t].mat]; if (a != b && a != hair && b != hair) for (int i = 0; i < nm; i++) if (set[i] == b) set[i] = a; } free(pid); free(f); int *nw = xalloc((size_t)nm + 1, sizeof *nw); for (int i = 0; i < nm; i++) { if (!nw[set[i]]) nw[set[i]] = ++ns; } for (int i = 0; i < nm; i++) set[i] = nw[set[i]] - 1; free(nw); }
    /* um grupo por imagem de cor; quem nao tem imagem vai com o maior grupo, e passa a ter */
    for (int i = 0; i < nm; i++) { grp[i] = -1; if (!(A[i] > 0) || !smf_tex(&h, m->M[i].tb)) continue; for (int g = 0; g < ng; g++) if (m->M[lead[g]].tb == m->M[i].tb && m->M[lead[g]].alpha == m->M[i].alpha) { grp[i] = g; if (A[i] > A[lead[g]]) lead[g] = i; } if (grp[i] < 0) { grp[i] = ng; lead[ng++] = i; } }
    if (hair >= 0 && grp[hair] < 0) { grp[hair] = ng; lay[ng] = 2; lead[ng++] = hair; }      /* fios: uma imagem propria, com a cor de cada um */
    if (!ng) { for (int i = 0; i < nm; i++) if (A[i] > A[lead[0]]) lead[0] = i; ng = 1; } { int b = 0; for (int g = 1; g < ng; g++) if (m->M[lead[g]].alpha == 0 && (m->M[lead[b]].alpha || A[lead[g]] > A[lead[b]])) b = g; for (int i = 0; i < nm; i++) if (grp[i] < 0) grp[i] = b; }
    if (!m->nt) { si_fail("export the model again", "nothing can be seen"); goto end; }
    for (int g = 0; g < ng; g++) { int k = 0; if (lay[g]) continue; for (int i = 0; i < nm; i++) k += grp[i] == g && A[i] > 0 && smf_tex(&h, m->M[i].tb) != NULL; if (k > 1 && smf_far_head(m, grp, g)) { lay[g] = 1; for (int t = 0; t < m->nt; t++) if (grp[m->T[t].mat] == g && smf_tex(&h, m->M[m->T[t].mat].tb)) h.code[t] = 4 * lead[g]; const int x = smf_far_hidden(&h, grp, g); if (x) printf("%s: %d triangles inside, which nobody sees, are not in the copies\n", m->M[lead[g]].name, x); } } tr = smf_tree(&h);
    for (int l = 0; l < 3; l++) {
        GeoMesh **L = xalloc((size_t)ng, sizeof *L); SiModel c; memset(&c, 0, sizeof c); c.B = m->B; c.nb = m->nb; c.unit = m->unit; c.up = m->up; c.has_uv = c.has_n = 1; c.O = m->O; c.no = 1; c.M = xalloc((size_t)ng, sizeof *c.M); c.I = xalloc(4 * (size_t)ng, sizeof *c.I); int most = 0; ok = 1; smf_far_mesh(&h, l, set, ns, grp, lay, L);
        for (int g = 0; g < ng && ok; g++) {
            GeoMesh *w = L[g]; if (!w || !w->nt) continue; const int one = lay[g] == 2 || (lay[g] && l > 0); const Img *im = smf_tex(&h, m->M[lead[g]].tb); int side = im ? (im->w > im->h ? im->w : im->h) >> (l + 1) : 512, W = 512, ch; double fill; while (W < side) W *= 2; if (W > most) most = W; if (!(ok = smf_unwrap(w, W, &ch, &fill))) break;
            SmfMaps mp = smf_bake(&h, &tr, w, W, 2, .01 * geo_diag(w), 0, one ? .005 * geo_diag(w) : 0, NULL); const int alpha = m->M[lead[g]].alpha; SmfPng png = smf_png(&mp, alpha); smf_maps_free(&mp);
            SiMat *M = &c.M[c.nm]; *M = m->M[lead[g]]; M->base[0] = M->base[1] = M->base[2] = M->base[3] = M->metal = M->rough = M->nscale = 1; M->te = -1; int *const use[4] = {&M->tb, &M->tmr, &M->tn, &M->te}; for (int e = 0; e < 3; e++) M->emis[e] = png.p[3] ? 1 : 0;
            for (int i = 0; i < nm; i++) if (grp[i] == g) M->two |= m->M[i].two; for (int e = 0; e < 4; e++) { *use[e] = -1; if (!png.p[e]) { ok = ok && e == 3; continue; } SiImg *q = &c.I[c.ni]; q->p = png.p[e]; q->n = png.n[e]; snprintf(q->mime, sizeof q->mime, "image/png"); snprintf(q->name, sizeof q->name, "%.50s_%d", M->name, e); *use[e] = c.ni++; } M->to = M->tmr;
            c.V = realloc(c.V, (size_t)(c.nv + 3 * w->nt) * sizeof *c.V); c.T = realloc(c.T, (size_t)(c.nt + w->nt) * sizeof *c.T); if (!c.V || !c.T) die("out of memory"); SiVx *sk = xalloc((size_t)w->nv + 1, sizeof *sk); for (int v = 0; v < w->nv; v++) sk[v].mid = -1;
            for (int t = 0; t < w->nt; t++) { SiT *q = &c.T[c.nt++]; q->mat = c.nm; q->obj = 0; for (int e = 0; e < 3; e++) { const int v = w->t[t][e]; if (m->nb && sk[v].mid < 0) { sk[v].mid = 0; smf_far_skin(&h, &tr, w->mat[t], w->p[v], &sk[v]); } SiVx *x = &c.V[c.nv]; *x = sk[v]; x->mid = 0; x->p[0] = (float)w->p[v].x; x->p[1] = (float)w->p[v].y; x->p[2] = (float)w->p[v].z; memcpy(x->n, w->nr[3 * t + e], 12); memcpy(x->t, w->uv[3 * t + e], 8); for (int i = 0; i < 4; i++) x->c[i] = 65535; x->mr[0] = x->mr[1] = 65535; q->v[e] = c.nv++; } }
            free(sk); c.nm++;
        }
        if (ok) { si_compact(&c); snprintf(p, sizeof p, "%s_lod%d.glb", base, l + 1); ok = si_glb_write(&c, name, xs.p ? xs.p : "{}", p); if (ok) { done++; printf("level of detail %d: %d triangles of %d, %d bones, images of %d px at most, %s\n", l + 1, c.nt, had, c.nb, most, p); } }
        for (int g = 0; g < ng; g++) if (L[g]) geo_free(L[g]); for (int i = 0; i < c.ni; i++) free(c.I[i].p); free(L); free(c.V); free(c.T); free(c.M); free(c.I); if (!ok) break;
    }
    if (m->note[0]) printf("%s\n", m->note);
end: if (tr.b) smf_tree_free(&tr); free(set); free(grp); free(lead); free(lay); free(A); free(xs.p); smf_high_free(&h); return ok ? done : 0;
}
