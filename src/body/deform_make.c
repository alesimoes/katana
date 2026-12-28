/* ---------- body/deform_make.c: o pedido inteiro. Um GLB com esqueleto entra, o mesmo corpo vestido, armado, com pelo e material sai ----------
 * O que a simulacao produz vira dado comum de glTF: a peca acompanha o esqueleto por pesos e, nas animacoes simuladas, alvos de
 * deformacao (morph) corrigem o skinning linear quadro a quadro. Qualquer visualizador mostra o mesmo resultado. */
typedef struct { const char *name; BdAnim *a; double dur; int loop, n, first; BdV **body; } BdTake;       /* n quadros gravados; first: primeiro alvo de morph; body: pele no mundo por quadro, se simulado */
typedef struct {
    const BdJ *o; BdGlb *g; BdRig *r; long max; double H; BdBvh *bind; BdPiece *pc; int npc; BdPlate *pl[32]; int npl; BdTake *tk; int ntk, K; double fps;
    BdCloth *cl; BdV **clx, **cln; BdV **bdx, **bdn;                       /* por alvo: tecido e pele no espaco de ligacao */
    BdHair *h; BdSeed *seed; int *guide; int ncard, cseg, headj; double hw; BdV **hrx, **hrn; BdCards rest; BdMesh *cap;
    BdSoft *soft; BdMesh tmp; char *hide; int mat_cloth_nrm, mat_twill_nrm; int cross, scross, selfx, cut, nohold; double stretch; BdBuf note;
} BdJob;

static int bd_mesh_out(BdGlb *g, const char *name, const BdV *p, const BdV *nr, const double *uv, int n, const int *t, int nt, const int *jt, const double *w, int skin, int mat, BdV **mp, BdV **mn, int K, int parent) {
    BdJ *at = bj_new(BJ_OBJ), *pr = bj_new(BJ_OBJ), *me = bj_new(BJ_OBJ), *no = bj_new(BJ_OBJ); double *I = BD_NEW(double, 3 * nt); for (int i = 0; i < 3 * nt; i++) I[i] = t[i];
    bj_set(at, "POSITION", bj_num(bd_acc_v3(g, p, n, 1))); bj_set(at, "NORMAL", bj_num(bd_acc_v3(g, nr, n, 0))); if (uv) bj_set(at, "TEXCOORD_0", bj_num(bd_acc_add(g, uv, n, "VEC2", 5126, 34962, 0)));
    if (jt) { double *J = BD_NEW(double, 4 * n), *W = BD_NEW(double, 4 * n); for (int v = 0; v < n; v++) for (int k = 0; k < 4; k++) { W[4 * v + k] = w[v * BD_K + k]; J[4 * v + k] = W[4 * v + k] > 0 ? jt[v * BD_K + k] : 0; } bj_set(at, "JOINTS_0", bj_num(bd_acc_add(g, J, n, "VEC4", 5123, 34962, 0))); bj_set(at, "WEIGHTS_0", bj_num(bd_acc_add(g, W, n, "VEC4", 5126, 34962, 0))); bd_free(J); bd_free(W); }
    bj_set(pr, "attributes", at); bj_set(pr, "indices", bj_num(bd_acc_add(g, I, 3 * nt, "SCALAR", 5125, 34963, 0))); if (mat >= 0) bj_set(pr, "material", bj_num(mat));
    if (K) { BdJ *tg = bj_new(BJ_ARR), *mw = bj_new(BJ_ARR); for (int k = 0; k < K; k++) { BdJ *q = bj_push(tg, bj_new(BJ_OBJ)); bj_set(q, "POSITION", bj_num(bd_acc_v3(g, mp[k], n, 1))); bj_set(q, "NORMAL", bj_num(bd_acc_v3(g, mn[k], n, 0))); bj_push(mw, bj_num(0)); } bj_set(pr, "targets", tg); bj_set(me, "weights", mw); }
    bj_set(me, "name", bj_str(name)); bj_push(bj_need(me, "primitives", BJ_ARR), pr); BdJ *ms = bj_need(g->root, "meshes", BJ_ARR); bj_push(ms, me); bj_set(no, "name", bj_str(name)); bj_set(no, "mesh", bj_num(ms->nv - 1)); if (jt) bj_set(no, "skin", bj_num(skin)); bd_free(I); return bd_node_add(g, no, parent);
}
static void bd_anim_chan(BdGlb *g, BdJ *an, int node, const char *path, int in, int out) { BdJ *sa = bj_need(an, "samplers", BJ_ARR), *s = bj_push(sa, bj_new(BJ_OBJ)), *tg = bj_new(BJ_OBJ), *c = bj_new(BJ_OBJ); (void)g; bj_set(s, "input", bj_num(in)); bj_set(s, "output", bj_num(out)); bj_set(tg, "node", bj_num(node)); bj_set(tg, "path", bj_str(path)); bj_set(c, "sampler", bj_num(sa->nv - 1)); bj_set(c, "target", tg); bj_push(bj_need(an, "channels", BJ_ARR), c); }

/* mundo -> espaco de ligacao, pelo inverso da mesma matriz que o visualizador vai usar */
static void bd_unskin(const BdRig *r, const int *jt, const double *w, BdV x, BdV n, BdV *ox, BdV *on) { const BdM b = bd_blend(r, jt, w); BdM i; bm_inv(&b, &i); *ox = bm_pt(&i, x); *on = bv_norm(bm_tdir(&b, n)); }
static void bd_bind_pose(BdRig *r) { for (int j = 0; j < r->nj; j++) { r->jm[j] = bm_id(); r->jq[j] = bq(1, 0, 0, 0); } }
static int bd_role_joint(const BdRig *r, int role) { for (int j = 0; j < r->nj; j++) if (r->role[j] == role) return j; return -1; }

/* lista de nomes: "shirt", ["shirt","pants"], [{"type":"shirt",...}] ou {"shirt":{...}} */
static int bd_items(const BdJ *v, const char **nm, const BdJ **ob, int max, const char *key) {
    static const char nx[] = "use a list of names, like \"wear\":[\"shirt\",\"pants\"]"; int n = 0; if (!v || v->t == BJ_NULL || (v->t == BJ_BOOL && !v->n)) return 0;
    if (v->t == BJ_STR) { if (!strcmp(v->s, "none")) return 0; nm[0] = v->s; ob[0] = NULL; return 1; }
    if (v->t != BJ_ARR && v->t != BJ_OBJ) bd_fail(nx, "\"%s\" must be a list of names", key);
    for (int i = 0; i < v->nv; i++) { const BdJ *e = v->v[i]; if (n >= max) bd_fail("send fewer items", "\"%s\" has more than %d items", key, max); if (v->t == BJ_OBJ) { if (e->t == BJ_NULL || (e->t == BJ_BOOL && !e->n)) continue; nm[n] = e->key; ob[n++] = e->t == BJ_OBJ ? e : NULL; } else if (e->t == BJ_STR) { nm[n] = e->s; ob[n++] = NULL; } else if (e->t == BJ_OBJ && bj_s(e, "type", NULL)) { nm[n] = bj_s(e, "type", ""); ob[n++] = e; } else bd_fail(nx, "\"%s\": item %d has no name", key, i + 1); }
    return n;
}
static double bd_range(const BdJ *o, const char *k, double def, double lo, double hi) { const BdJ *v = bj_get(o, k); if (!v) return def; char nx[80]; snprintf(nx, sizeof nx, "use \"%s\":%g", k, def); if ((v->t != BJ_NUM && v->t != BJ_BOOL) || v->n < lo || v->n > hi) bd_fail(nx, "\"%s\" must be a number from %g to %g", k, lo, hi); return v->n; }

/* ----- roupas ----- */
static void bd_job_wear(BdJob *q, long budget) {
    const char *nm[8]; const BdJ *ob[8]; const int n = bd_items(bj_get(q->o, "wear"), nm, ob, 8, "wear"); if (!n) return; q->pc = BD_NEW(BdPiece, n); q->npc = n; int boots = 0; double under = 0; const double sc = q->H / 1.75; const int plate = bj_get(q->o, "armor") != NULL;
    for (int i = 0; i < n; i++) {
        BdPiece *p = q->pc + i; for (int k = 0; k < BD_NCUT; k++) if (!strcmp(nm[i], g_bd_cut[k].name)) p->c = g_bd_cut + k;
        if (!p->c) bd_fail("use names from: shirt tshirt tank jacket vest pants shorts skirt robe cape boots gloves", "\"wear\": \"%s\" is not known", nm[i]);
        for (int k = 0; k < i; k++) if (q->pc[k].c == p->c) bd_fail("list each piece once", "\"wear\": %s appears twice", nm[i]);
        const BdJ *o = ob[i]; p->f = bd_fabric(bj_s(o, "fabric", bj_s(q->o, "fabric", p->c->fabric))); p->own_rgb = bd_color(o, "color", p->rgb); if (!p->own_rgb) memcpy(p->rgb, p->f->rgb, sizeof p->rgb); p->first = -1; boots |= p->c->type == 4;
        const double l = bd_range(o, "length", 1, 0.2, 1.5); p->sleeve = p->c->type == 4 || p->c->type == 5 ? 1 - (1 - p->c->sleeve) * l : p->c->sleeve * l; if ((p->c->type == 0 || p->c->type == 1) && p->sleeve > 1.95) p->sleeve = 1.95; if (p->c->type >= 2 && p->sleeve > 1.95) p->sleeve = 1.95;
        p->off = p->c->type == 2 || p->c->type == 3 ? bd_range(o, "flare", p->c->off, 0, 1) : (p->c->off + bd_range(o, "loose", 0, 0, 0.08)) * sc * (plate && p->c->type < 2 ? 0.55 : 1); if (p->c->type < 2 && p->off > under) under = p->off;
    }
    for (int i = 0; i < n; i++) if (boots && q->pc[i].c->type == 1 && q->pc[i].sleeve > 1.6) { q->pc[i].tuck = 1; q->pc[i].sleeve = 1.70; for (int k = 0; k < n; k++) if (q->pc[k].c->type == 4) { if (q->pc[k].sleeve > 0.62) q->pc[k].sleeve = 0.62; q->pc[k].off = 0.020 * sc; } }        /* calca para dentro da bota */
    double cell = bd_range(q->o, "cell", 0.030, 0.008, 0.1) * sc;
    for (int it = 0; it < 6; it++) {
        long nt = 0; for (int i = 0; i < n; i++) { BdPiece *p = q->pc + i; const int ty = p->c->type; p->m = ty == 2 || ty == 3 ? bd_wear_rings(q->r, p, cell, under) : bd_wear_offset(q->r, q->bind, p, ty >= 4 ? cell * 0.55 : cell); nt += p->m->nt; }
        if (nt <= budget) return;
        if (cell > 0.07 * sc) bd_fail("set \"max_tris\":20000 or wear fewer pieces", "the clothes need %ld triangles and %ld are left", nt, budget);
        cell *= sqrt((double)nt / budget) * 1.04;
    }
    bd_fail("wear fewer pieces", "the clothes do not fit in %ld triangles", budget);
}
static double bd_vmax_of(const BdCloth *c) { double m = 0; for (int i = 0; i < c->n; i++) { const double v = bv_len(c->v[i]); if (v > m) m = v; } return m; }
static void bd_job_drape(BdJob *q) {         /* caimento em repouso, na pose de ligacao */
    BdCloth *c = NULL; BdCol *col = bd_col_new(q->r->m);
    for (int i = 0; i < q->npc; i++) { BdPiece *p = q->pc + i; if (p->c->type >= 4) continue; if (!c) c = q->cl = bd_cloth_new(); p->first = bd_cloth_add(c, p->m, p->f, p->f->B > 1e-4 ? 1 : 0); for (int v = 0; v < p->m->n; v++) if (p->pin && p->pin[v]) bd_cloth_pin(c, p->first + v, col, p->c->type == 1 ? 0.007 : p->tuck ? 0.006 : 0); }
    if (!c) return; bd_cloth_ready(c); c->damp = 2.5; const BdV g = c->g;
    for (int f = 0; f < 110; f++) { c->g = bv_mul(g, bd_smooth(0, 15, f)); bd_cloth_frame(c, col, 1 / 60.0, 12); if (f > 45 && bd_vmax_of(c) < 0.06) break; }
    c->g = g; c->damp = 0.6; q->cross = bd_repair(c->x, c->t, c->nt, col, 25); q->selfx = bd_self_cross(c->t, c->nt, c->x, c->n); double mx; bd_strain(c, &q->stretch, &mx);
    for (int i = 0; i < q->npc; i++) if (q->pc[i].first >= 0) memcpy(q->pc[i].m->p, c->x + q->pc[i].first, sizeof(BdV) * (size_t)q->pc[i].m->n);
}

/* ----- cabelo ----- */
static double bd_scalp_s(const BdRig *r, BdV p) { const BdLimb *l = &r->limb[BR_HEAD][0]; const double R = 0.5 * (r->top.y - l->a.y); const BdV c = bv(l->a.x, l->a.y + R, 0.5 * (l->a.z + l->b.z)), d = bv_mul(bv_sub(p, c), 1 / R); return R * (d.y - 0.95 * d.z - 0.12) / 1.38; }        /* plano da testa a nuca */
static void bd_hair_cards(const BdJob *q, const BdV *gp, const BdM *head, const BdBvh *b, BdCards *out) {
    const BdHair *h = q->h; BdV pt[16]; out->m.n = out->m.nt = 0;
    for (int c = 0; c < q->ncard; c++) {
        const int gi = q->guide[c]; const BdV *g = gp + gi * h->np; const BdSeed *s = q->seed + c; const BdV nr = bv_norm(bd_bary(q->r->m, q->r->m->vn, s->tri, s->b)), o0 = bv_sub(s->p, h->root[gi]), nw = bv_norm(bm_dir(head, nr)); const double len = 0.82 + 0.18 * bd_hash01(3u * (unsigned)c + 11), lift = 0.004 + 0.008 * bd_hash01(3u * (unsigned)c + 12);
        for (int i = 0; i <= q->cseg; i++) { const double f = (double)i / q->cseg, u = f * len * (h->np - 1); const int k = (int)u >= h->np - 1 ? h->np - 2 : (int)u; pt[i] = bv_add(bv_lerp(g[k], g[k + 1], u - k), bm_dir(head, bv_mul(o0, 1 - 0.55 * f * f))); BdHit t; if (i && b && bd_nearest(b, pt[i], 0.05, &t) && t.d < lift) pt[i] = bv_mad(pt[i], t.n, lift - t.d); }        /* a mecha fecha em direcao ao guia */
        const double u0 = 0.5 * bd_hash01(3u * (unsigned)c + 13), a = c & 1 ? u0 : u0 + 0.5, z = c & 1 ? u0 + 0.5 : u0; bd_card(out, pt, q->cseg + 1, nw, q->hw, q->hw * 0.55, a, z);
    }
}
static void bd_job_hair(BdJob *q, long budget) {
    const BdJ *v = bj_get(q->o, "hair"); if (!v || v->t == BJ_NULL || (v->t == BJ_BOOL && !v->n)) return; const char *st = v->t == BJ_STR ? v->s : bj_s(v, "style", "medium"); if (!strcmp(st, "none") || !strcmp(st, "bald")) return;
    static const struct { const char *n; double len, curl; } S[] = {{"short", 0.055, 0}, {"medium", 0.17, 0}, {"long", 0.38, 0}, {"curly", 0.20, 0.012}, {"wavy", 0.32, 0.010}}; int k = -1; for (int i = 0; i < 5; i++) if (!strcmp(st, S[i].n)) k = i; if (k < 0) bd_fail("use \"hair\":\"medium\" (or short, long, curly, wavy, none)", "\"hair\": style \"%s\" is not known", st);
    BdRig *r = q->r; q->headj = bd_role_joint(r, BR_HEAD); if (q->headj < 0) bd_fail("remove \"hair\"", "\"hair\": this body has no head joint"); const double sc = q->H / 1.75, len = bd_range(v, "length", S[k].len, 0.01, 1.2) * sc, curl = bd_range(v, "curl", S[k].curl, 0, 0.04) * sc;
    double *keep = BD_NEW(double, r->m->n), area; for (int i = 0; i < r->m->n; i++) keep[i] = r->vr[i] / 2 == BR_HEAD && bd_scalp_s(r, r->m->p[i]) > 0 ? 1 : 0; const int ng = 90; BdSeed *gs = BD_NEW(BdSeed, ng); if (!bd_scatter(r->m, keep, ng, gs, &area)) bd_fail("remove \"hair\"", "\"hair\": no scalp was found on this head");
    q->cseg = len < 0.08 * sc ? 3 : 6; q->ncard = (int)bd_clamp((double)budget * 0.85 / (2 * q->cseg), 60, 900); q->hw = 2.6 * sqrt(area / q->ncard); if (q->hw > 0.035 * sc) q->hw = 0.035 * sc; q->seed = BD_NEW(BdSeed, q->ncard); q->guide = BD_NEW(int, q->ncard); bd_scatter(r->m, keep, q->ncard, q->seed, &area);
    BdHair *h = q->h = bd_hair_new(ng, len < 0.08 * sc ? 6 : 14); for (int i = 0; i < ng; i++) { const BdV n = bv_norm(bd_bary(r->m, r->m->vn, gs[i].tri, gs[i].b)), d = bv_norm(bv_add(bv_mul(n, 0.75), bv(0, -0.10, -0.55))); bd_hair_strand(h, i, bv_mad(gs[i].p, n, 0.001), d, len * (0.88 + 0.12 * bd_hash01((unsigned)i)), curl, 0.045 * sc); }
    for (int c = 0; c < q->ncard; c++) { double b = 1e9; for (int i = 0; i < ng; i++) { const double d = bv_dist(gs[i].p, q->seed[c].p); if (d < b) { b = d; q->guide[c] = i; } } }
    BdCol *col = bd_col_new(r->m); const BdM id = bm_id(); for (int f = 0; f < 90; f++) { for (int s = 0; s < 16; s++) bd_hair_substep(h, &id, bq(1, 0, 0, 0), col, 0.004, 1 / 960.0); bd_hair_share(h, 0.03, 0.3); bd_tick("the hair simulation"); }
    bd_hair_cards(q, h->p, &id, q->bind, &q->rest);
    BdOff o = {q->bind, 0.0035 * sc}; const BdLimb *l = &r->limb[BR_HEAD][0]; const double R = r->top.y - l->a.y; BdMesh *m = bd_isosurface(bd_off_f, &o, bv(l->a.x - R, l->a.y - 0.1 * R, l->b.z - R), bv(l->a.x + R, r->top.y + 0.02, l->b.z + R), 0.016 * sc); double *s = BD_NEW(double, m->n); for (int i = 0; i < m->n; i++) { BdHit t; s[i] = bd_nearest(q->bind, m->p[i], 1, &t) && bd_hit_role(r, &t) / 2 == BR_HEAD ? bd_scalp_s(r, m->p[i]) - 0.004 * sc : -0.1; } q->cap = bd_clip(m, s, 0.016 * sc, "hair");
}

/* ----- animacoes simuladas ----- */
static void bd_body_now(BdJob *q, BdV *out, double dt) {        /* pele na pose atual: quaternio dual, musculo, gordura */
    bd_skin(q->r, q->r->m, 1, out); if (!q->soft) return; q->tmp.p = out; bd_normals(&q->tmp); bd_muscle_apply(q->soft, q->r, out, q->tmp.vn); if (dt > 0) bd_fat_apply(q->soft, q->r, out, q->tmp.vn, dt);
}
static void bd_blend_pose(BdRig *r, const BdAnim *a, double t, double k) { bd_anim_apply(r, a, t); for (int i = 0; i < r->nn; i++) { r->x[i].t = bv_lerp(r->x0[i].t, r->x[i].t, k); r->x[i].s = bv_lerp(r->x0[i].s, r->x[i].s, k); r->x[i].r = bq_slerp(r->x0[i].r, r->x[i].r, k); } bd_pose_eval(r); }
static void bd_job_take(BdJob *q, BdTake *t, const BdV *rest, const BdV *hrest, const BdQ *hqrest) {
    BdRig *r = q->r; BdCloth *c = q->cl; const int nb = r->m->n, N = t->loop ? t->n : t->n - 1 > 0 ? t->n - 1 : 1, per = (int)bd_clamp(ceil(60 * t->dur / N), 1, 20); const double dt = t->dur / N / per; BdCol *col = bd_col_new(r->m); BdV *now = BD_NEW(BdV, nb); BdM hm = bm_id(); (void)hm;
    if (c) { memcpy(c->x, rest, sizeof(BdV) * (size_t)c->n); memset(c->v, 0, sizeof(BdV) * (size_t)c->n); for (int i = 0; i < c->n; i++) { c->gap[i] = 0; c->ref[i] = bv(1e9, 0, 0); } for (int i = 0; i < c->ne; i++) c->e[i].gap = 0; }
    if (q->h) { const int n = q->h->ns * q->h->np; memcpy(q->h->p, hrest, sizeof(BdV) * (size_t)n); memcpy(q->h->q, hqrest, sizeof(BdQ) * (size_t)n); memset(q->h->v, 0, sizeof(BdV) * (size_t)n); memset(q->h->gap, 0, sizeof(double) * (size_t)n); }
    if (q->soft) { q->soft->started = 0; memset(q->soft->u, 0, sizeof(BdV) * (size_t)nb); memset(q->soft->vel, 0, sizeof(BdV) * (size_t)nb); }
    const int pre = 40, cyc = t->loop ? 2 : 1, total = pre + cyc * N * per; BdV **cx = BD_NEW(BdV *, 2 * N + 2), **bx = BD_NEW(BdV *, 2 * N + 2), **hx = BD_NEW(BdV *, 2 * N + 2); BdM h0 = bm_id(); BdQ hq0 = bq(1, 0, 0, 0);
    for (int s = 0; s <= total; s++) {
        const double tm = s <= pre ? 0 : fmod((s - pre) * dt, t->dur + 1e-9), h = s < pre ? 1 / 60.0 : dt; if (s) {
            if (s <= pre) bd_blend_pose(r, t->a, 0, bd_smooth(0, pre - 8, s)); else bd_anim_apply(r, t->a, s == total ? t->dur : tm);
            bd_body_now(q, now, h); if (s < 10) for (int v = 0; v < nb; v++) now[v] = bv_lerp(r->m->p[v], now[v], s / 10.0);
            bd_col_to(col, now); if (c) bd_cloth_frame(c, col, h, 12); else bd_col_at(col, 1);
            if (q->h) { const BdM h1 = r->jm[q->headj]; const BdQ q1 = r->jq[q->headj]; const int sub = (int)ceil(h * 960); for (int k = 1; k <= sub; k++) { const double f = (double)k / sub; const BdQ hq = bq_slerp(hq0, q1, f); const BdV tr = bv_lerp(bv(h0.m[3], h0.m[7], h0.m[11]), bv(h1.m[3], h1.m[7], h1.m[11]), f); const BdM m = bm_trs(tr, hq, bv(1, 1, 1)); bd_hair_substep(q->h, &m, hq, col, 0.004, h / sub); } bd_hair_share(q->h, 0.03, 0.3); h0 = h1; hq0 = q1; }
        }
        if (s >= pre && (s - pre) % per == 0) { const int f = (s - pre) / per; bx[f] = BD_NEW(BdV, nb); memcpy(bx[f], s ? now : r->m->p, sizeof(BdV) * (size_t)nb); if (c) { cx[f] = BD_NEW(BdV, c->n); memcpy(cx[f], c->x, sizeof(BdV) * (size_t)c->n); } if (q->h) { const int n = q->h->ns * q->h->np; hx[f] = BD_NEW(BdV, n); memcpy(hx[f], q->h->p, sizeof(BdV) * (size_t)n); } }
        bd_tick("the simulation of the animation");
    }
    for (int f = 0; f < t->n; f++) {                       /* o fim do ciclo vai sendo trocado pelo fim do ciclo anterior: termina onde comeca */
        const int i = t->loop ? N + f : f, k = t->first + f; const double w = t->loop ? bd_smooth(0.65 * N, N, f) : 0;
        if (w > 0) { for (int v = 0; v < nb; v++) bx[i][v] = bv_lerp(bx[i][v], bx[f][v], w); if (c) for (int v = 0; v < c->n; v++) cx[i][v] = bv_lerp(cx[i][v], cx[f][v], w); if (q->h) for (int v = 0; v < q->h->ns * q->h->np; v++) hx[i][v] = bv_lerp(hx[i][v], hx[f][v], w); }
        bd_anim_apply(r, t->a, t->loop ? t->dur * f / N : t->dur * f / N); bd_col_to(col, bx[i]); bd_col_at(col, 1); t->body[f] = bx[i];
        q->bdx[k] = BD_NEW(BdV, nb); q->bdn[k] = BD_NEW(BdV, nb); for (int v = 0; v < nb; v++) bd_unskin(r, r->m->jt + v * BD_K, r->m->w + v * BD_K, bx[i][v], col->m.vn[v], &q->bdx[k][v], &q->bdn[k][v]);
        if (c) {
            const int x = bd_repair(cx[i], c->t, c->nt, col, 25); if (x > q->scross) q->scross = x; BdMesh m = {0}; m.n = c->n; m.nt = c->nt; m.t = c->t; m.p = cx[i]; bd_normals(&m); q->clx[k] = BD_NEW(BdV, c->n); q->cln[k] = BD_NEW(BdV, c->n);
            for (int p = 0; p < q->npc; p++) if (q->pc[p].first >= 0) for (int v = 0; v < q->pc[p].m->n; v++) { const int z = q->pc[p].first + v; bd_unskin(r, q->pc[p].jt + v * BD_K, q->pc[p].w + v * BD_K, cx[i][z], m.vn[z], &q->clx[k][z], &q->cln[k][z]); } bd_free(m.vn); bd_free(m.fn);
        }
        if (q->h) { BdCards cd; memset(&cd, 0, sizeof cd); BdM inv; const BdM hd = r->jm[q->headj]; bm_inv(&hd, &inv); bd_hair_cards(q, hx[i], &hd, col->b, &cd); for (int v = 0; v < cd.m.n; v++) { cd.m.p[v] = bm_pt(&inv, cd.m.p[v]); cd.m.vn[v] = bv_norm(bm_dir(&inv, cd.m.vn[v])); } q->hrx[k] = cd.m.p; q->hrn[k] = cd.m.vn; }
    }
}
static void bd_job_simulate(BdJob *q) {
    const char *nm[8]; const BdJ *ob[8], *sv = bj_get(q->o, "simulate"); const BdJ dflt = {BJ_STR, 0, 0, 0, "walk", NULL, NULL}; const int n = bd_items(sv && sv->t == BJ_BOOL && sv->n ? &dflt : sv, nm, ob, 8, "simulate"); q->fps = bd_range(q->o, "fps", 16, 4, 30);
    const BdJ *an = bj_get(q->g->root, "animations"); for (int i = 0; i < n; i++) if (!bd_anim_find(q->g, nm[i])) { char av[150] = "remove \"simulate\""; if (an && an->nv) { snprintf(av, sizeof av, "use one of:"); for (int k = 0; k < an->nv && strlen(av) < 110; k++) snprintf(av + strlen(av), sizeof av - strlen(av), " %.20s", bj_s(an->v[k], "name", "?")); } bd_fail(av, "\"simulate\": the body has no animation \"%s\"", nm[i]); }
    q->ntk = an ? an->nv : 0; q->tk = BD_NEW(BdTake, q->ntk);
    for (int i = 0; i < q->ntk; i++) {
        BdTake *t = q->tk + i; t->name = bj_s(an->v[i], "name", ""); t->a = bd_anim_load(q->g, an->v[i], q->r->nn); t->dur = t->a->dur; double d = 0; if (t->dur <= 0) continue;
        BdM *a = BD_NEW(BdM, q->r->nj); bd_anim_apply(q->r, t->a, 0); memcpy(a, q->r->jm, sizeof(BdM) * (size_t)q->r->nj); bd_anim_apply(q->r, t->a, t->dur); for (int j = 0; j < q->r->nj; j++) for (int e = 0; e < 12; e++) d = fmax(d, fabs(a[j].m[e] - q->r->jm[j].m[e])); bd_free(a); t->loop = d < 0.01; const int N = (int)bd_clamp(floor(t->dur * q->fps + 0.5), 2, 60); t->n = t->loop ? N : N + 1; t->first = -1;
        for (int k = 0; k < n; k++) if (!strcmp(nm[k], t->name) && t->first < 0) { t->first = q->K; q->K += t->n; }
    }
    if (!q->K) return; if (q->K > 160) bd_fail("simulate one animation, or set \"fps\":8", "\"simulate\" asks for %d frames; the limit is 160", q->K);
    for (int i = 0; i < q->r->npr; i++) if (bj_get(bj_at(bj_get(bj_at(bj_get(q->g->root, "meshes"), q->r->pr[i].mesh), "primitives"), q->r->pr[i].prim), "targets")) bd_fail("remove \"simulate\"", "\"simulate\": this model already has morph targets");
    q->bdx = BD_NEW(BdV *, q->K); q->bdn = BD_NEW(BdV *, q->K); q->clx = BD_NEW(BdV *, q->K); q->cln = BD_NEW(BdV *, q->K); q->hrx = BD_NEW(BdV *, q->K); q->hrn = BD_NEW(BdV *, q->K);
    const double mus = bd_range(q->o, "muscle", 1, 0, 3), fat = bd_range(q->o, "fat", 0.2, 0, 0.6); q->soft = bd_soft_new(q->r, fat, mus); q->tmp.n = q->r->m->n; q->tmp.nt = q->r->m->nt; q->tmp.t = q->r->m->t;
    BdV *rest = NULL, *hr = NULL; BdQ *hq = NULL; if (q->cl) { rest = BD_NEW(BdV, q->cl->n); memcpy(rest, q->cl->x, sizeof(BdV) * (size_t)q->cl->n); } if (q->h) { const int m = q->h->ns * q->h->np; hr = BD_NEW(BdV, m); hq = BD_NEW(BdQ, m); memcpy(hr, q->h->p, sizeof(BdV) * (size_t)m); memcpy(hq, q->h->q, sizeof(BdQ) * (size_t)m); }
    for (int i = 0; i < q->ntk; i++) if (q->tk[i].first >= 0) { q->tk[i].body = BD_NEW(BdV *, q->tk[i].n); bd_job_take(q, q->tk + i, rest, hr, hq); }
}

/* ----- armadura ----- */
static void bd_job_armor(BdJob *q, long budget) {
    const BdJ *v = bj_get(q->o, "armor"); if (!v || v->t == BJ_NULL || (v->t == BJ_BOOL && !v->n)) return; const char *nm[BD_NPLATE]; const BdJ *ob[BD_NPLATE]; int all = v->t == BJ_BOOL || (v->t == BJ_STR && (!strcmp(v->s, "plate") || !strcmp(v->s, "full"))), n = 0; if (!all) n = bd_items(v, nm, ob, BD_NPLATE, "armor");
    for (int i = 0; i < n; i++) { int ok = 0; for (int k = 0; k < BD_NPLATE; k++) ok |= !strcmp(nm[i], g_bd_plate[k].name); if (!ok) bd_fail("use \"armor\":\"plate\", or names from: cuirass fauld helmet pauldron rerebrace couter vambrace gauntlet cuisse poleyn greave sabaton", "\"armor\": \"%s\" is not known", nm[i]); }
    int cloth = 0; for (int i = 0; i < q->npc; i++) cloth |= q->pc[i].c->type < 4; const double sc = q->H / 1.75, th = 0.0022 * sc, off = (cloth ? 0.019 : 0.009) * sc; double cell = 0.030 * sc;
    for (int it = 0; it < 5; it++) { q->npl = 0; long nt = 0; for (int k = 0; k < BD_NPLATE; k++) { int w = all; for (int i = 0; i < n; i++) w |= !strcmp(nm[i], g_bd_plate[k].name); if (!w) continue; const BdPlateCut *c = g_bd_plate + k; if (!q->r->limb[c->ra][0].seen) continue; for (int s = 0; s <= c->both; s++) { BdPlate *p = bd_plate_new(q->r, q->bind, c, s, off, cell); if (p) { q->pl[q->npl++] = p; nt += 2 * p->mid->nt + 4 * (long)sqrt(p->mid->nt) * 2; } } } if (nt <= budget) break; if (it == 4) bd_fail("set \"max_tris\":20000 or ask fewer plates", "the armor needs %ld triangles and %ld are left", nt, budget); cell *= sqrt((double)nt / budget) * 1.05; }
    if (!q->npl) bd_fail("remove \"armor\"", "\"armor\": no plate fits this body");
    for (int i = 0; i < n; i++) { int got = 0; for (int k = 0; k < q->npl; k++) got |= !strcmp(nm[i], q->pl[k]->c->name); if (!got) bb_fmt(&q->note, "%s left out (that part of the body was not found); ", nm[i]); }
    int total = 1; for (int i = 0; i < q->ntk; i++) total += q->tk[i].dur > 0 ? q->tk[i].n + 1 : 0; for (int k = 0; k < q->npl; k++) q->pl[k]->fr = BD_NEW(BdM, total); BdCol *col = bd_col_new(q->r->m); BdV *now = BD_NEW(BdV, q->r->m->n);
    for (int round = 0; round < 4; round++) {
        int hits = 0, f = 0; for (int k = 0; k < q->npl; k++) { BdPlate *p = q->pl[k]; if (p->sb) bd_bvh_free(p->sb); p->sh = bd_plate_shell(p, th, &p->src); bd_mesh_update(p->sh); p->sb = p->sh->nt ? bd_bvh_new(p->sh) : NULL; }
        for (int a = -1; a < q->ntk; a++) { const BdTake *t = a < 0 ? NULL : q->tk + a; if (t && t->dur <= 0) continue; const int N = t ? t->loop ? t->n : t->n - 1 : 0; for (int i = 0; i <= N; i++, f++) {
            if (t) bd_anim_apply(q->r, t->a, t->dur * i / N); else { memcpy(q->r->x, q->r->x0, sizeof(BdXf) * (size_t)q->r->nn); bd_pose_eval(q->r); } if (t && t->body) memcpy(now, t->body[t->loop ? i % N : i], sizeof(BdV) * (size_t)q->r->m->n); else bd_skin(q->r, q->r->m, 0, now); bd_col_to(col, now); bd_col_at(col, 1);
            for (int k = 0; k < q->npl; k++) { BdPlate *p = q->pl[k]; if (!round) p->fr[f] = bd_plate_solve(p, bd_half(q->r, p), col->b, 0.004 * sc); }
            for (int k = 0; k < q->npl; k++) { BdPlate *p = q->pl[k]; for (int x = 0; x < p->sh->nt; x++) {
                if (p->cut[p->src[x]]) continue; const int *tr = p->sh->t + 3 * x; BdV w[3]; for (int e = 0; e < 3; e++) w[e] = bm_pt(&p->fr[f], p->sh->p[tr[e]]); int bad = bd_tri_hits(col->b, w, NULL) >= 0;
                for (int o = 0; o < q->npl && !bad; o++) { const BdPlate *u = q->pl[o]; if (o == k || !u->sb || u->c->layer < p->c->layer || (u->c->layer == p->c->layer && o < k)) continue; BdM inv; bm_inv(&u->fr[f], &inv); const BdV z[3] = {bm_pt(&inv, w[0]), bm_pt(&inv, w[1]), bm_pt(&inv, w[2])}; bad = bd_tri_hits(u->sb, z, NULL) >= 0; }
                if (bad) { p->cut[p->src[x]] = 1; hits++; } } }
            bd_tick("fitting the armor");
        } }
        q->nohold = hits; q->cut += hits; if (!hits) break;
    }
    int keep = 0; for (int k = 0; k < q->npl; k++) { BdPlate *p = q->pl[k]; int left = 0; for (int i = 0; i < p->nt0; i++) left += !p->cut[i]; if (left < 0.25 * p->nt0) { bb_fmt(&q->note, "%s%s left out (no room to move); ", p->c->name, p->c->both ? p->side ? "_r" : "_l" : ""); continue; } q->pl[keep++] = p; } q->npl = keep;
    /* saida: no filho do osso, com a pose de repouso e um canal por animacao */
    BdMat mt = bd_mat0(); mt.metal = 1; mt.rough = bd_range(q->o, "armor_rough", 0.32, 0, 1); mt.rgb[0] = 0.56; mt.rgb[1] = 0.57; mt.rgb[2] = 0.58; bd_color(q->o, "armor_color", mt.rgb); const int mat = bd_mat_add(q->g, "armor", &mt); int *in = BD_NEW(int, q->ntk); for (int i = 0; i < q->ntk; i++) in[i] = -1;
    for (int k = 0; k < q->npl; k++) {
        BdPlate *p = q->pl[k]; BdMesh m = {0}; m.nt = p->sh->nt; m.t = BD_NEW(int, 3 * m.nt); m.p = BD_NEW(BdV, 3 * m.nt); m.vn = BD_NEW(BdV, 3 * m.nt); bd_normals(p->sh); int *id = BD_NEW(int, 2 * p->sh->n); BdV c = bv(0, 0, 0); for (int v = 0; v < p->mid->n; v++) c = bv_add(c, bv_mul(p->mid->p[v], 1.0 / p->mid->n));
        for (int x = 0; x < p->sh->nt; x++) { const BdV fn = p->sh->fn[x]; const int side = bv_dot(fn, p->mid->vn[p->sh->t[3 * x] % p->mid->n]) , rim = fabs(bv_dot(fn, p->mid->vn[p->sh->t[3 * x] % p->mid->n])) < 0.5; (void)side; for (int e = 0; e < 3; e++) { const int v = p->sh->t[3 * x + e]; if (rim) { m.p[m.n] = bv_sub(p->sh->p[v], c); m.vn[m.n] = fn; m.t[3 * x + e] = m.n++; } else { if (!id[v]) { m.p[m.n] = bv_sub(p->sh->p[v], c); m.vn[m.n] = bv_mul(p->mid->vn[v % p->mid->n], v < p->mid->n ? 1 : -1); id[v] = ++m.n; } m.t[3 * x + e] = id[v] - 1; } } }
        char nn[48]; snprintf(nn, sizeof nn, "%s%s", p->c->name, p->c->both ? p->side ? "_R" : "_L" : ""); const int node = bd_mesh_out(q->g, nn, m.p, m.vn, NULL, m.n, m.t, m.nt, NULL, NULL, 0, mat, NULL, NULL, 0, q->r->jn[p->j]); int f = 0;
        for (int a = -1; a < q->ntk; a++) {
            const BdTake *t = a < 0 ? NULL : q->tk + a; if (t && t->dur <= 0) continue; const int N = t ? t->loop ? t->n : t->n - 1 : 0; double *T = BD_NEW(double, 3 * (N + 1)), *R = BD_NEW(double, 4 * (N + 1)), *tm = BD_NEW(double, N + 1);
            for (int i = 0; i <= N; i++, f++) { if (t) bd_anim_apply(q->r, t->a, t->dur * i / N); else { memcpy(q->r->x, q->r->x0, sizeof(BdXf) * (size_t)q->r->nn); bd_pose_eval(q->r); } BdM inv; bm_inv(&q->r->w[q->r->jn[p->j]], &inv); const BdM sh = bm_trs(c, bq(1, 0, 0, 0), bv(1, 1, 1)); BdM l = bm_mul(&p->fr[f], &sh); l = bm_mul(&inv, &l); BdQ r = bm_quat(&l); if (i && r.w * R[4 * i - 1] + r.x * R[4 * i - 4] + r.y * R[4 * i - 3] + r.z * R[4 * i - 2] < 0) r = bq(-r.w, -r.x, -r.y, -r.z); T[3 * i] = l.m[3]; T[3 * i + 1] = l.m[7]; T[3 * i + 2] = l.m[11]; R[4 * i] = r.x; R[4 * i + 1] = r.y; R[4 * i + 2] = r.z; R[4 * i + 3] = r.w; tm[i] = t ? t->dur * i / N : 0; }
            if (!t) { BdJ *no = bj_at(bj_get(q->g->root, "nodes"), node); bj_set(no, "translation", bj_darr(T, 3)); bj_set(no, "rotation", bj_darr(R, 4)); }
            else { BdJ *an = bj_at(bj_get(q->g->root, "animations"), a); if (in[a] < 0) in[a] = bd_acc_add(q->g, tm, N + 1, "SCALAR", 5126, 0, 1); bd_anim_chan(q->g, an, node, "translation", in[a], bd_acc_add(q->g, T, N + 1, "VEC3", 5126, 0, 0)); bd_anim_chan(q->g, an, node, "rotation", in[a], bd_acc_add(q->g, R, N + 1, "VEC4", 5126, 0, 0)); }
            bd_free(T); bd_free(R); bd_free(tm);
        }
    }
}

/* ----- pelo e penas ----- */
static void bd_job_cover(BdJob *q, const char *key, int feather, long budget) {
    const BdJ *v = bj_get(q->o, key); if (!v || v->t == BJ_NULL || (v->t == BJ_BOOL && !v->n)) return; BdRig *r = q->r; const BdMesh *m = r->m; const double base = bd_range(v, "length", feather ? 0.16 * q->H : 0.045 * q->H, 0.002, 0.5); double *keep = BD_NEW(double, m->n), area; BdV *fl = BD_NEW(BdV, m->n), *tp = BD_NEW(BdV, m->n); const BdNbr nb = bd_neighbors(m);
    static const double ks[BR_N] = {0, 1, 1, 1, 0.95, 0.45, 0.9, 0.75, 0.55, 0.30, 0.85, 0.55, 0.25, 1.1};       /* comprimento por parte */
    for (int i = 0; i < m->n; i++) { const int ro = r->vr[i] / 2, sd = r->vr[i] & 1; const BdLimb *l = &r->limb[ro][sd]; BdV d = bv_sub(l->b, l->a); if (ro <= BR_HEAD) d = bv_mul(d, -1); d = bv_norm(d); fl[i] = d; keep[i] = ro == BR_NONE || (feather && (ro == BR_SHIN || ro == BR_FOOT)) || (ro == BR_HEAD && bd_limb_t(l, m->p[i], NULL) > (feather ? 0.75 : 0.95)) ? 0 : 1 / (0.3 + ks[ro]); }
    for (int it = 0; it < 8; it++) { for (int i = 0; i < m->n; i++) { BdV a = fl[i]; for (int k = nb.off[i]; k < nb.off[i + 1]; k++) a = bv_add(a, fl[nb.v[k]]); a = bv_mad(a, m->vn[i], -bv_dot(a, m->vn[i])); tp[i] = bv_norm(a); } BdV *x = fl; fl = tp; tp = x; }
    const int seg = 2, n = (int)bd_clamp((double)(budget - (feather ? 400 : 0)) / (2 * seg), 40, 6000); BdSeed *sd = BD_NEW(BdSeed, n); if (budget < 200 || !bd_scatter(m, keep, n, sd, &area)) bd_fail("set \"max_tris\":20000", "\"%s\": no triangles or no surface left for it", key);
    const double cw = bd_clamp(1.75 * sqrt(area / n), 0.3 * base, 2.2 * base); BdCards c; memset(&c, 0, sizeof c); int *jt = BD_NEW(int, (n + 64) * 2 * 5 * BD_K); double *w = BD_NEW(double, (n + 64) * 2 * 5 * BD_K);
    for (int i = 0; i < n; i++) {
        const int *t = m->t + 3 * sd[i].tri; const int ro = r->vr[t[0]] / 2; const BdV nr = bv_norm(bd_bary(m, m->vn, sd[i].tri, sd[i].b)); BdV f = bd_bary(m, fl, sd[i].tri, sd[i].b); f = bv_norm(bv_mad(f, nr, -bv_dot(f, nr))); f = bq_rot(bq_axis(nr, (bd_hash01(2u * (unsigned)i) - 0.5) * (feather ? 0.3 : 0.6)), f); const double L = fmax(base * ks[ro], 0.9 * cw) * (0.8 + 0.4 * bd_hash01(2u * (unsigned)i + 1)); BdV p[3]; p[0] = bv_mad(sd[i].p, nr, -0.001 * q->H / 1.75); const double up = feather ? 0.22 : 0.42;
        p[1] = bv_add(p[0], bv_add(bv_mul(f, 0.5 * L), bv_mul(nr, up * L * 0.6))); p[2] = bv_add(p[0], bv_add(bv_mul(f, L), bv_mul(nr, up * L * 0.55))); for (int e = 1; e < 3; e++) { BdHit h; const double lv = (e == 1 ? 0.10 : 0.16) * L; if (bd_nearest(q->bind, p[e], L, &h) && h.d < lv) p[e] = bv_mad(p[e], h.n, lv - h.d); }
        const int b = c.m.n; bd_card(&c, p, 3, nr, cw, cw * (feather ? 1 : 0.8), i & 1, !(i & 1)); double W[BD_K * 3]; int J[BD_K * 3]; for (int e = 0; e < 3; e++) for (int k = 0; k < BD_K; k++) { J[e * BD_K + k] = m->jt[t[e] * BD_K + k]; W[e * BD_K + k] = sd[i].b[e] * m->w[t[e] * BD_K + k]; }
        for (int e = 0; e < 3 * BD_K; e++) for (int k = 0; k < e; k++) if (J[k] == J[e]) { W[k] += W[e]; W[e] = 0; break; } double s = 0; int jj[4] = {0}; double ww[4] = {0}; for (int k = 0; k < 4; k++) { int a = 0; for (int e = 1; e < 3 * BD_K; e++) if (W[e] > W[a]) a = e; jj[k] = J[a]; ww[k] = W[a]; s += W[a]; W[a] = 0; } for (int x = b; x < c.m.n; x++) for (int k = 0; k < 4; k++) { jt[x * BD_K + k] = jj[k]; w[x * BD_K + k] = ww[k] / s; }
    }
    if (feather) for (int s = 0; s < 2; s++) for (int part = 0; part < 3; part++) {                         /* remiges na mao e no antebraco, retrizes na cauda */
        const int ro = part == 0 ? BR_HAND : part == 1 ? BR_FOREARM : BR_TAIL, cnt = part == 0 ? 10 : part == 1 ? 12 : 12; const BdLimb *l = &r->limb[ro][part == 2 ? 0 : s]; if (!l->seen || (part == 2 && s)) continue; const BdV ax = bv_norm(bv_sub(l->b, l->a)), back = bv(0, 0, -1); const double al = bv_dist(l->a, l->b); int j = bd_limb_joint(r, ro, part == 2 ? 0 : s); if (part < 2 && fabs(ax.x) < 0.5) continue;         /* asa fechada ou braco comum: sem remiges */
        for (int i = 0; i < cnt; i++) { const double u = (i + 0.5) / cnt; BdV a, d; double L; if (part == 2) { a = bv_lerp(l->a, l->b, 0.7); d = bv_norm(bv_add(ax, bv((u - 0.5) * 0.9, 0, 0))); L = 0.42 * q->H; } else { a = bv_lerp(l->a, l->b, u); d = bv_norm(bv_lerp(back, bv_add(ax, bv_mul(back, 0.35)), part == 0 ? 0.25 + 0.75 * u : 0.12)); L = part == 0 ? al * (1.75 - 0.35 * fabs(u - 0.7)) : al * 0.95; }
            BdV p[4]; const BdV nr = bv(0, 1, 0); for (int e = 0; e < 4; e++) p[e] = bv_add(bv_mad(a, d, L * e / 3.0), bv(0, 0.0006 * i - 0.05 * L * (e / 3.0) * (e / 3.0), 0)); const int b = c.m.n; bd_card(&c, p, 4, nr, L * (part ? 0.24 : 0.17), L * (part ? 0.24 : 0.17), 0, 1); for (int x = b; x < c.m.n; x++) { jt[x * BD_K] = j; w[x * BD_K] = 1; } }
    }
    BdMat mt = bd_mat0(); mt.base_tex = bd_strand_tex(q->g, feather ? 2 : 1, g_bd.rng & 0xffff); mt.two = mt.mask = 1; mt.rough = feather ? 0.55 : 0.75; if (feather) { mt.rgb[0] = 0.30; mt.rgb[1] = 0.24; mt.rgb[2] = 0.18; } else bd_hair_rgb(bd_range(v, "melanin", 1.6, 0, 12), bd_range(v, "red", 0.5, 0, 8), mt.rgb); if (v->t == BJ_OBJ) bd_color(v, "color", mt.rgb); if (feather && bj_d(v, "iridescent", 0)) { mt.irid = 1; mt.irid_nm = 380; mt.rough = 0.35; } for (int i = 0; i < 3; i++) mt.sheen[i] = 0.3 * mt.rgb[i]; mt.sheen_r = 0.6;
    BdV **z = NULL; if (q->K) { z = BD_NEW(BdV *, 1); } bd_mesh_out(q->g, key, c.m.p, c.m.vn, c.m.uv, c.m.n, c.m.t, c.m.nt, jt, w, r->skin, bd_mat_add(q->g, key, &mt), NULL, NULL, 0, -1); (void)z; bb_fmt(&q->note, "%s %d cards; ", key, n);
}

/* ----- saida ----- */
static void bd_delta(BdV **x, BdV **n, const BdV *p, const BdV *vn, const int *src, int cnt, int K, BdV ***ox, BdV ***on) { *ox = BD_NEW(BdV *, K); *on = BD_NEW(BdV *, K); for (int k = 0; k < K; k++) { (*ox)[k] = BD_NEW(BdV, cnt); (*on)[k] = BD_NEW(BdV, cnt); for (int v = 0; v < cnt; v++) { const int s = src ? src[v] : v; BdV d = bv_sub(x[k][s], p[v]); const double l = bv_len(d); if (l > 1) d = bv_mul(d, 1 / l); (*ox)[k][v] = d; (*on)[k][v] = bv_sub(n[k][s], vn[v]); } } }
static void bd_job_cloth_out(BdJob *q) {
    int tex[2] = {-1, -1};
    for (int i = 0; i < q->npc; i++) {
        BdPiece *p = q->pc + i; BdMesh *m = p->m; bd_normals(m); int kept = 0, *src; BdMesh k = *m; k.t = BD_NEW(int, 3 * m->nt);
        for (int t = 0; t < m->nt; t++) { int cov = 0; for (int a = 0; a < q->npl && !cov; a++) { int in = !q->pl[a]->c->half; for (int e = 0; e < 3 && in; e++) { const BdV x = m->p[m->t[3 * t + e]]; BdHit h; in = p->c->type < 2 && bd_nearest(q->bind, x, 0.05, &h) && bd_plate_s(q->r, q->pl[a]->c, q->pl[a]->side, x, bd_hit_role(q->r, &h)) > 0.02 && !q->cut; } cov = in; } if (!cov) memcpy(k.t + 3 * kept++, m->t + 3 * t, sizeof(int) * 3); }
        if (!kept) continue; k.nt = kept; const int tw = !strcmp(p->f->name, "denim") || !strcmp(p->f->name, "wool"), lea = !strcmp(p->f->name, "leather"); if (!lea && tex[tw] < 0) tex[tw] = bd_weave_tex(q->g, tw); BdMesh *u = bd_boxuv(&k, 0.03, &src); BdV *P = BD_NEW(BdV, u->n), *N = BD_NEW(BdV, u->n), **mx = NULL, **mn = NULL; int *jt = BD_NEW(int, u->n * BD_K); double *w = BD_NEW(double, u->n * BD_K);
        for (int v = 0; v < u->n; v++) { P[v] = m->p[src[v]]; N[v] = m->vn[src[v]]; memcpy(jt + v * BD_K, p->jt + src[v] * BD_K, sizeof(int) * BD_K); memcpy(w + v * BD_K, p->w + src[v] * BD_K, sizeof(double) * BD_K); } const int K = p->first >= 0 ? q->K : 0; if (K) { int *s2 = BD_NEW(int, u->n); for (int v = 0; v < u->n; v++) s2[v] = src[v] + p->first; bd_delta(q->clx, q->cln, P, N, s2, u->n, K, &mx, &mn); }
        BdMat mt = bd_mat0(); memcpy(mt.rgb, p->rgb, sizeof mt.rgb); mt.rough = p->f->rough; mt.two = 1; mt.nrm_tex = lea ? -1 : tex[tw]; mt.nrm = 0.5; for (int c = 0; c < 3; c++) mt.sheen[c] = p->f->sheen * (0.25 + 0.75 * p->rgb[c]) * 0.6; mt.sheen_r = 0.5; char nm[48]; snprintf(nm, sizeof nm, "%s_%s", p->c->name, p->f->name);
        const int node = bd_mesh_out(q->g, p->c->name, P, N, u->uv, u->n, u->t, u->nt, jt, w, q->r->skin, bd_mat_add(q->g, nm, &mt), mx, mn, K, -1); if (K) bj_set(bj_at(bj_get(q->g->root, "nodes"), node), "extras", bj_new(BJ_OBJ)); for (int a = 0; a < q->ntk && K; a++) (void)a;
    }
}
static void bd_job_body_out(BdJob *q) {            /* esconde a pele coberta, poe material e os alvos de deformacao */
    BdRig *r = q->r; BdJ *ms = bj_get(q->g->root, "meshes"); const int nb = r->m->n; q->hide = BD_NEW(char, nb);
    for (int v = 0; v < nb; v++) { for (int i = 0; i < q->npc && !q->hide[v]; i++) { const int ty = q->pc[i].c->type; if (ty != 2 && ty != 3 && bd_wear_s(r, q->pc + i, r->m->p[v], r->vr[v]) > (ty >= 4 ? 0.015 : 0.045) * q->H / 1.75) q->hide[v] = 1; } if (!q->cut) for (int i = 0; i < q->npl && !q->hide[v]; i++) if (!q->pl[i]->c->half && bd_plate_s(r, q->pl[i]->c, q->pl[i]->side, r->m->p[v], r->vr[v]) > 0.035 * q->H / 1.75) q->hide[v] = 1; }
    int mat = -1; const BdJ *sk = bj_get(q->o, "skin");
    for (int i = 0; i < r->npr; i++) {
        BdJ *me = ms->v[r->pr[i].mesh], *pr = bj_get(me, "primitives")->v[r->pr[i].prim], *at = bj_get(pr, "attributes"); const int f = r->pr[i].first, n = r->pr[i].n; int nt = 0, all = 0; double *I = BD_NEW(double, 3 * r->raw->nt);
        for (int t = 0; t < r->raw->nt; t++) { const int *z = r->raw->t + 3 * t; if (z[0] < f || z[0] >= f + n) continue; all++; if (q->hide[r->map[z[0]]] && q->hide[r->map[z[1]]] && q->hide[r->map[z[2]]] && (all > 1 || nt)) continue; for (int e = 0; e < 3; e++) I[3 * nt + e] = z[e] - f; nt++; }
        if (nt < all && nt) bj_set(pr, "indices", bj_num(bd_acc_add(q->g, I, 3 * nt, "SCALAR", 5125, 34963, 0))); bd_free(I);
        const char *mn = bj_s(bj_at(bj_get(q->g->root, "materials"), bj_i(pr, "material", -1)), "name", ""); if (!bj_get(pr, "material") || (sk && !strcmp(mn, "skin"))) {
            if (mat < 0) { BdMat m = bd_mat0(); double c[3]; const int hex = sk && sk->t == BJ_STR && bd_color(q->o, "skin", c); bd_skin_rgb(hex ? 0.4 : bd_range(sk, "melanin", 0.45, 0, 1), hex ? 0.02 : bd_range(sk, "blood", 0.004, 0, 0.2), m.rgb); if (hex) memcpy(m.rgb, c, sizeof c); m.rough = 0.48; m.ior = 1.4; m.nrm = 0.25; for (int e = 0; e < 3; e++) m.sheen[e] = 0.05; m.sheen_r = 0.4; if (!bj_get(pr, "material") && bj_get(at, "TEXCOORD_0")) m.nrm_tex = bd_pore_tex(q->g, 77); mat = bd_mat_add(q->g, "skin", &m); }        /* penugem: brilho rasante fraco */
            bj_set(pr, "material", bj_num(mat)); if (bj_get(at, "COLOR_0")) bj_del(at, "COLOR_0"); }
        if (q->K) {
            int c; BdV *n0; if (bj_get(at, "NORMAL")) { n0 = (BdV *)bd_acc_read(q->g, bj_i(at, "NORMAL", -1), 3, &c); if (c != n) bd_fail(g_bd_bad, "\"model\": attribute counts differ"); } else { n0 = BD_NEW(BdV, n); for (int v = 0; v < n; v++) n0[v] = r->m->vn[r->map[f + v]]; bj_set(at, "NORMAL", bj_num(bd_acc_v3(q->g, n0, n, 0))); }
            BdV **x, **y; bd_delta(q->bdx, q->bdn, r->raw->p + f, n0, r->map + f, n, q->K, &x, &y); BdJ *tg = bj_new(BJ_ARR), *mw = bj_new(BJ_ARR); for (int k = 0; k < q->K; k++) { BdJ *t = bj_push(tg, bj_new(BJ_OBJ)); bj_set(t, "POSITION", bj_num(bd_acc_v3(q->g, x[k], n, 1))); bj_set(t, "NORMAL", bj_num(bd_acc_v3(q->g, y[k], n, 0))); bj_push(mw, bj_num(0)); bd_free(x[k]); bd_free(y[k]); } bj_set(pr, "targets", tg); bj_set(me, "weights", mw);
        }
    }
}
static void bd_job_weights(BdJob *q) {              /* um canal de pesos por no com alvos: em cada quadro um alvo vale 1, com transicao linear */
    BdJ *no = bj_get(q->g->root, "nodes"), *ms = bj_get(q->g->root, "meshes"); if (!q->K) return;
    for (int a = 0; a < q->ntk; a++) { const BdTake *t = q->tk + a; if (t->first < 0) continue; const int N = t->loop ? t->n : t->n - 1; double *tm = BD_NEW(double, N + 1), *w = BD_NEW(double, (N + 1) * q->K); for (int i = 0; i <= N; i++) { tm[i] = t->dur * i / N; w[i * q->K + t->first + (t->loop ? i % N : i)] = 1; } const int in = bd_acc_add(q->g, tm, N + 1, "SCALAR", 5126, 0, 1), out = bd_acc_add(q->g, w, (N + 1) * q->K, "SCALAR", 5126, 0, 0); for (int i = 0; i < no->nv; i++) { const BdJ *mw = bj_get(bj_at(ms, bj_i(no->v[i], "mesh", -1)), "weights"); if (mw && mw->nv == q->K) bd_anim_chan(q->g, bj_at(bj_get(q->g->root, "animations"), a), i, "weights", in, out); } }
}
static long bd_count_tris(BdGlb *g) { long n = 0; const BdJ *no = bj_get(g->root, "nodes"), *ac = bj_get(g->root, "accessors"); for (int i = 0; i < no->nv; i++) { const BdJ *p = bj_get(bj_at(bj_get(g->root, "meshes"), bj_i(no->v[i], "mesh", -1)), "primitives"); for (int k = 0; p && k < p->nv; k++) n += bj_i(bj_at(ac, bj_i(p->v[k], "indices", bj_i(bj_get(p->v[k], "attributes"), "POSITION", -1))), "count", 0) / 3; } return n; }

/* veste um GLB com esqueleto ja carregado; o texto do resultado vai em note */
static void bd_dress(BdGlb *g, const BdJ *o, long max, char *note, size_t cap) {
    BdJob *q = BD_NEW(BdJob, 1); q->o = o; q->g = g; q->max = max; q->r = bd_rig_new(g); q->H = q->r->height; BdRig *r = q->r; bd_bind_pose(r); q->bind = bd_bvh_new(r->m); const long body = bd_count_tris(g); long left = max - body;
    #define BD_ASKS(k) (bj_get(o, k) && bj_get(o, k)->t != BJ_NULL && !(bj_get(o, k)->t == BJ_BOOL && !bj_get(o, k)->n))
    const double ww = BD_ASKS("wear") ? 1 : 0, wa = BD_ASKS("armor") ? 1 : 0, wh = BD_ASKS("hair") ? 0.8 : 0, wf = (BD_ASKS("fur") ? 1.6 : 0) + (BD_ASKS("feathers") ? 1.6 : 0), sum = ww + wa + wh + wf; if (sum > 0 && left < 800 * sum) { char nx[80]; snprintf(nx, sizeof nx, "set \"max_tris\":%ld", body + 8000); bd_fail(nx, "the body already uses %ld of the %ld triangles allowed", body, max); }
    if (ww) bd_job_wear(q, (long)(left * ww / sum)); bd_job_drape(q); for (int i = 0; i < q->npc; i++) bd_transfer(r, q->bind, q->pc[i].m, q->pc[i].c->type == 2 || q->pc[i].c->type == 3 ? 10 : 2, &q->pc[i].jt, &q->pc[i].w);
    long used = 0; for (int i = 0; i < q->npc; i++) used += q->pc[i].m->nt; left -= used; const double s2 = wa + wh + wf; if (wh) bd_job_hair(q, (long)(left * wh / s2)); bd_job_simulate(q); if (wa) bd_job_armor(q, (long)(left * wa / s2));
    bd_job_cloth_out(q); if (wf) { const long l2 = (long)(left * (BD_ASKS("fur") && BD_ASKS("feathers") ? 0.5 : 1) * wf / s2); bd_job_cover(q, "fur", 0, l2); bd_job_cover(q, "feathers", 1, l2); }
    if (q->h) {
        const BdJ *v = bj_get(o, "hair"); BdMat m = bd_mat0(); bd_hair_rgb(bd_range(v, "melanin", 1.1, 0, 12), bd_range(v, "red", 0.3, 0, 8), m.rgb); if (v->t == BJ_OBJ) bd_color(v, "color", m.rgb); m.rough = 0.42; m.ior = 1.55; const BdMat capm = m; m.base_tex = bd_strand_tex(g, 0, 31); m.two = m.mask = 1; const BdMesh *c = &q->rest.m; int *jt = BD_NEW(int, (c->n + q->cap->n) * BD_K); double *w = BD_NEW(double, (c->n + q->cap->n) * BD_K); for (int i = 0; i < c->n + q->cap->n; i++) { jt[i * BD_K] = q->headj; w[i * BD_K] = 1; }
        BdV **mx = NULL, **mn = NULL; if (q->K) bd_delta(q->hrx, q->hrn, c->p, c->vn, NULL, c->n, q->K, &mx, &mn); bd_mesh_out(g, "hair", c->p, c->vn, c->uv, c->n, c->t, c->nt, jt, w, r->skin, bd_mat_add(g, "hair", &m), mx, mn, q->K, -1); BdMat k = capm; for (int e = 0; e < 3; e++) k.rgb[e] *= 0.7; bd_normals(q->cap); bd_mesh_out(g, "hair_cap", q->cap->p, q->cap->vn, NULL, q->cap->n, q->cap->t, q->cap->nt, jt, w, r->skin, bd_mat_add(g, "hair_cap", &k), NULL, NULL, 0, -1); bb_fmt(&q->note, "hair %d cards from %d guides; ", q->ncard, q->h->ns);
    }
    bd_job_body_out(q); bd_job_weights(q); const long tris = bd_count_tris(g); if (tris > max) { char nx[80]; snprintf(nx, sizeof nx, "set \"max_tris\":%ld", tris + 200); bd_fail(nx, "the result has %ld triangles, more than the %ld allowed", tris, max); }
    char *z = note; size_t cp = cap; int l = snprintf(z, cp, "%ld triangles", tris); if (q->cl) l += snprintf(z + l, cp - (size_t)l, "; clothes: stretch %.1f%%, through skin %d, self %d", q->stretch * 100, q->cross, q->selfx); if (q->K && l < (int)cp) l += snprintf(z + l, cp - (size_t)l, "; %d simulated frames, worst through skin %d", q->K, q->scross); if (q->npl && l < (int)cp) l += snprintf(z + l, cp - (size_t)l, "; %d plates, %d still touching", q->npl, q->nohold); if (q->note.p && l < (int)cp) snprintf(z + l, cp - (size_t)l, "; %s", q->note.p);
}
