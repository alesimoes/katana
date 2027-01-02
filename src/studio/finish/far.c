/* ---------- studio/finish/far.c: copias para distancia de uma figura pronta (pessoa, criatura), com o esqueleto: katana studio finish lods ----------
 * Saem sempre do arquivo final: a mesma cabeca, as mesmas maos e os mesmos ossos, na mesma ordem. Nao levam animacao: o jogo troca so a malha, e o esqueleto do
 * arquivo inteiro continua a mover. Reduzir com a UV da figura nao serve: ela vem em milhares de recortes, e juntar dois pontos por cima de um corte borra o rosto.
 * Aqui a malha e reduzida sem UV, ganha UV nova, e a cor, o relevo e a rugosidade da figura sao assados nela; a mesma imagem vale para a pele, a mao e o punho. */
static const double SMF_FAR[3] = {0.4, 0.12, 0.04}; static const int SMF_FAR_LEAST[3] = {600, 250, 100};      /* parte dos triangulos; o minimo de uma peca solta (mao, punho) */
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
/* a copia l (0 = a mais perto), por conjunto de materiais ligados; cada um vai para a imagem do grupo dele */
static void smf_far_mesh(const SmfHigh *h, int l, const int *set, int ns, const int *grp, const int *lay, GeoMesh **out) {
    const int nm = h->m.nm; GeoMesh *all = smf_work(h); const double D = geo_diag(all); uint8_t *k = GEO_NEW(uint8_t, all->nt); int *n = xalloc((size_t)ns + 1, sizeof *n), *want = xalloc((size_t)ns + 1, sizeof *want), big = 0; long left = (long)(all->nt * SMF_FAR[l]);
    for (int t = 0; t < all->nt; t++) n[set[all->mat[t] / 4]]++; for (int s = 1; s < ns; s++) if (n[s] > n[big]) big = s; long rest = 0;
    for (int s = 0; s < ns; s++) { want[s] = (int)(n[s] * SMF_FAR[l]); if (want[s] < SMF_FAR_LEAST[l]) { want[s] = n[s] < SMF_FAR_LEAST[l] ? n[s] : SMF_FAR_LEAST[l]; left -= want[s]; } else rest += want[s]; } const double f = rest ? si_clamp((double)left / rest, .5, 1) : 1;      /* o que as pecas pequenas ganham sai das grandes */
    for (int s = 0; s < ns; s++) {
        if (!n[s]) continue; for (int t = 0; t < all->nt; t++) k[t] = set[all->mat[t] / 4] == s; GeoMesh *a = geo_copy(all); geo_keep(a, k); geo_compact(a); geo_weld(a, 1e-5 * D); geo_drop_bad(a, NULL, NULL); geo_split_nonmanifold(a);
        if (l > 0 && lay[grp[a->mat[0] / 4]]) { const int c = a->mat[0]; double shut; for (int t = 0; t < a->nt; t++) a->mat[t] = 0; if (!smf_shell(&a, 1, 256, 1, want[s], &shut, 1)) g_si_err[0] = 0; for (int t = 0; t < a->nt; t++) a->mat[t] = c; }      /* de longe, camadas soltas de cabelo e pele viram uma superficie so */
        const int to = want[s] > SMF_FAR_LEAST[l] ? (int)(want[s] * f) : want[s]; GeoSimplify q = {to, 0, 0}; if (a->nt > to) geo_simplify(a, &q, NULL); if (a->nt > 1.3 * to) { smf_crumbs(a, .012 * D, 0); geo_simplify(a, &q, NULL); }
        for (int i = 0; i < nm; i++) { int any = 0; if (set[i] != s) continue; uint8_t *c = GEO_NEW(uint8_t, a->nt); for (int t = 0; t < a->nt; t++) any |= c[t] = a->mat[t] / 4 == i; if (any) { GeoMesh *b = geo_copy(a); geo_keep(b, c); geo_compact(b); if (!out[grp[i]]) out[grp[i]] = geo_new(); geo_append(out[grp[i]], b, NULL); geo_free(b); } free(c); } geo_free(a);
    }
    free(n); free(want); free(k); geo_free(all);
}
static int smf_far(const char *in, const char *base) {
    SmfHigh h; memset(&h, 0, sizeof h); SiModel *m = &h.m; SmfTree tr = {0}; char p[1500], er[200]; const char *name = strrchr(base, '/'); name = name ? name + 1 : base; size_t z; char *d = stu_slurp(in, &z); uint32_t len = 0; StJ *j = NULL; int ok = 0, done = 0;
    for (int l = 1; l < 6; l++) { snprintf(p, sizeof p, "%s_lod%d.glb", base, l); remove(p); } if (d && z > 20) memcpy(&len, d + 12, 4); if (d && z > 20 && len <= z - 20) j = sj_parse(d + 20, len, er, sizeof er); free(d); if (!j) return si_fail("give a .glb file", "%s cannot be read", in); if (!si_load(in, m)) { sj_free(j); return 0; }
    StJ *ex = NULL; { const StJ *o = sj_at(sj_get(sj_at(sj_get(j, "scenes"), 0), "nodes"), 0), *r = sj_at(sj_get(j, "nodes"), o ? (long)o->n : 0); if (sj_get(r, "extras")) ex = sj_copy(sj_get(r, "extras")); } if (ex) { sj_del(ex, "motion"); sj_del(ex, "life"); } StB xs = {0}; if (ex) sj_write(&xs, ex, -1); sj_free(ex);
    if (m->nb && !smf_far_bones(m, j)) si_note(m, "DEFECT: the copies for distance have the bones in another order: bind them by name"); sj_free(j); for (int i = 0; i < m->nc; i++) si_clipfree(&m->C[i]); m->nc = m->nmo = 0;
    const int nm = m->nm; int *set = xalloc((size_t)nm + 1, sizeof *set), *grp = xalloc((size_t)nm + 1, sizeof *grp), *lead = xalloc((size_t)nm + 1, sizeof *lead), *lay = xalloc((size_t)nm + 1, sizeof *lay), ns = 0, ng = 0, had = m->nt; double *A = xalloc((size_t)nm + 1, 8);
    /* uma "parte" por material: o raio so toca o mesmo material, e a mao nao pega a cor da roupa */
    si_clean(m, 0); h.np = nm; h.code = xalloc((size_t)m->nt + 1, sizeof *h.code); for (int t = 0; t < m->nt; t++) { h.code[t] = 4 * m->T[t].mat; A[m->T[t].mat] += si_len(si_tn(m, t)); } smf_open(&h);
    { int np, *pid = si_posid(m, &np), *f = xalloc((size_t)np + 1, sizeof *f); for (int i = 0; i < nm; i++) set[i] = i; for (int t = 0; t < m->nt; t++) for (int c = 0; c < 3; c++) { int *q = &f[pid[m->T[t].v[c]]]; if (!*q) *q = 1 + m->T[t].mat; int a = set[*q - 1], b = set[m->T[t].mat]; if (a != b) for (int i = 0; i < nm; i++) if (set[i] == b) set[i] = a; } free(pid); free(f); int *nw = xalloc((size_t)nm + 1, sizeof *nw); for (int i = 0; i < nm; i++) { if (!nw[set[i]]) nw[set[i]] = ++ns; } for (int i = 0; i < nm; i++) set[i] = nw[set[i]] - 1; free(nw); }
    /* um grupo por imagem de cor; quem nao tem imagem vai com o maior grupo, e passa a ter */
    for (int i = 0; i < nm; i++) { grp[i] = -1; if (!(A[i] > 0) || !smf_tex(&h, m->M[i].tb)) continue; for (int g = 0; g < ng; g++) if (m->M[lead[g]].tb == m->M[i].tb && m->M[lead[g]].alpha == m->M[i].alpha) { grp[i] = g; if (A[i] > A[lead[g]]) lead[g] = i; } if (grp[i] < 0) { grp[i] = ng; lead[ng++] = i; } }
    if (!ng) { for (int i = 0; i < nm; i++) if (A[i] > A[lead[0]]) lead[0] = i; ng = 1; } { int b = 0; for (int g = 1; g < ng; g++) if (m->M[lead[g]].alpha == 0 && (m->M[lead[b]].alpha || A[lead[g]] > A[lead[b]])) b = g; for (int i = 0; i < nm; i++) if (grp[i] < 0) grp[i] = b; }
    if (!m->nt) { si_fail("export the model again", "nothing can be seen"); goto end; }
    for (int g = 0; g < ng; g++) { int k = 0; for (int i = 0; i < nm; i++) k += grp[i] == g && A[i] > 0 && smf_tex(&h, m->M[i].tb) != NULL; if (k > 1) { lay[g] = 1; for (int t = 0; t < m->nt; t++) if (grp[m->T[t].mat] == g && smf_tex(&h, m->M[m->T[t].mat].tb)) h.code[t] = 4 * lead[g]; const int x = smf_far_hidden(&h, grp, g); if (x) printf("%s: %d triangles inside, which nobody sees, are not in the copies\n", m->M[lead[g]].name, x); } } tr = smf_tree(&h);
    for (int l = 0; l < 3; l++) {
        GeoMesh **L = xalloc((size_t)ng, sizeof *L); SiModel c; memset(&c, 0, sizeof c); c.B = m->B; c.nb = m->nb; c.unit = m->unit; c.up = m->up; c.has_uv = c.has_n = 1; c.O = m->O; c.no = 1; c.M = xalloc((size_t)ng, sizeof *c.M); c.I = xalloc(4 * (size_t)ng, sizeof *c.I); int most = 0; ok = 1; smf_far_mesh(&h, l, set, ns, grp, lay, L);
        for (int g = 0; g < ng && ok; g++) {
            GeoMesh *w = L[g]; if (!w || !w->nt) continue; const Img *im = smf_tex(&h, m->M[lead[g]].tb); int side = im ? (im->w > im->h ? im->w : im->h) >> (l + 1) : 512, W = 512, ch; double fill; while (W < side) W *= 2; if (W > most) most = W; if (!(ok = smf_unwrap(w, W, &ch, &fill))) break;
            SmfMaps mp = smf_bake(&h, &tr, w, W, 2, .01 * geo_diag(w), 0, lay[g] && l > 0 ? .005 * geo_diag(w) : 0, NULL); const int alpha = m->M[lead[g]].alpha; SmfPng png = smf_png(&mp, alpha); smf_maps_free(&mp);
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
