/* ---------- body/motion_broad.c: fase larga ----------
 * Duas estruturas para o mesmo trabalho (achar os pares de caixas que se tocam sem testar todos):
 * - varredura e poda (Baraff 1992): ordena pelo eixo de maior variancia; boa quando quase tudo se move;
 * - arvore dinamica de caixas com folga: insercao pelo menor aumento de area (Goldsmith e Salmon 1987) e rotacoes;
 *   objeto parado nao custa nada e a mesma arvore responde raios e varreduras. */
typedef struct { int a, b; } MoPair;
typedef struct { MoPair *v; int n, cap; } MoPairs;
static void mo_pair(MoPairs *p, int a, int b) {
    p->v = mo_grow(p->v, &p->cap, p->n + 1, sizeof *p->v);
    p->v[p->n].a = a < b ? a : b; p->v[p->n].b = a < b ? b : a; p->n++;
}
static int mo_pair_cmp(const void *x, const void *y) {
    const MoPair *a = x, *b = y;
    return a->a != b->a ? (a->a < b->a ? -1 : 1) : a->b != b->b ? (a->b < b->b ? -1 : 1) : 0;
}
typedef struct { double lo; int i; } MoSapKey;
static int mo_sap_cmp(const void *x, const void *y) { const MoSapKey *a = x, *b = y; return a->lo < b->lo ? -1 : a->lo > b->lo ? 1 : a->i - b->i; }
static void mo_sap(const MoBB *bb, int n, MoPairs *out) {
    if (n < 2) return;
    MoV m = {0, 0, 0}, s = {0, 0, 0};
    for (int i = 0; i < n; i++) { const MoV c = mo_mul(mo_add(bb[i].lo, bb[i].hi), 0.5); m = mo_add(m, c); s = mo_add(s, mo_v(c.x * c.x, c.y * c.y, c.z * c.z)); }
    m = mo_mul(m, 1.0 / n); s = mo_mul(s, 1.0 / n);
    const MoV var = mo_v(s.x - m.x * m.x, s.y - m.y * m.y, s.z - m.z * m.z);
    const int ax = var.x >= var.y && var.x >= var.z ? 0 : var.y >= var.z ? 1 : 2;
    MoSapKey *k = malloc((size_t)n * sizeof *k);
    if (!k) return;
    for (int i = 0; i < n; i++) { k[i].lo = mo_axis(bb[i].lo, ax); k[i].i = i; }
    qsort(k, (size_t)n, sizeof *k, mo_sap_cmp);
    for (int i = 0; i < n; i++) {
        const double hi = mo_axis(bb[k[i].i].hi, ax);
        for (int j = i + 1; j < n && k[j].lo <= hi; j++)
            if (mo_bb_hit(bb[k[i].i], bb[k[j].i])) mo_pair(out, k[i].i, k[j].i);
    }
    free(k);
}

typedef struct { MoBB bb; int parent, l, r, height, id; } MoNode;     /* folha: l == -1, height 0; livre: height -1 */
typedef struct { MoNode *v; int n, cap, root, free; double margin; } MoTree;
static void mo_tree_init(MoTree *t, double margin) { memset(t, 0, sizeof *t); t->root = t->free = -1; t->margin = margin; }
static void mo_tree_free(MoTree *t) { free(t->v); mo_tree_init(t, t->margin); }
static int mo_node_new(MoTree *t) {
    int i = t->free;
    if (i >= 0) t->free = t->v[i].parent;
    else { t->v = mo_grow(t->v, &t->cap, t->n + 1, sizeof *t->v); i = t->n++; }
    MoNode *n = &t->v[i]; memset(n, 0, sizeof *n); n->parent = n->l = n->r = -1; n->id = -1;
    return i;
}
static void mo_node_free(MoTree *t, int i) { t->v[i].parent = t->free; t->v[i].height = -1; t->free = i; }
static void mo_node_fit(MoTree *t, int i) {
    MoNode *n = &t->v[i]; const MoNode *a = &t->v[n->l], *b = &t->v[n->r];
    n->bb = mo_bb_join(a->bb, b->bb); n->height = 1 + (a->height > b->height ? a->height : b->height);
}
/* sobe o filho mais alto quando a diferenca de altura passa de 1 (rotacao AVL) */
static int mo_node_balance(MoTree *t, int ia) {
    MoNode *v = t->v;
    if (v[ia].l < 0 || v[ia].height < 2) return ia;
    const int bal = v[v[ia].r].height - v[v[ia].l].height;
    if (bal >= -1 && bal <= 1) return ia;
    const int up = bal > 1 ? v[ia].r : v[ia].l, p = v[ia].parent;
    int f = v[up].l, g = v[up].r;
    if (v[f].height < v[g].height) { const int s = f; f = g; g = s; }     /* f, o mais alto, fica; g desce */
    if (bal > 1) v[ia].r = g; else v[ia].l = g;
    v[g].parent = ia; v[up].l = ia; v[up].r = f; v[ia].parent = up; v[f].parent = up; v[up].parent = p;
    if (p < 0) t->root = up; else if (v[p].l == ia) v[p].l = up; else v[p].r = up;
    mo_node_fit(t, ia); mo_node_fit(t, up);
    return up;
}
static void mo_tree_fix(MoTree *t, int i) { while (i >= 0) { i = mo_node_balance(t, i); mo_node_fit(t, i); i = t->v[i].parent; } }
static void mo_leaf_in(MoTree *t, int leaf) {
    if (t->root < 0) { t->root = leaf; t->v[leaf].parent = -1; return; }
    const MoBB bb = t->v[leaf].bb;
    int i = t->root;
    while (t->v[i].l >= 0) {
        const MoNode *n = &t->v[i];
        const double all = mo_bb_area(mo_bb_join(n->bb, bb)), here = 2 * all, push = 2 * (all - mo_bb_area(n->bb));
        double c[2];
        for (int k = 0; k < 2; k++) {
            const MoNode *ch = &t->v[k ? n->r : n->l]; const double u = mo_bb_area(mo_bb_join(ch->bb, bb));
            c[k] = push + (ch->l < 0 ? u : u - mo_bb_area(ch->bb));
        }
        if (here < c[0] && here < c[1]) break;
        i = c[0] < c[1] ? n->l : n->r;
    }
    const int p = t->v[i].parent, q = mo_node_new(t);
    t->v[q].parent = p; t->v[q].l = i; t->v[q].r = leaf; t->v[i].parent = q; t->v[leaf].parent = q;
    if (p < 0) t->root = q; else if (t->v[p].l == i) t->v[p].l = q; else t->v[p].r = q;
    mo_tree_fix(t, q);
}
static void mo_leaf_out(MoTree *t, int leaf) {
    const int p = t->v[leaf].parent;
    if (p < 0) { t->root = -1; return; }
    const int g = t->v[p].parent, s = t->v[p].l == leaf ? t->v[p].r : t->v[p].l;
    t->v[s].parent = g;
    if (g < 0) t->root = s; else if (t->v[g].l == p) t->v[g].l = s; else t->v[g].r = s;
    mo_node_free(t, p); mo_tree_fix(t, g);
}
/* devolve a folha; id e do chamador */
static int mo_tree_add(MoTree *t, MoBB bb, int id) { const int i = mo_node_new(t); t->v[i].bb = mo_bb_fat(bb, t->margin); t->v[i].id = id; mo_leaf_in(t, i); return i; }
static void mo_tree_del(MoTree *t, int leaf) { mo_leaf_out(t, leaf); mo_node_free(t, leaf); }
/* so mexe na arvore quando a caixa sai da folga; devolve 1 se mexeu */
static int mo_tree_move(MoTree *t, int leaf, MoBB bb) {
    if (mo_bb_in(t->v[leaf].bb, bb)) return 0;
    mo_leaf_out(t, leaf); t->v[leaf].bb = mo_bb_fat(bb, t->margin); mo_leaf_in(t, leaf);
    return 1;
}
/* percurso com pilha; fn devolve 0 para parar. A altura e logaritmica, 256 posicoes sobram */
typedef int (*MoHitFn)(void *u, int id);
static void mo_tree_query(const MoTree *t, MoBB bb, MoHitFn fn, void *u) {
    int st[256], sp = 0;
    if (t->root >= 0) st[sp++] = t->root;
    while (sp) {
        const MoNode *n = &t->v[st[--sp]];
        if (!mo_bb_hit(n->bb, bb)) continue;
        if (n->l < 0) { if (!fn(u, n->id)) return; }
        else if (sp < 254) { st[sp++] = n->l; st[sp++] = n->r; }
    }
}
/* raio: fn devolve o novo tmax (encurta conforme acha) */
typedef double (*MoRayFn)(void *u, int id, double tmax);
static void mo_tree_ray(const MoTree *t, MoV o, MoV d, double tmax, MoRayFn fn, void *u) {
    int st[256], sp = 0;
    if (t->root >= 0) st[sp++] = t->root;
    while (sp) {
        const MoNode *n = &t->v[st[--sp]];
        if (!mo_bb_ray(n->bb, o, d, tmax, NULL)) continue;
        if (n->l < 0) tmax = fn(u, n->id, tmax);
        else if (sp < 254) {      /* o filho mais perto sai primeiro da pilha */
            double tl = MO_INF, tr = MO_INF;
            mo_bb_ray(t->v[n->l].bb, o, d, tmax, &tl); mo_bb_ray(t->v[n->r].bb, o, d, tmax, &tr);
            st[sp++] = tl < tr ? n->r : n->l; st[sp++] = tl < tr ? n->l : n->r;
        }
    }
}
/* todos os pares cujas caixas com folga se tocam: cada folha pergunta a arvore */
typedef struct { MoPairs *out; int me; } MoSelf;
static int mo_tree_self(void *u, int id) { MoSelf *s = u; if (id > s->me) mo_pair(s->out, s->me, id); return 1; }
static void mo_tree_pairs(const MoTree *t, MoPairs *out) {
    for (int i = 0; i < t->n; i++) if (t->v[i].height == 0 && t->v[i].l < 0) { MoSelf s = {out, t->v[i].id}; mo_tree_query(t, t->v[i].bb, mo_tree_self, &s); }
}
