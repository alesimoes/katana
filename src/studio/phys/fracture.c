/* ---------- studio/phys/fracture.c: destruicao ----------
 * Um solido convexo vira celulas de Voronoi que enchem o volume dele sem sobra. Vizinhas ficam ligadas pela area da face comum. A cada
 * passo com carga nova (peso e batidas) resolve-se por onde a forca passa, como numa rede de molas; ligacao que passa da resistencia do
 * material quebra e a conta se repete, entao uma quebra puxa a outra. Grupo solto vira corpo com a velocidade que ja tinha ali. */
typedef struct { GpV c; double m; int shape, anchor; } GpChunk;
typedef struct { int a, b, broken; double area, dist; GpV n, q; } GpBond;      /* n de a para b (espaco do corpo inicial); q = forca de a para b */
typedef struct { double tension, shear, press, density; int rgb; } GpStuff;      /* resistencia em Pa */
typedef struct { GpChunk *c; int nc; GpBond *e; int ne, ce; GpStuff s; double spill; int dirty, broke; } GpFract;      /* spill: energia (J) que espalha os pedacos em cada quebra */

static const struct { const char *name; GpStuff s; double rough; const char *cut; } gp_stuffs[] = {      /* ordem de grandeza de tabela de engenharia; pedaco de jogo, nao laudo */
    {"glass", {3e7, 3e7, 5e8, 2500, 0xBFE3EE}, 0.4, "impact"}, {"stone", {8e6, 1.2e7, 1.2e8, 2600, 0x8F8B84}, 0.8, "even"}, {"concrete", {3e6, 5e6, 3e7, 2400, 0xA9A6A0}, 0.8, "even"},
    {"brick", {2e5, 4e5, 1e7, 1900, 0xA4553D}, 0.7, "brick"}, {"wood", {4e7, 8e6, 4e7, 600, 0x9A6B3F}, 0.6, "splinter"}, {"ice", {1e6, 1e6, 8e6, 917, 0xCDE8F5}, 0.05, "impact"}, {"clay", {2e6, 3e6, 2e7, 1800, 0xB5653C}, 0.7, "even"}};

/* pontos de Voronoi dentro da caixa: even espalha; impact concentra junto de hit; splinter estica no eixo mais longo; brick em fiadas */
static int gp_sites(const GpPoly *p, const char *cut, GpV hit, int n, GpRng *r, GpV *out) {
    GpV lo = p->v[0], hi = lo; for (int i = 1; i < p->nv; i++) { lo = gp_vmin(lo, p->v[i]); hi = gp_vmax(hi, p->v[i]); }
    const GpV e = gp_sub(hi, lo); const double big = gp_max(e.x, gp_max(e.y, e.z)); int k = 0;
    if (!strcmp(cut, "brick")) { const double s = gp_pow(e.x * e.y * e.z / n, 1.0 / 3); const int nz = (int)gp_clamp(floor(e.z / s), 1, n), ny = (int)gp_clamp(floor(sqrt((double)n / nz * 2 * e.y / e.x) + 0.5), 1, n / nz), nx = (int)gp_max(1, floor(n / (double)(ny * nz)));      /* tijolo com o dobro de largura */
        for (int y = 0; y < ny; y++) for (int z = 0; z < nz; z++) for (int x = 0; x < nx && k < n; x++) out[k++] = gp_v(lo.x + e.x * (x + (y & 1 && nx > 1 ? 0.75 : 0.25)) / nx, lo.y + e.y * (y + 0.5) / ny, lo.z + e.z * (z + 0.5) / nz);
        return k; }
    for (int tries = 0; k < n && tries < n * 400; tries++) {
        GpV q = gp_v(gp_range(r, lo.x, hi.x), gp_range(r, lo.y, hi.y), gp_range(r, lo.z, hi.z));
        if (!strcmp(cut, "impact") && k > n / 6) { const double u = gp_u(r); q = gp_mad(hit, gp_dir(r), big * 0.6 * u * u + big * 0.02); }
        int in = 1; for (int f = 0; f < p->nf && in; f++) { const GpV a = gp_norm(gp_poly_area(p, f)); in = gp_dot(a, gp_sub(q, p->v[p->fi[p->fs[f]]])) < 0; }
        for (int i = 0; i < k && in; i++) { const GpV d = gp_sub(q, out[i]); in = gp_dot(d, d) > big * big * 1e-5; }
        if (in) out[k++] = q;
    }
    return k;
}
/* corta p em celulas; cell[i] com a marca da vizinha em cada face interna (>= 0) e -1 nas de fora. stretch encurta a distancia em um eixo */
static void gp_voronoi(const GpPoly *p, const GpV *s, int n, GpV scale, GpPoly *cell) {
    GpKey *k = gp_grow(NULL, sizeof(GpKey) * (size_t)(n + 1));
    for (int i = 0; i < n; i++) {
        cell[i] = gp_poly_copy(p); for (int f = 0; f < cell[i].nf; f++) cell[i].tag[f] = -1;
        int m = 0; for (int j = 0; j < n; j++) if (j != i) { const GpV d = gp_sub(s[j], s[i]); k[m].i = j; k[m++].k = d.x * d.x * scale.x + d.y * d.y * scale.y + d.z * d.z * scale.z; } qsort(k, (size_t)m, sizeof *k, gp_key_cmp);      /* a mais perto primeiro: a celula encolhe logo */
        for (int q = 0; q < m && cell[i].nf; q++) { const int j = k[q].i; double far = 0; for (int v = 0; v < cell[i].nv; v++) { const GpV d = gp_sub(cell[i].v[v], s[i]); far = gp_max(far, d.x * d.x * scale.x + d.y * d.y * scale.y + d.z * d.z * scale.z); } if (k[q].k > 4 * far) break;
            const GpV d = gp_sub(s[j], s[i]), g = gp_v(d.x * scale.x, d.y * scale.y, d.z * scale.z), mid = gp_mul(gp_add(s[i], s[j]), 0.5); const double l = gp_len(g); gp_poly_cut(&cell[i], gp_mul(g, 1 / l), gp_dot(g, mid) / l, j); }
    }
    free(k);
}
static void gp_fract_free(GpFract *f) { if (f) { free(f->c); free(f->e); free(f); } }
/* um corpo so, feito de n pedacos. anchor: pedacos com face neste plano (dot(n, x) = d no espaco de p) ficam presos ao mundo */
static GpFract *gp_fract(GpWorld *w, GpPoly *p, GpX at, GpStuff s, double rough, const char *cut, GpV hit, int n, const double *anchor, uint64_t seed, int *body) {
    GpRng r = {seed}; GpV *site = gp_grow(NULL, sizeof(GpV) * (size_t)(n + 1)); n = gp_sites(p, cut, hit, n, &r, site); GpPoly *cell = gp_zero(sizeof(GpPoly) * (size_t)(n + 1)); GpV sc = gp_v(1, 1, 1);
    if (!strcmp(cut, "splinter")) { GpV lo = p->v[0], hi = lo; for (int i = 1; i < p->nv; i++) { lo = gp_vmin(lo, p->v[i]); hi = gp_vmax(hi, p->v[i]); } const GpV e = gp_sub(hi, lo); if (e.x >= e.y && e.x >= e.z) sc.x = 0.02; else if (e.y >= e.z) sc.y = 0.02; else sc.z = 0.02; }
    gp_voronoi(p, site, n, sc, cell); GpFract *f = gp_zero(sizeof *f); f->s = s; f->c = gp_zero(sizeof(GpChunk) * (size_t)(n + 1)); int *map = gp_grow(NULL, sizeof(int) * (size_t)(n + 1)), any = 0; const int id = gp_body(w, GP_STATIC, at.p, at.q); const GpX zero = {{0, 0, 0}, {0, 0, 0, 1}};
    for (int i = 0; i < n; i++) { map[i] = -1; GpV c; const double v = gp_poly_mass(&cell[i], &c, NULL); if (!(v > 0)) continue; GpHull *h = gp_hull_make(&cell[i]); if (!h) continue;
        GpShape *q = gp_shape(w, id, GP_HULL, zero, s.density); q->hull = h; q->friction = rough; q->rgb = s.rgb; q->chunk = f->nc; map[i] = f->nc; GpChunk *k = &f->c[f->nc++]; k->c = c; k->m = v * s.density; k->shape = w->ns - 1;
        if (anchor) for (int e = 0; e < h->nf; e++) if (h->tag[e] < 0 && gp_dot(h->fn[e], gp_v(anchor[0], anchor[1], anchor[2])) > 0.999 && fabs(h->fd[e] - anchor[3]) < 1e-6) k->anchor = any = 1; }
    for (int i = 0; i < n; i++) for (int e = 0; e < cell[i].nf; e++) { const int j = cell[i].tag[e]; if (j <= i || map[i] < 0 || map[j] < 0) continue; const GpV a = gp_poly_area(&cell[i], e); GpBond b = {map[i], map[j], 0, gp_len(a), 0, gp_norm(a), {0, 0, 0}}; b.dist = gp_max(1e-6, gp_len(gp_sub(f->c[b.b].c, f->c[b.a].c))); if (b.area < 1e-12) continue; GP_ROOM(f->e, f->ne, f->ce, 1); f->e[f->ne++] = b; }
    for (int i = 0; i < n; i++) gp_poly_free(&cell[i]);
    free(cell); free(site); free(map); gp_poly_free(p); w->b[id].type = any ? GP_STATIC : GP_DYN; gp_ready(w, id, 0); f->dirty = 1; if (body) *body = id; return f;
}
/* forcas por ligacao: L u = f por gradiente conjugado, os tres eixos juntos; presos tem deslocamento zero. Num grupo solto cai fora a
 * parte da carga que so acelera o grupo inteiro (carga menos a inercia de cada pedaco soma zero) */
static void gp_flow(const GpFract *f, const int *in, const GpV *load0, int fixed, GpV *u) {
    const int n = f->nc; int *g = gp_grow(NULL, sizeof(int) * (size_t)n); GpV *load = gp_zero(sizeof(GpV) * (size_t)n * 2), *sum = load + n; double *M = gp_zero(sizeof(double) * (size_t)n); for (int i = 0; i < n; i++) g[i] = i;
    for (int k = 0; k < f->ne; k++) if (!f->e[k].broken && in[f->e[k].a]) g[gp_find(g, f->e[k].a)] = gp_find(g, f->e[k].b);
    for (int i = 0; i < n; i++) if (in[i]) { const int c = gp_find(g, i); sum[c] = gp_add(sum[c], load0[i]); if (fixed && f->c[i].anchor) M[c] = 1e300; else M[c] += f->c[i].m; }
    for (int i = 0; i < n; i++) if (in[i]) { const int c = gp_find(g, i); load[i] = M[c] < 1e299 ? gp_mad(load0[i], sum[c], -f->c[i].m / M[c]) : load0[i]; }
    GpV *r = gp_zero(sizeof(GpV) * (size_t)n * 3), *p = r + n, *Ap = p + n; double *dg = gp_zero(sizeof(double) * (size_t)n), rz = 0, r0 = 0;
#define GP_FREE(i) (in[i] && !(fixed && f->c[i].anchor))
    for (int k = 0; k < f->ne; k++) { const GpBond *b = &f->e[k]; if (b->broken) continue; const double g = b->area / b->dist; dg[b->a] += g; dg[b->b] += g; }
    for (int i = 0; i < n; i++) { u[i] = gp_v(0, 0, 0); if (!GP_FREE(i) || !(dg[i] > 0)) continue; r[i] = load[i]; p[i] = gp_mul(r[i], 1 / dg[i]); rz += gp_dot(r[i], p[i]); } r0 = rz;
    for (int it = 0; it < 4 * n + 20 && rz > 1e-20 * r0 && rz > 0; it++) {
        for (int i = 0; i < n; i++) Ap[i] = gp_v(0, 0, 0);
        for (int k = 0; k < f->ne; k++) { const GpBond *b = &f->e[k]; if (b->broken || !in[b->a]) continue; const GpV d = gp_mul(gp_sub(p[b->a], p[b->b]), b->area / b->dist); Ap[b->a] = gp_add(Ap[b->a], d); Ap[b->b] = gp_sub(Ap[b->b], d); }
        double pa = 0; for (int i = 0; i < n; i++) if (GP_FREE(i)) pa += gp_dot(p[i], Ap[i]); if (!(pa > 0)) break;
        const double al = rz / pa; double nz = 0; for (int i = 0; i < n; i++) if (GP_FREE(i) && dg[i] > 0) { u[i] = gp_mad(u[i], p[i], al); r[i] = gp_mad(r[i], Ap[i], -al); nz += gp_dot(r[i], r[i]) / dg[i]; }
        const double be = nz / rz; rz = nz; for (int i = 0; i < n; i++) if (GP_FREE(i) && dg[i] > 0) p[i] = gp_mad(gp_mul(r[i], 1 / dg[i]), p[i], be);
    }
    free(r); free(dg); free(g); free(load); free(M);
}
#define GP_KNOCK 0.003              /* batida (mais de 1 m/s) entrega o impulso neste tempo, nao no passo inteiro; ordem de grandeza de choque duro */
static int gp_split(GpWorld *w, GpFract *f, int id, const int *in) {      /* separa os grupos soltos do corpo id; devolve quantos corpos novos */
    const int n = f->nc; int *u = gp_grow(NULL, sizeof(int) * (size_t)n), made = 0, keep = -1; double best = -1, *m = gp_zero(sizeof(double) * (size_t)n); for (int i = 0; i < n; i++) u[i] = i;
    for (int k = 0; k < f->ne; k++) if (!f->e[k].broken && in[f->e[k].a]) { const int a = gp_find(u, f->e[k].a), b = gp_find(u, f->e[k].b); if (a < b) u[b] = a; else u[a] = b; }
    const int fixed = w->b[id].type == GP_STATIC; if (fixed) { int a = -1; for (int i = 0; i < n; i++) if (in[i] && f->c[i].anchor) { const int g = gp_find(u, i); if (a < 0) a = g; else if (g != a) { if (g < a) { u[a] = g; a = g; } else u[g] = a; } } keep = a; }      /* tudo que segue preso fica no mesmo corpo parado */
    for (int i = 0; i < n; i++) if (in[i]) m[gp_find(u, i)] += f->c[i].m;
    const int held = keep >= 0; if (!held) for (int i = 0; i < n; i++) if (m[i] > best) { best = m[i]; keep = i; }
    const GpX x = w->b[id].x; const GpV v = w->b[id].v, om = w->b[id].w, org = w->b[id].org; int groups = 0; double tot = 0; GpV cm = {0, 0, 0}; for (int i = 0; i < n; i++) groups += in[i] && m[i] > 0;
    if (groups < 2 && (held || !fixed)) { free(u); free(m); return 0; }
    int *first = gp_grow(NULL, sizeof(int) * (size_t)(n + 1)), nb = 0;
    for (int g = 0; g < n; g++) { if (!(m[g] > 0) || g == keep) continue; const int q = gp_body(w, GP_DYN, x.p, x.q); w->b[q].org = org; w->b[q].tag = w->b[id].tag; for (int i = 0; i < n; i++) if (in[i] && gp_find(u, i) == g) w->s[f->c[i].shape].body = q; first[nb++] = q; made++; }
    if (!held) { w->b[id].type = GP_DYN; first[nb++] = id; }
    gp_ready(w, id, 0); for (int k = 0; k < nb; k++) { if (first[k] != id) gp_ready(w, first[k], 0); GpBody *b = &w->b[first[k]]; b->w = om; b->v = gp_add(v, gp_cross(om, gp_sub(b->x.p, x.p))); gp_wake(w, first[k]); tot += b->m; cm = gp_mad(cm, b->x.p, b->m); }
    if (f->spill > 0 && nb > 1 && tot > 0) { cm = gp_mul(cm, 1 / tot); double I = 0; for (int k = 0; k < nb; k++) { const GpV d = gp_sub(w->b[first[k]].x.p, cm); I += w->b[first[k]].m * gp_dot(d, d); } if (I > 0) { const double k0 = sqrt(2 * f->spill / I); for (int k = 0; k < nb; k++) { GpBody *b = &w->b[first[k]]; b->v = gp_mad(b->v, gp_sub(b->x.p, cm), k0); } } }      /* afastar do centro nao muda o momento */
    for (int i = 0; i < w->m.n; i++) { const int a = w->s[w->m.m[i].a].body, b = w->s[w->m.m[i].b].body; if (w->b[a].type == GP_DYN) gp_wake(w, a); if (w->b[b].type == GP_DYN) gp_wake(w, b); }
    w->joins_dirty = 1; free(first); free(u); free(m); return made + (!held && fixed);
}
/* gancho de comeco de passo: usa as batidas do passo anterior */
static void gp_fract_step(GpWorld *w, void *ctx, double dt) {
    GpFract *f = ctx; const int n = f->nc; GpV *load = gp_zero(sizeof(GpV) * (size_t)n * 2), *u = load + n; int *in = gp_grow(NULL, sizeof(int) * (size_t)n * 2), *seen = in + n; memset(seen, 0, sizeof(int) * (size_t)n); double *hit = gp_zero(sizeof(double) * (size_t)n);
    int *of = gp_grow(NULL, sizeof(int) * (size_t)(w->ns + 1)); for (int i = 0; i < w->ns; i++) of[i] = -1; for (int i = 0; i < n; i++) of[f->c[i].shape] = i;
    for (int i = 0; i < w->m.n; i++) { const GpMan *m = &w->m.m[i]; if (w->s[m->a].dead || w->s[m->b].dead) continue; for (int e = 0; e < 2; e++) { const int c = of[e ? m->b : m->a]; if (c < 0) continue; for (int k = 0; k < m->np; k++) { const GpPoint *p = &m->p[k]; const GpV j = gp_mad(gp_mul(p->jt, w->substeps), m->n, p->sum); const double t = p->vn < -1 ? gp_min(dt, GP_KNOCK) : dt; load[c] = gp_mad(load[c], j, (e ? 1 : -1) / t); hit[c] += gp_len(j) / t; } } }
    f->broke = 0;
    for (int s = 0; s < n; s++) {
        if (seen[s] || w->s[f->c[s].shape].dead) continue; const int id = w->s[f->c[s].shape].body, fixed = w->b[id].type == GP_STATIC; int cnt = 0; double sum = 0;
        for (int i = 0; i < n; i++) { in[i] = !w->s[f->c[i].shape].dead && w->s[f->c[i].shape].body == id; if (!in[i]) continue; seen[i] = 1; cnt++; sum += hit[i]; }
        if (cnt < 2 || (!f->dirty && !(sum > 0))) continue;
        for (int i = 0; i < n; i++) if (in[i] && fixed) { const GpV g = gp_mul(w->gravity, f->c[i].m); load[i] = gp_add(load[i], g); sum += gp_len(g); }
        double weak = 1e300; for (int k = 0; k < f->ne; k++) if (!f->e[k].broken && in[f->e[k].a]) weak = gp_min(weak, f->e[k].area); if (sum < weak * gp_min(f->s.tension, gp_min(f->s.shear, f->s.press))) continue;      /* nem a carga toda numa ligacao so quebraria */
        const GpQ q = w->b[id].x.q; for (int i = 0; i < n; i++) if (in[i]) load[i] = gp_unrot(q, load[i]);
        int broke = 0; for (int it = 0; it < 12; it++) { gp_flow(f, in, load, fixed, u); int now = 0;
            for (int k = 0; k < f->ne; k++) { GpBond *b = &f->e[k]; if (b->broken || !in[b->a]) continue; b->q = gp_mul(gp_sub(u[b->a], u[b->b]), b->area / b->dist); const double nn = gp_dot(b->q, b->n), sh = gp_len(gp_mad(b->q, b->n, -nn)); if (-nn > f->s.tension * b->area || nn > f->s.press * b->area || sh > f->s.shear * b->area) { b->broken = 1; now++; } }
            broke += now; if (!now) break; }
        if (broke) { gp_split(w, f, id, in); f->broke += broke; }
    }
    f->dirty = f->broke > 0; free(load); free(in); free(hit); free(of);
}
/* quebra na marra as ligacoes a menos de r do ponto (espaco do mundo): golpe de jogo, sem conta de tensao */
static int gp_fract_strike(GpWorld *w, GpFract *f, GpV p, double r) {
    int cut = 0; for (int k = 0; k < f->ne; k++) { GpBond *b = &f->e[k]; if (b->broken) continue; const GpShape *a = &w->s[f->c[b->a].shape], *c = &w->s[f->c[b->b].shape]; if (a->dead || c->dead) continue; const GpV m = gp_mul(gp_add(gp_xp(gp_xmul(w->b[a->body].x, a->at), a->hull->mid), gp_xp(gp_xmul(w->b[c->body].x, c->at), c->hull->mid)), 0.5), d = gp_sub(m, p); if (gp_dot(d, d) < r * r) { b->broken = 1; cut++; } }
    if (!cut) return 0;
    int *in = gp_grow(NULL, sizeof(int) * (size_t)f->nc * 2), *seen = in + f->nc; memset(seen, 0, sizeof(int) * (size_t)f->nc);
    for (int s = 0; s < f->nc; s++) { if (seen[s] || w->s[f->c[s].shape].dead) continue; const int id = w->s[f->c[s].shape].body; for (int i = 0; i < f->nc; i++) { in[i] = !w->s[f->c[i].shape].dead && w->s[f->c[i].shape].body == id; seen[i] |= in[i]; } gp_split(w, f, id, in); }
    free(in); f->dirty = 1; return cut;
}
