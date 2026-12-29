/* ---------- studio/gen/subdiv.c: subdivisao de Loop e de Catmull-Clark (docs/studio/generate.md) ----------
 * Trabalha num objeto do SiModel. A posicao segue a regra da superficie; UV, cor, pesos e a normal das formas sao interpolados; o deslocamento das formas
 * (morfos) passa pela mesma regra da posicao, que e linear. Costura de UV: as copias do mesmo ponto andam juntas, porque a conta e feita sobre pontos soldados.
 * Borda aberta e aresta viva (o arquivo tem normais diferentes dos dois lados) viram curva: nada encolhe para dentro delas alem disso. */
typedef struct { int a, b, n, hard, va, vb; double m[3]; } SdEdge;      /* pontos soldados; va, vb: vertices da 1a face que a usou; m: soma dos pontos de face (CC) */
typedef struct { uint64_t *k; int *v, cap, n; } SdMap;
static void sd_map(SdMap *h, int n) { h->cap = 1024; while (h->cap < n * 2 + 8) h->cap *= 2; h->k = xalloc((size_t)h->cap, 8); h->v = xalloc((size_t)h->cap, sizeof *h->v); h->n = 0; }
static int sd_get(SdMap *h, int a, int b, int *isnew) {      /* numero do par, na ordem em que apareceu. A chave 0 e livre: soma-se 1 */
    if (a > b) { const int q = a; a = b; b = q; }
    const uint64_t k = ((uint64_t)(unsigned)a << 32 | (unsigned)b) + 1; uint64_t x = k * 0x9E3779B97F4A7C15ull; int i = (int)(x >> 33) & (h->cap - 1); while (h->k[i] && h->k[i] != k) i = (i + 1) & (h->cap - 1);
    *isnew = !h->k[i]; if (*isnew) { h->k[i] = k; h->v[i] = h->n++; } return h->v[i];
}
static void sd_unmap(SdMap *h) { free(h->k); free(h->v); }
/* mistura de vertices (menos a posicao): UV, cor, normal, ate 4 ossos */
static SiVx sd_mix(SiModel *m, const int *id, int n) {
    SiVx o = si_vx0(); double c[4] = {0}, r[2] = {0}, w[16]; int j[16], nj = 0; const double q = 1.0 / n; int morph = 0;
    for (int i = 0; i < n; i++) {
        const SiVx *v = &m->V[id[i]]; for (int k = 0; k < 3; k++) { o.p[k] += (float)(v->p[k] * q); o.n[k] += (float)(v->n[k] * q); } for (int k = 0; k < 2; k++) o.t[k] += (float)(v->t[k] * q); for (int k = 0; k < 4; k++) c[k] += v->c[k] * q; for (int k = 0; k < 2; k++) r[k] += v->mr[k] * q; morph |= v->mid;
        for (int k = 0; k < 4; k++) if (v->w[k] > 0) { int e = 0; while (e < nj && j[e] != v->j[k]) e++; if (e == nj) { j[nj] = v->j[k]; w[nj++] = 0; } w[e] += v->w[k] * q; }
    }
    for (int k = 0; k < 4; k++) o.c[k] = (uint16_t)(c[k] + .5); for (int k = 0; k < 2; k++) o.mr[k] = (uint16_t)(r[k] + .5);
    double s = 0; for (int k = 0; k < 4 && k < nj; k++) { int b = k; for (int e = k + 1; e < nj; e++) if (w[e] > w[b]) b = e; const double tw = w[b]; const int tj = j[b]; w[b] = w[k]; j[b] = j[k]; w[k] = tw; j[k] = tj; s += tw; }
    for (int k = 0; k < 4 && k < nj && s > 0; k++) { o.j[k] = (uint16_t)j[k]; o.w[k] = (float)(w[k] / s); }
    if (morph) { o.mid = si_mrow(m); for (int f = 0; f < m->nmo; f++) for (int i = 0; i < n; i++) if (m->V[id[i]].mid) for (int k = 0; k < 6; k++) m->mod[((size_t)o.mid * m->nmo + f) * 6 + k] += (float)(m->mod[((size_t)m->V[id[i]].mid * m->nmo + f) * 6 + k] * q); }
    return o;
}
typedef struct { double s; int t, u, x, y; } SdPair;
static int sd_paircmp(const void *a, const void *b) { const SdPair *p = a, *q = b; return p->s != q->s ? (p->s < q->s ? -1 : 1) : p->t != q->t ? p->t - q->t : p->u - q->u; }
/* junta triangulos em quadrilateros, os mais retangulares primeiro. F: 4 vertices por face (o 4o = -1 num triangulo); devolve quantas faces; *quads = quantos triangulos entraram em par */
static int sd_quads(const SiModel *m, const int *tri, int nt, int *F, int *Ft, int *quads) {
    SdMap h; sd_map(&h, 3 * nt); int *first = xalloc(3 * (size_t)nt + 1, sizeof *first), np = 0; SdPair *P = xalloc(3 * (size_t)nt + 1, sizeof *P); char *used = xalloc((size_t)nt + 1, 1);
    for (int i = 0; i < nt; i++) for (int k = 0; k < 3; k++) {
        const SiT *t = &m->T[tri[i]]; const int x = t->v[k], y = t->v[(k + 1) % 3]; int nw; const int e = sd_get(&h, x, y, &nw); if (nw) { first[e] = 3 * i + k; continue; }
        const int f = first[e]; if (f < 0) continue; const SiT *u = &m->T[tri[f / 3]]; if (u->mat != t->mat || u->v[f % 3] != y) continue;
        const SiV a = si_f3(m->V[t->v[(k + 2) % 3]].p), b = si_f3(m->V[x].p), c = si_f3(m->V[u->v[(f % 3 + 2) % 3]].p), d = si_f3(m->V[y].p), q[4] = {a, b, c, d}; double w = 0; SiV n[4];
        for (int z = 0; z < 4; z++) { const SiV g = si_sub(q[(z + 3) & 3], q[z]), l = si_sub(q[(z + 1) & 3], q[z]); w = si_max(w, fabs(si_dot(g, l)) / (si_len(g) * si_len(l) + 1e-30)); n[z] = si_unit(si_cross(l, g)); }
        if (w < .85 && si_dot(n[0], n[2]) > .6 && si_dot(n[1], n[3]) > .6) P[np++] = (SdPair){w, f / 3, i, x, y}; first[e] = -1;
    }
    qsort(P, (size_t)np, sizeof *P, sd_paircmp); int nf = 0; *quads = 0;
    for (int i = 0; i < np; i++) if (!used[P[i].t] && !used[P[i].u]) {
        int o[2]; for (int z = 0; z < 2; z++) { const int *v = m->T[tri[z ? P[i].t : P[i].u]].v; o[z] = v[0] != P[i].x && v[0] != P[i].y ? v[0] : v[1] != P[i].x && v[1] != P[i].y ? v[1] : v[2]; }
        used[P[i].t] = used[P[i].u] = 1; int *f = F + 4 * nf; f[0] = o[0]; f[1] = P[i].x; f[2] = o[1]; f[3] = P[i].y; Ft[nf++] = tri[P[i].t]; *quads += 2;
    }
    for (int i = 0; i < nt; i++) if (!used[i]) { int *f = F + 4 * nf; memcpy(f, m->T[tri[i]].v, 12); f[3] = -1; Ft[nf++] = tri[i]; }
    sd_unmap(&h); free(first); free(P); free(used); return nf;
}
/* normais do objeto: media das faces que tocam o ponto e que ficam do mesmo lado (60 graus) */
static void sd_normals(SiModel *m, int obj) {
    int np, *pid = si_posid(m, &np), *hd = xalloc((size_t)np + 1, sizeof *hd), *nx = xalloc((size_t)m->nv + 1, sizeof *nx); SiV *s = xalloc((size_t)m->nv + 1, sizeof *s); char *on = xalloc((size_t)m->nv + 1, 1); for (int i = 0; i < np; i++) hd[i] = -1;
    for (int t = 0; t < m->nt; t++) if (m->T[t].obj == obj) { const SiV n = si_tn(m, t); for (int k = 0; k < 3; k++) { const int v = m->T[t].v[k]; s[v] = si_add(s[v], n); if (!on[v]) { on[v] = 1; nx[v] = hd[pid[v]]; hd[pid[v]] = v; } } }
    for (int v = 0; v < m->nv; v++) if (on[v]) { SiV n = {0, 0, 0}; const SiV u = si_unit(s[v]); for (int q = hd[pid[v]]; q >= 0; q = nx[q]) if (q == v || si_dot(si_unit(s[q]), u) > .5) n = si_add(n, s[q]); n = si_unit(n); if (si_len(n) > .5) si_put3(m->V[v].n, n); }
    free(pid); free(hd); free(nx); free(s); free(on);
}
/* um nivel: cada triangulo vira 4. scheme: 'l' Loop, 'c' Catmull-Clark, 0 = Catmull-Clark se a malha e de quadrilateros. Devolve o que usou, 0 = nada a fazer */
static int sd_level(SiModel *m, int obj, int scheme) {
    int nt = 0, *tri = xalloc((size_t)m->nt + 1, sizeof *tri); for (int t = 0; t < m->nt; t++) if (m->T[t].obj == obj) tri[nt++] = t;
    if (!nt) { free(tri); return 0; }
    /* vertices so deste objeto: outro pode usar o mesmo numero */
    { int *mv = xalloc((size_t)m->nv + 1, sizeof *mv); const int nv = m->nv; for (int i = 0; i < nt; i++) for (int k = 0; k < 3; k++) { const int v = m->T[tri[i]].v[k]; if (!mv[v]) { const SiVx x = m->V[v]; mv[v] = si_vadd(m, &x) + 1; } m->T[tri[i]].v[k] = mv[v] - 1; } free(mv); (void)nv; }
    int *F = xalloc(4 * (size_t)nt + 4, sizeof *F), *Ft = xalloc((size_t)nt + 1, sizeof *Ft), quads = 0, nf = 0; if (scheme != 'l') { nf = sd_quads(m, tri, nt, F, Ft, &quads); if (!scheme) scheme = quads > .85 * nt ? 'c' : 'l'; }
    if (scheme == 'l') { nf = nt; for (int i = 0; i < nt; i++) { memcpy(F + 4 * i, m->T[tri[i]].v, 12); F[4 * i + 3] = -1; Ft[i] = tri[i]; } }
    const int cc = scheme == 'c'; int np, *pid = si_posid(m, &np); const int C = 3 + 3 * m->nmo; double *P = xalloc((size_t)np * C + 1, 8); char *seen = xalloc((size_t)np + 1, 1);
    for (int i = 0; i < nf; i++) for (int k = 0; k < 4; k++) { const int v = F[4 * i + k]; if (v < 0 || seen[pid[v]]) continue; const int p = pid[v]; seen[p] = 1; for (int c = 0; c < 3; c++) P[(size_t)p * C + c] = m->V[v].p[c]; if (m->V[v].mid) for (int f = 0; f < m->nmo; f++) for (int c = 0; c < 3; c++) P[(size_t)p * C + 3 + 3 * f + c] = m->mod[((size_t)m->V[v].mid * m->nmo + f) * 6 + c]; }
    /* arestas; faces e lados opostos */
    SdMap he, ha; sd_map(&he, 4 * nf); sd_map(&ha, 4 * nf); SdEdge *E = xalloc(4 * (size_t)nf + 1, sizeof *E); double *EO = xalloc((size_t)(4 * (size_t)nf + 1) * C, 8), *FP = cc ? xalloc((size_t)(nf + 1) * C, 8) : NULL; int *fe = xalloc(4 * (size_t)nf + 4, sizeof *fe), *fa = xalloc(4 * (size_t)nf + 4, sizeof *fa), *AE = xalloc(8 * (size_t)nf + 8, sizeof *AE);
    for (int i = 0; i < nf; i++) {
        const int *f = F + 4 * i, n = f[3] < 0 ? 3 : 4; if (cc) for (int c = 0; c < C; c++) { double s = 0; for (int k = 0; k < n; k++) s += P[(size_t)pid[f[k]] * C + c]; FP[(size_t)i * C + c] = s / n; }
        for (int k = 0; k < n; k++) {
            const int va = f[k], vb = f[(k + 1) % n], a = pid[va], b = pid[vb]; int nw; const int e = sd_get(&he, a, b, &nw); SdEdge *q = &E[e]; if (nw) { q->a = a; q->b = b; q->va = va; q->vb = vb; }
            else { const int sa = pid[q->va] == a ? q->va : q->vb, sb = sa == q->va ? q->vb : q->va; if (si_dot(si_f3(m->V[sa].n), si_f3(m->V[va].n)) < .9 || si_dot(si_f3(m->V[sb].n), si_f3(m->V[vb].n)) < .9) q->hard = 1; }
            q->n++; fe[4 * i + k] = e; const double *o = cc ? FP + (size_t)i * C : P + (size_t)pid[f[(k + 2) % 3]] * C; for (int c = 0; c < C; c++) EO[(size_t)e * C + c] += o[c];
            const int x = sd_get(&ha, va, vb, &nw); fa[4 * i + k] = x; if (nw) { AE[2 * x] = va; AE[2 * x + 1] = vb; }
        }
    }
    const int ne = he.n, na = ha.n; int hard = 0; for (int e = 0; e < ne; e++) { if (E[e].n != 2) E[e].hard = 1; hard += E[e].hard; }
    /* pontos novos */
    double *EP = xalloc((size_t)(ne + 1) * C, 8), *R = xalloc((size_t)(np + 1) * C, 8), *Q = cc ? xalloc((size_t)(np + 1) * C, 8) : NULL, *H = xalloc((size_t)(np + 1) * C, 8); int *val = xalloc((size_t)np + 1, sizeof *val), *vf = xalloc((size_t)np + 1, sizeof *vf), *sh = xalloc((size_t)np + 1, sizeof *sh);
    for (int e = 0; e < ne; e++) { const double *a = P + (size_t)E[e].a * C, *b = P + (size_t)E[e].b * C, *o = EO + (size_t)e * C; double *x = EP + (size_t)e * C;
        for (int c = 0; c < C; c++) { x[c] = E[e].hard ? (a[c] + b[c]) / 2 : cc ? (a[c] + b[c] + o[c]) / 4 : (3 * (a[c] + b[c]) + o[c]) / 8; R[(size_t)E[e].a * C + c] += b[c]; R[(size_t)E[e].b * C + c] += a[c]; if (E[e].hard) { H[(size_t)E[e].a * C + c] += b[c]; H[(size_t)E[e].b * C + c] += a[c]; } }
        val[E[e].a]++; val[E[e].b]++; sh[E[e].a] += E[e].hard; sh[E[e].b] += E[e].hard; }
    if (cc) for (int i = 0; i < nf; i++) for (int k = 0; k < 4; k++) if (F[4 * i + k] >= 0) { const int p = pid[F[4 * i + k]]; vf[p]++; for (int c = 0; c < C; c++) Q[(size_t)p * C + c] += FP[(size_t)i * C + c]; }
    for (int p = 0; p < np; p++) if (seen[p]) { const double n = val[p], be = val[p] == 3 ? 3. / 16 : 3. / (8 * n); double *s = P + (size_t)p * C, *r = R + (size_t)p * C, *h = H + (size_t)p * C;      /* R ainda e a soma dos vizinhos */
        for (int c = 0; c < C; c++) { if (sh[p] > 2) break; if (sh[p] == 2) s[c] = (6 * s[c] + h[c]) / 8; else if (cc) { const double mid = (n * s[c] + r[c]) / (2 * n); s[c] = (Q[(size_t)p * C + c] / vf[p] + 2 * mid + (n - 3) * s[c]) / n; } else s[c] = (1 - n * be) * s[c] + be * r[c]; } }
    /* vertices: os antigos andam, um novo por aresta de vertices (a costura tem dois) e um por face */
    const int nv = m->nv; char *mv = xalloc((size_t)nv + 1, 1); int *av = xalloc((size_t)na + 1, sizeof *av), *fv = xalloc((size_t)nf + 1, sizeof *fv);
#define SD_PUT(v, src) do { SiVx *o_ = &m->V[v]; const double *s_ = (src); for (int c = 0; c < 3; c++) o_->p[c] = (float)s_[c]; if (o_->mid) for (int f_ = 0; f_ < m->nmo; f_++) for (int c = 0; c < 3; c++) m->mod[((size_t)o_->mid * m->nmo + f_) * 6 + c] = (float)s_[3 + 3 * f_ + c]; } while (0)
    for (int x = 0; x < na; x++) { const SiVx q = sd_mix(m, AE + 2 * x, 2); av[x] = si_vadd(m, &q); }
    if (cc) for (int i = 0; i < nf; i++) { const SiVx q = sd_mix(m, F + 4 * i, F[4 * i + 3] < 0 ? 3 : 4); fv[i] = si_vadd(m, &q); SD_PUT(fv[i], FP + (size_t)i * C); }
    for (int i = 0; i < nf; i++) for (int k = 0; k < 4; k++) { const int v = F[4 * i + k]; if (v < 0) continue; SD_PUT(av[fa[4 * i + k]], EP + (size_t)fe[4 * i + k] * C); if (!mv[v]) { mv[v] = 1; SD_PUT(v, P + (size_t)pid[v] * C); } }
#undef SD_PUT
    /* faces: a do 1o triangulo troca de lugar, as outras entram no fim */
    SiT *N = xalloc((size_t)m->nt + 8 * (size_t)nf + 1, sizeof *N); int k0 = 0; for (int t = 0; t < m->nt; t++) if (m->T[t].obj != obj) N[k0++] = m->T[t];
    for (int i = 0; i < nf; i++) { const int *f = F + 4 * i, n = f[3] < 0 ? 3 : 4, mat = m->T[Ft[i]].mat; int e[4]; for (int k = 0; k < n; k++) e[k] = av[fa[4 * i + k]];
        if (cc) for (int k = 0; k < n; k++) { const int z = e[(k + n - 1) % n]; N[k0++] = (SiT){{f[k], e[k], fv[i]}, mat, obj}; N[k0++] = (SiT){{f[k], fv[i], z}, mat, obj}; }
        else { for (int k = 0; k < 3; k++) N[k0++] = (SiT){{f[k], e[k], e[(k + 2) % 3]}, mat, obj}; N[k0++] = (SiT){{e[0], e[1], e[2]}, mat, obj}; } }
    free(m->T); m->T = N; m->nt = k0; m->ct = m->nt;
    free(tri); free(F); free(Ft); free(pid); free(P); free(seen); sd_unmap(&he); sd_unmap(&ha); free(E); free(EO); free(FP); free(fe); free(fa); free(AE); free(EP); free(R); free(Q); free(H); free(val); free(vf); free(sh); free(mv); free(av); free(fv); (void)hard;
    sd_normals(m, obj); return scheme;
}
