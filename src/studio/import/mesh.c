/* ---------- studio/import/mesh.c: limpeza, normais, medidas e reducao da malha ---------- */
typedef struct { int tris, verts, pieces, open, multi, flipped, thin; double area; } SiStat;      /* open: arestas com 1 triangulo; multi: com 3 ou mais; flipped: vizinhos em sentidos opostos */
static uint64_t si_hash(const void *p, size_t n) { const uint8_t *b = p; uint64_t h = 1469598103934665603ull; for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 1099511628211ull; return h ^ h >> 29; }
/* grupo de cada item por igualdade de bytes; devolve quantos grupos */
static int si_group(const void *base, size_t stride, size_t len, int n, int *id) {
    size_t cap = 16; while (cap < (size_t)n * 2) cap *= 2;
    int *h = xalloc(cap, sizeof *h), k = 0, *rep = xalloc((size_t)n + 1, sizeof *rep); const uint8_t *b = base;
    for (int i = 0; i < n; i++) {
        size_t s = si_hash(b + (size_t)i * stride, len) & (cap - 1);
        while (h[s] && memcmp(b + (size_t)rep[h[s] - 1] * stride, b + (size_t)i * stride, len)) s = (s + 1) & (cap - 1);
        if (!h[s]) { rep[k] = i; h[s] = ++k; }
        id[i] = h[s] - 1;
    }
    free(h); free(rep); return k;
}
static int *si_posid(const SiModel *m, int *np) {
    float *q = xalloc((size_t)m->nv * 3 + 3, 4); for (int i = 0; i < m->nv; i++) for (int k = 0; k < 3; k++) { const float f = m->V[i].p[k]; q[3 * i + k] = f == 0 ? 0 : f; }      /* -0 e 0 no mesmo grupo */
    int *id = xalloc((size_t)m->nv + 1, sizeof *id); *np = si_group(q, 12, 12, m->nv, id); free(q); return id;
}
static int si_find(int *u, int a) { while (u[a] != a) { u[a] = u[u[a]]; a = u[a]; } return a; }
/* peca (partes ligadas pela posicao) de cada grupo de posicao */
static int *si_pieces(const SiModel *m, const int *pid, int np, int *npc) {
    int *u = xalloc((size_t)np + 1, sizeof *u), *o = xalloc((size_t)np + 1, sizeof *o), c = 0;
    for (int i = 0; i < np; i++) u[i] = i;
    for (int t = 0; t < m->nt; t++) for (int k = 1; k < 3; k++) { const int a = si_find(u, pid[m->T[t].v[0]]), b = si_find(u, pid[m->T[t].v[k]]); if (a != b) u[a < b ? b : a] = a < b ? a : b; }
    for (int i = 0; i < np; i++) { const int r = si_find(u, i); if (r == i) o[i] = c++; else o[i] = o[r]; }      /* a raiz e sempre o menor */
    *npc = c; free(u); return o;
}
typedef struct { int a, b, t; } SiEd;      /* a < b; t: triangulo, ou ~triangulo se ele percorre de b para a */
static int si_edcmp(const void *x, const void *y) { const SiEd *p = x, *q = y; return p->a != q->a ? (p->a < q->a ? -1 : 1) : p->b != q->b ? (p->b < q->b ? -1 : 1) : p->t < q->t ? -1 : p->t > q->t; }
static SiEd *si_edges(const SiModel *m, const int *pid, int *n) {
    SiEd *e = xalloc(3 * (size_t)m->nt + 1, sizeof *e); int k = 0;
    for (int t = 0; t < m->nt; t++) for (int c = 0; c < 3; c++) { const int a = pid[m->T[t].v[c]], b = pid[m->T[t].v[(c + 1) % 3]]; if (a != b) e[k++] = (SiEd){a < b ? a : b, a < b ? b : a, a < b ? t : ~t}; }
    qsort(e, (size_t)k, sizeof *e, si_edcmp); *n = k; return e;
}
static int si_edrun(const SiEd *e, int ne, int i, int *fwd) { int j = i; *fwd = 0; while (j < ne && e[j].a == e[i].a && e[j].b == e[i].b) { *fwd += e[j].t >= 0; j++; } return j; }
static SiStat si_stat(const SiModel *m) {
    SiStat s; memset(&s, 0, sizeof s); int np, ne, npc, f; int *pid = si_posid(m, &np), *pc = si_pieces(m, pid, np, &npc); SiEd *e = si_edges(m, pid, &ne); char *live = xalloc((size_t)npc + 1, 1);
    s.tris = m->nt; s.verts = m->nv;
    for (int t = 0; t < m->nt; t++) { live[pc[pid[m->T[t].v[0]]]] = 1; const double a = si_len(si_tn(m, t)) / 2; s.area += a; if (a < 1e-14) s.thin++; }
    for (int i = 0; i < npc; i++) s.pieces += live[i];
    for (int i = 0, j; i < ne; i = j) { j = si_edrun(e, ne, i, &f); if (j - i == 1) s.open++; else if (j - i > 2) s.multi++; else if (f != 1) s.flipped++; }
    free(e); free(pid); free(pc); free(live); return s;
}
static void si_compact(SiModel *m) {      /* solda vertices identicos, tira os sem uso */
    int *id = xalloc((size_t)m->nv + 1, sizeof *id); const int k = si_group(m->V, sizeof *m->V, sizeof *m->V, m->nv, id); int *use = xalloc((size_t)k + 1, sizeof *use), n = 0;
    for (int t = 0; t < m->nt; t++) for (int c = 0; c < 3; c++) use[id[m->T[t].v[c]]] = 1;
    for (int i = 0; i < k; i++) use[i] = use[i] ? ++n : 0;
    SiVx *V = xalloc((size_t)n + 1, sizeof *V);
    for (int i = 0; i < m->nv; i++) if (use[id[i]]) V[use[id[i]] - 1] = m->V[i];
    for (int t = 0; t < m->nt; t++) for (int c = 0; c < 3; c++) m->T[t].v[c] = use[id[m->T[t].v[c]]] - 1;
    free(m->V); m->V = V; m->nv = m->cv = n; free(id); free(use);
}
/* normais suaves por posicao, com quina acima de `deg` graus; separa vertices onde a quina exige */
static void si_normals(SiModel *m, double deg) {
    int np; int *pid = si_posid(m, &np), *hd = xalloc((size_t)np + 1, sizeof *hd), *nx = xalloc(3 * (size_t)m->nt + 1, sizeof *nx); const double c0 = cos(deg * SI_PI / 180);
    SiV *fn = xalloc((size_t)m->nt + 1, sizeof *fn), *fu = xalloc((size_t)m->nt + 1, sizeof *fu);
    for (int t = 0; t < m->nt; t++) { fn[t] = si_tn(m, t); fu[t] = si_unit(fn[t]); for (int c = 0; c < 3; c++) { const int p = pid[m->T[t].v[c]]; nx[3 * t + c] = hd[p]; hd[p] = 3 * t + c + 1; } }
    SiVx *V = xalloc(3 * (size_t)m->nt + 1, sizeof *V);
    for (int t = 0; t < m->nt; t++) for (int c = 0; c < 3; c++) {
        SiV s = {0, 0, 0}; const int v = m->T[t].v[c]; for (int q = hd[pid[v]]; q; q = nx[q - 1]) { const int u = (q - 1) / 3; if (si_dot(fu[u], fu[t]) >= c0) s = si_add(s, fn[u]); }
        V[3 * t + c] = m->V[v]; s = si_unit(s); if (si_len(s) < 0.5) s = si_v(0, 1, 0); si_put3(V[3 * t + c].n, s);
    }
    for (int t = 0; t < m->nt; t++) for (int c = 0; c < 3; c++) m->T[t].v[c] = 3 * t + c;
    free(m->V); m->V = V; m->nv = m->cv = 3 * m->nt; free(pid); free(hd); free(nx); free(fn); free(fu); m->has_n = 1; si_compact(m);
}
/* limpeza. keep = a malha original fica (o nivel 0 da importacao): so sai o que nao se desenha (coordenada invalida, triangulo sem area) e so
 * ganha normal o vertice que nao tem. Sem keep (niveis de distancia e pedidos com --tris) saem tambem repetidos e sobras soltas, e normais
 * ruins ou facetadas sao refeitas, porque travam a reducao. */
static void si_clean(SiModel *m, int keep) {
    int bad = 0, k = 0;
    for (int i = 0; i < m->nv; i++) { SiVx *v = &m->V[i]; for (int c = 0; c < 3; c++) if (!si_fin(v->p[c]) || fabsf(v->p[c]) > 1e7f) { v->p[0] = 1e30f; break; } for (int c = 0; c < 2; c++) if (!si_fin(v->t[c])) v->t[c] = 0; for (int c = 0; c < 3; c++) if (!si_fin(v->n[c])) v->n[c] = 0; }
    for (int t = 0; t < m->nt; t++) { const int *v = m->T[t].v; if (m->V[v[0]].p[0] > 1e29f || m->V[v[1]].p[0] > 1e29f || m->V[v[2]].p[0] > 1e29f) bad++; else m->T[k++] = m->T[t]; }
    m->nt = k; if (bad) si_note(m, "%d triangles with invalid coordinates were dropped", bad); if (!m->nt) return;
    SiV lo, hi; si_box(m, &lo, &hi); const double D = si_len(si_sub(hi, lo)); int np, npc, thin = 0, dup = 0; int *pid = si_posid(m, &np), *key = xalloc(3 * (size_t)m->nt + 3, sizeof *key), *id = xalloc((size_t)m->nt + 1, sizeof *id); k = 0;
    for (int t = 0; t < m->nt; t++) {
        int a = pid[m->T[t].v[0]], b = pid[m->T[t].v[1]], c = pid[m->T[t].v[2]]; if (a == b || b == c || a == c || si_len(si_tn(m, t)) < 1e-14 * D * D) { thin++; continue; }
        while (a > b || a > c) { const int q = a; a = b; b = c; c = q; } key[3 * k] = a; key[3 * k + 1] = b; key[3 * k + 2] = c; m->T[k++] = m->T[t];
    }
    m->nt = k; const int ng = si_group(key, 12, 12, k, id); char *seen = xalloc((size_t)ng + 1, 1); k = 0;
    for (int t = 0; t < m->nt; t++) { if (seen[id[t]] && !keep) { dup++; continue; } seen[id[t]] = 1; m->T[k++] = m->T[t]; }
    m->nt = k; free(seen); free(key); free(id);
    int *pc = si_pieces(m, pid, np, &npc), *cnt = xalloc((size_t)npc + 1, sizeof *cnt), ne, f; double *vol = xalloc((size_t)npc + 1, 8); SiV *a0 = xalloc((size_t)npc + 1, sizeof *a0), *a1 = xalloc((size_t)npc + 1, sizeof *a1); char *op = xalloc((size_t)npc + 1, 1);
    for (int i = 0; i < npc; i++) { a0[i] = si_v(1e30, 1e30, 1e30); a1[i] = si_v(-1e30, -1e30, -1e30); }
    for (int t = 0; t < m->nt; t++) { const int c = pc[pid[m->T[t].v[0]]]; cnt[c]++; vol[c] += si_dot(si_sub(si_f3(m->V[m->T[t].v[0]].p), lo), si_tn(m, t)); for (int e = 0; e < 3; e++) { const SiV p = si_f3(m->V[m->T[t].v[e]].p); a0[c] = si_v(si_min(a0[c].x, p.x), si_min(a0[c].y, p.y), si_min(a0[c].z, p.z)); a1[c] = si_v(si_max(a1[c].x, p.x), si_max(a1[c].y, p.y), si_max(a1[c].z, p.z)); } }
    SiEd *e = si_edges(m, pid, &ne); for (int i = 0, j; i < ne; i = j) { j = si_edrun(e, ne, i, &f); if (j - i != 2 || f != 1) op[pc[e[i].a]] = 1; } free(e);
    int crumbs = 0, inv = 0; for (int i = 0; i < npc; i++) if (cnt[i]) { if (!keep && si_len(si_sub(a1[i], a0[i])) < 0.002 * D) { crumbs++; op[i] = 2; } else if (!op[i] && vol[i] < 0) op[i] = 3; else op[i] = 0; } else op[i] = 0;
    /* peca fechada do avesso: vira se as normais do arquivo discordam dos lados, ou se ela e o modelo; senao e de proposito (boca, contorno) */
    int *agree = xalloc((size_t)npc + 1, sizeof *agree); for (int t = 0; t < m->nt && m->has_n; t++) { const SiV n = si_tn(m, t); for (int c = 0; c < 3; c++) agree[pc[pid[m->T[t].v[0]]]] += si_dot(si_f3(m->V[m->T[t].v[c]].n), n) > 0 ? 1 : -1; }
    char *turn = xalloc((size_t)m->nv + 1, 1); for (int i = 0; i < npc; i++) if (op[i] == 3) { if (agree[i] > 0 && cnt[i] * 2 < m->nt) op[i] = 0; else { inv++; if (agree[i] > 0) op[i] = 4; } }
    k = 0; for (int t = 0; t < m->nt; t++) { const int s = op[pc[pid[m->T[t].v[0]]]]; if (s == 2) continue; if (s >= 3) { if (s == 4) for (int c = 0; c < 3; c++) turn[m->T[t].v[c]] = 1; const int q = m->T[t].v[1]; m->T[t].v[1] = m->T[t].v[2]; m->T[t].v[2] = q; } m->T[k++] = m->T[t]; }
    for (int i = 0; i < m->nv; i++) if (turn[i]) for (int c = 0; c < 3; c++) m->V[i].n[c] = -m->V[i].n[c];
    m->nt = k; free(turn); free(agree); free(pc); free(vol); free(a0); free(a1); free(cnt); free(op); free(pid);
    int nb = 0; for (int t = 0; t < m->nt && m->has_n && !keep; t++) { const SiV n = si_unit(si_tn(m, t)); const int two = m->M[m->T[t].mat].two;      /* fio de cabelo e folha tem dois lados e normal inclinada de proposito */
        for (int c = 0; c < 3; c++) { const SiV q = si_f3(m->V[m->T[t].v[c]].n); const double l = si_len(q); if (l < 0.5 || (!two && si_dot(q, n) < -0.2 * l)) nb++; } }
    if (thin) si_note(m, "%d triangles without area were dropped", thin);
    if (dup) si_note(m, "%d repeated triangles were dropped", dup);
    if (crumbs) si_note(m, "%d loose crumbs (under 0.2%% of the size) were dropped", crumbs);
    if (inv) si_note(m, "%d closed pieces were inside out and were turned", inv);
    if (keep && m->has_n) {      /* vertice sem normal: a media das faces que o tocam; os outros ficam como vieram */
        int none = 0; for (int i = 0; i < m->nv; i++) none += si_len(si_f3(m->V[i].n)) < 0.5;
        if (none) {
            int *p2 = si_posid(m, &np); SiV *s = xalloc((size_t)np + 1, sizeof *s); for (int t = 0; t < m->nt; t++) for (int c = 0; c < 3; c++) { SiV *a = &s[p2[m->T[t].v[c]]]; *a = si_add(*a, si_tn(m, t)); }
            for (int i = 0; i < m->nv; i++) if (si_len(si_f3(m->V[i].n)) < 0.5) si_put3(m->V[i].n, si_unit(s[p2[i]]));
            free(p2); free(s);
        }
    } else if (m->has_n && m->nt > 3000) {      /* facetado: cada triangulo com a propria normal numa malha densa; impede a reducao e fica feio */
        si_compact(m); SiVx *z = xalloc((size_t)m->nv + 1, sizeof *z); int *g = xalloc((size_t)m->nv + 1, sizeof *g); memcpy(z, m->V, (size_t)m->nv * sizeof *z); for (int i = 0; i < m->nv; i++) memset(z[i].n, 0, sizeof z[i].n);
        const int ng2 = si_group(z, sizeof *z, sizeof *z, m->nv, g); free(z); free(g); if (m->nv > 1.6 * ng2) { m->has_n = 0; si_note(m, "the surface was faceted (one normal per triangle): it was made smooth"); }
    }
    if (!m->has_n || nb > 0.03 * 3 * m->nt) { if (m->has_n) si_note(m, "%.0f%% of the normals were wrong: they were made again", 100.0 * nb / (3.0 * m->nt)); si_normals(m, m->nt < 3000 ? 40 : 60); }
    else { for (int i = 0; i < m->nv; i++) { SiV q = si_unit(si_f3(m->V[i].n)); if (si_len(q) < 0.5) q = si_v(0, 1, 0); si_put3(m->V[i].n, q); } si_compact(m); }
}

/* ======== reducao: contracao de arestas pelo erro quadratico, sempre para um vertice que ja existe ========
 * Nenhum atributo novo e inventado: UV, cor e pesos sao os do vertice que fica. Uma contracao so vale se cada lado de uma costura
 * de UV tem para onde ir; bordas e trocas de material recebem planos extras. */
typedef struct { double a[10]; } SiQd;
static void si_qplane(SiQd *q, SiV n, double d, double w) { const double v[4] = {n.x, n.y, n.z, d}; int k = 0; for (int i = 0; i < 4; i++) for (int j = i; j < 4; j++) q->a[k++] += w * v[i] * v[j]; }
static double si_qerr(const SiQd *q, SiV p) { const double *a = q->a; return p.x * (a[0] * p.x + 2 * (a[1] * p.y + a[2] * p.z + a[3])) + p.y * (a[4] * p.y + 2 * (a[5] * p.z + a[6])) + p.z * (a[7] * p.z + 2 * a[8]) + a[9]; }
typedef struct { double e; int a, b, va, vb; } SiHp;      /* contrai a em b; va, vb: versoes */
typedef struct { SiHp *h; int n, cap; } SiHeap;
static void si_hpush(SiHeap *h, SiHp x) {
    if (h->n == h->cap) { h->cap = h->cap ? h->cap * 2 : 1024; h->h = realloc(h->h, (size_t)h->cap * sizeof x); if (!h->h) die("out of memory"); }
    int i = h->n++; while (i && h->h[(i - 1) / 2].e > x.e) { h->h[i] = h->h[(i - 1) / 2]; i = (i - 1) / 2; } h->h[i] = x;
}
static SiHp si_hpop(SiHeap *h) {
    const SiHp r = h->h[0], x = h->h[--h->n]; int i = 0;
    for (;;) { int c = 2 * i + 1; if (c >= h->n) break; if (c + 1 < h->n && h->h[c + 1].e < h->h[c].e) c++; if (h->h[c].e >= x.e) break; h->h[i] = h->h[c]; i = c; }
    if (h->n) h->h[i] = x; return r;
}
typedef struct { SiModel *m; int *pid, *hd, *tl, *nx, *ver; SiV *pos; SiQd *q; } SiSm;      /* lista de cantos por posicao; triangulo morto: mat < 0 */
static void si_smedge(SiSm *s, SiHeap *h, int a, int b) {
    SiQd q = s->q[a]; for (int i = 0; i < 10; i++) q.a[i] += s->q[b].a[i];
    const double l = si_len(si_sub(s->pos[a], s->pos[b])), ab = si_qerr(&q, s->pos[b]), ba = si_qerr(&q, s->pos[a]); const int f = ab <= ba;
    si_hpush(h, (SiHp){(f ? ab : ba) + 1e-6 * l * l * l * l, f ? a : b, f ? b : a, s->ver[f ? a : b], s->ver[f ? b : a]});
}
static double si_shape(SiV a, SiV b, SiV c) { const SiV u = si_sub(b, a), v = si_sub(c, a), w = si_sub(c, b); return si_len(si_cross(u, v)) / (si_max(si_dot(u, u), si_max(si_dot(v, v), si_dot(w, w))) + 1e-300); }      /* 0 = agulha */
static int si_smtry(SiSm *s, int a, int b) {      /* contrai a em b se nada vira nem perde a costura; devolve os triangulos que somem */
    SiModel *m = s->m; int wa[64], wb[64], nw = 0, dead = 0;
    for (int c = s->hd[a]; c >= 0; c = s->nx[c]) {
        const SiT *t = &m->T[c / 3]; if (t->mat < 0) continue; int kb = -1; for (int k = 0; k < 3; k++) if (s->pid[t->v[k]] == b) kb = k; if (kb < 0) continue;
        dead++; const int va = t->v[c % 3], vb = t->v[kb]; int f = 0; for (int i = 0; i < nw; i++) f |= wa[i] == va; if (!f) { if (nw == 64) return 0; wa[nw] = va; wb[nw++] = vb; }
    }
    if (!dead) return 0;
    for (int c = s->hd[a]; c >= 0; c = s->nx[c]) {
        const SiT *t = &m->T[c / 3]; if (t->mat < 0) continue; int has = 0, f = 0; for (int k = 0; k < 3; k++) has |= s->pid[t->v[k]] == b; if (has) continue;
        for (int i = 0; i < nw; i++) f |= wa[i] == t->v[c % 3]; if (!f) return 0;
        const SiV p1 = s->pos[s->pid[t->v[(c + 1) % 3]]], p2 = s->pos[s->pid[t->v[(c + 2) % 3]]], n0 = si_cross(si_sub(p1, s->pos[a]), si_sub(p2, s->pos[a])), n1 = si_cross(si_sub(p1, s->pos[b]), si_sub(p2, s->pos[b])); const double l1 = si_len(n1);
        if (l1 < 1e-20 || si_dot(n0, n1) < 0.35 * si_len(n0) * l1) return 0;
        const double q1 = si_shape(s->pos[b], p1, p2); if (q1 < 0.03 && q1 < 0.5 * si_shape(s->pos[a], p1, p2)) return 0;
    }
    int gone = 0, prev = -1;
    for (int c = s->hd[a]; c >= 0;) {
        const int nx = s->nx[c]; SiT *t = &m->T[c / 3]; int kill = t->mat < 0; if (!kill) for (int k = 0; k < 3; k++) if (s->pid[t->v[k]] == b) { t->mat = ~t->mat; gone++; kill = 1; break; }
        if (kill) { if (prev < 0) s->hd[a] = nx; else s->nx[prev] = nx; if (s->tl[a] == c) s->tl[a] = prev; } else { for (int i = 0; i < nw; i++) if (wa[i] == t->v[c % 3]) { t->v[c % 3] = wb[i]; break; } prev = c; }
        c = nx;
    }
    if (s->hd[a] >= 0) { if (s->hd[b] < 0) s->hd[b] = s->hd[a]; else s->nx[s->tl[b]] = s->hd[a]; s->tl[b] = s->tl[a]; s->hd[a] = s->tl[a] = -1; }
    for (int i = 0; i < 10; i++) s->q[b].a[i] += s->q[a].a[i];
    s->ver[a] = -1; s->ver[b]++; return gone;
}
static void si_simplify(SiModel *m, int target) {
    if (m->nt <= target) return;
    int np, ne; SiSm s; memset(&s, 0, sizeof s); s.m = m; s.pid = si_posid(m, &np); s.hd = xalloc((size_t)np + 1, 4); s.tl = xalloc((size_t)np + 1, 4); s.ver = xalloc((size_t)np + 1, 4); s.nx = xalloc(3 * (size_t)m->nt + 1, 4); s.pos = xalloc((size_t)np + 1, sizeof *s.pos); s.q = xalloc((size_t)np + 1, sizeof *s.q);
    for (int i = 0; i < np; i++) s.hd[i] = s.tl[i] = -1;
    for (int i = 0; i < m->nv; i++) s.pos[s.pid[i]] = si_f3(m->V[i].p);
    for (int t = 0; t < m->nt; t++) { const SiV n = si_tn(m, t), u = si_unit(n); for (int c = 0; c < 3; c++) { const int p = s.pid[m->T[t].v[c]], q = 3 * t + c; s.nx[q] = -1; if (s.hd[p] < 0) s.hd[p] = q; else s.nx[s.tl[p]] = q; s.tl[p] = q; si_qplane(&s.q[p], u, -si_dot(u, s.pos[p]), si_len(n) / 2); } }
    SiEd *e = si_edges(m, s.pid, &ne); SiHeap h = {0};
#define SI_ET(k) (e[k].t < 0 ? ~e[k].t : e[k].t)
    for (int i = 0, j, f; i < ne; i = j) {
        int mix = 0; j = si_edrun(e, ne, i, &f); for (int k = i; k < j; k++) mix |= m->T[SI_ET(i)].mat != m->T[SI_ET(k)].mat || m->T[SI_ET(i)].obj != m->T[SI_ET(k)].obj;
        if (j - i == 2 && !mix) continue; const SiV a = s.pos[e[i].a], d = si_sub(s.pos[e[i].b], a);
        for (int k = i; k < j; k++) { const SiV n = si_unit(si_cross(d, si_tn(m, SI_ET(k)))); const double w = si_dot(d, d) * (mix ? 1 : 4); si_qplane(&s.q[e[i].a], n, -si_dot(n, a), w); si_qplane(&s.q[e[i].b], n, -si_dot(n, a), w); }
    }
#undef SI_ET
    for (int i = 0, j, f; i < ne; i = j) { j = si_edrun(e, ne, i, &f); si_smedge(&s, &h, e[i].a, e[i].b); }
    free(e); int live = m->nt;
    while (live > target && h.n) {
        const SiHp x = si_hpop(&h); if (s.ver[x.a] < 0 || s.ver[x.b] < 0 || s.ver[x.a] != x.va || s.ver[x.b] != x.vb) continue;
        int b = x.b, g = si_smtry(&s, x.a, x.b); if (!g) { g = si_smtry(&s, x.b, x.a); b = x.a; } if (!g) continue; live -= g;
        for (int c = s.hd[b]; c >= 0; c = s.nx[c]) { const SiT *t = &m->T[c / 3]; if (t->mat >= 0) for (int k = 1; k < 3; k++) { const int o = s.pid[t->v[(c + k) % 3]]; if (o != b) si_smedge(&s, &h, b, o); } }
    }
    int k = 0; for (int t = 0; t < m->nt; t++) if (m->T[t].mat >= 0) m->T[k++] = m->T[t];
    m->nt = k;
    for (int t = 0; t < m->nt; t++) { const SiV n = si_tn(m, t); for (int c = 0; c < 3; c++) if (si_dot(si_f3(m->V[m->T[t].v[c]].n), n) < 0) { SiVx v = m->V[m->T[t].v[c]]; si_put3(v.n, si_unit(n)); m->T[t].v[c] = si_vadd(m, &v); } }      /* a face virou em relacao a normal original: naquele canto vale a da face */
    free(h.h); free(s.pid); free(s.hd); free(s.tl); free(s.ver); free(s.nx); free(s.pos); free(s.q); si_compact(m);
}

/* ======== lugar, tamanho e direcao ======== */
static void si_turn3(float *t, SiQ r, SiV off) { si_put3(t, si_add(si_qrot(r, si_f3(t)), off)); }
static void si_turnq(float *q, SiQ r) { const SiQ z = si_qmul(r, (SiQ){q[0], q[1], q[2], q[3]}); q[0] = (float)z.x; q[1] = (float)z.y; q[2] = (float)z.z; q[3] = (float)z.w; }
static void si_xform(SiModel *m, SiQ r, double k, SiV off) {      /* p -> r(k p) + off, com esqueleto e animacoes */
    const SiV z = {0, 0, 0}; const float fk = (float)k;
    for (int v = 0; v < m->nv; v++) { for (int c = 0; c < 3; c++) m->V[v].p[c] *= fk; si_turn3(m->V[v].p, r, off); si_turn3(m->V[v].n, r, z); }
    for (size_t i = 0; i < (size_t)m->nmid * (size_t)m->nmo; i++) { float *d = m->mod + 6 * i; for (int c = 0; c < 3; c++) d[c] *= fk; si_turn3(d, r, z); si_turn3(d + 3, r, z); }
    for (int o = 0; o < m->no; o++) { for (int c = 0; c < 3; c++) m->O[o].piv[c] *= fk; si_turn3(m->O[o].piv, r, off); }
    for (int b = 0; b < m->nb; b++) { SiBone *q = &m->B[b]; for (int c = 0; c < 3; c++) q->t[c] *= fk; if (q->parent < 0) { si_turn3(q->t, r, off); si_turnq(q->q, r); } }
    for (int c = 0; c < m->nc; c++) for (int t = 0; t < m->C[c].n; t++) {
        SiTrack *q = &m->C[c].tr[t]; const int root = m->B[q->bone].parent < 0;
        for (int e = 0; e < q->n; e++) { if (q->path == 0) { for (int i = 0; i < 3; i++) q->val[3 * e + i] *= fk; if (root) si_turn3(q->val + 3 * e, r, off); } else if (q->path == 1 && root) si_turnq(q->val + 4 * e, r); }
    }
}
static int si_axis(const char *s, SiV *o) { double g = 1; if (*s == '-') { g = -1; s++; } else if (*s == '+') s++; if (!*s || s[1]) return 0; const char c = (char)(*s | 32); if (c == 'x') *o = si_v(g, 0, 0); else if (c == 'y') *o = si_v(0, g, 0); else if (c == 'z') *o = si_v(0, 0, g); else return 0; return 1; }
/* poe `up` para cima (+Y) */
static void si_upright(SiModel *m, const char *up) {
    SiV u = {0, 1, 0}; if (up && *up) si_axis(up, &u); else if (m->up == 'z') u = si_v(0, 0, 1);
    if (u.y < 0.5) si_xform(m, u.y < -0.5 ? si_qaxis(si_v(1, 0, 0), SI_PI) : si_qarc(u, si_v(0, 1, 0)), 1, si_v(0, 0, 0));
}
static void si_front(SiModel *m, SiV f) { const double a = atan2(f.x, f.z); if (fabs(a) > 1e-6) si_xform(m, si_qaxis(si_v(0, 1, 0), -a), 1, si_v(0, 0, 0)); }      /* gira para que f vire +Z */
static void si_ground(SiModel *m) { SiV lo, hi; si_box(m, &lo, &hi); si_xform(m, (SiQ){0, 0, 0, 1}, 1, si_v(-(lo.x + hi.x) / 2, -lo.y, -(lo.z + hi.z) / 2)); }
