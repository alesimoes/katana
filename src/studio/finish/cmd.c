/* ---------- studio/finish/cmd.c: katana studio finish: o encadeamento, os arquivos e a folha de conferencia ---------- */
static const char SMF_HELP[] =
"katana studio finish <model> -o <folder> --class <what it is>      any model becomes a game asset (docs/studio/finish.md)\n"
"  For meshes made from a photo (heavy, messy, no scale, no parts) or any .glb .gltf .obj .fbx. One command: real size and direction, clean closed mesh,\n"
"  reduction, UV without overlap, color, normal, roughness and metal baked from the heavy mesh, copies for distance, convex collision, pivot, wheels apart.\n"
"  katana studio finish lods <person-live.glb> <folder/name>      name_lod1.glb to _lod3.glb of a figure with a skeleton: same head, hands and bones, no animations\n"
"  katana studio finish classes      the classes, with size, pivot and triangles\n"
"options: --name N  --size M (metres)  --axis height|width|length|longest (what --size measures)  --up y|z|x|-y|-z|-x  --front +z|-z|+x|-x\n"
"  --tris N  --texture PX  --lods 0..4  --pivot base|center|grip|handle|hinge|top  --mesh auto|keep|shell  --parts auto|none|loose\n"
"  --photo cut.png: the picture the object was made from, with a transparent background: its colors and fine drawing go back on the object\n"
"  --mesh shell: a new closed surface around what is seen; auto uses it only when the original cannot be closed\n"
"  --parts auto: wheels of a vehicle, or the parts the file already has; loose: every large loose piece is a part\n"
"writes: N.glb, N_lod1.glb.., N_col.glb (collision), N.png (before and after). A vehicle also gets fivem/, the same with the bones of FiveM.\n";
typedef struct { int opaque, carry; const char *in, *out, *name, *cls, *axis, *up, *front, *pivot, *mesh, *parts, *photo; double size; long tris; int tex, lods; } SmfOpt;
typedef struct { uint8_t *p[4]; size_t n[4]; } SmfPng;      /* cor, rugosidade e metal, normal, brilho */
static void smf_png_free(SmfPng *g) { for (int i = 0; i < 4; i++) free(g->p[i]); memset(g, 0, sizeof *g); }
typedef struct { const SmfMaps *m; int alpha; SmfPng *g; } SmfPngJob;
static void smf_png_job(void *q, int i) {
    SmfPngJob *j = q; const int W = j->m->W; const uint8_t *s[4] = {j->m->base, j->m->orm, j->m->nrm, j->m->emis}; if (!s[i]) return; if (i || j->alpha) { j->g->p[i] = si_png_mem(s[i], W, W, i ? 3 : 4, &j->g->n[i]); return; }
    uint8_t *q3 = xalloc((size_t)W * W, 3); for (size_t k = 0; k < (size_t)W * W; k++) memcpy(q3 + 3 * k, s[0] + 4 * k, 3); j->g->p[0] = si_png_mem(q3, W, W, 3, &j->g->n[0]); free(q3);
}
static SmfPng smf_png(const SmfMaps *m, int alpha) { SmfPng g; memset(&g, 0, sizeof g); SmfPngJob j = {m, alpha, &g}; smf_each(4, smf_png_job, &j); return g; }

/* a parte p de m no espaco do no dela; turn: frente em -Z, como o jogo pede */
static GeoMesh *smf_sub(const GeoMesh *m, int p, SiV c, int turn) {
    uint8_t *k = GEO_NEW(uint8_t, m->nt); int n = 0; for (int t = 0; t < m->nt; t++) n += k[t] = m->mat[t] / 4 == p; if (!n) { free(k); return NULL; }
    GeoMesh *s = geo_copy(m); geo_keep(s, k); geo_compact(s); free(k); GeoXf x = geo_xf_id(); if (turn) x.m[0] = x.m[10] = -1; x.m[3] = turn ? c.x : -c.x; x.m[7] = -c.y; x.m[11] = turn ? c.z : -c.z; geo_transform(s, x); return s;
}
static int smf_node(GeoScene *s, const char *name, int up, int mesh, SiV c, int turn) { const int n = geo_scene_node(s, name, up, mesh); s->node[n].t[0] = turn ? -c.x : c.x; s->node[n].t[1] = c.y; s->node[n].t[2] = turn ? -c.z : c.z; return n; }
/* m: malha com mat = parte * 4 + grupo. g NULL: colisao, sem material, uma malha por casco (sol, com a parte em sp) */
static int smf_write(const char *path, const char *name, const SmfHigh *h, const GeoMesh *m, const SmfPng *g, const char *tag, GeoMesh *const *sol, const int *sp, int ns, int trimesh, int turn, const char *extras) {
    GeoScene *s = geo_scene(); int im[4] = {-1, -1, -1, -1}, mt[3] = {-1, -1, -1}, bone[64]; char t[160]; for (int k = 0; g && k < 4; k++) if (g->p[k]) im[k] = geo_scene_image(s, g->p[k], g->n[k], "image/png");
    for (int k = 0; g && k < 3; k++) {
        int on = 0; for (int i = 0; i < m->nt && !on; i++) on = (m->mat[i] & 3) == k; if (!on) continue; static const char *const P[3] = {"baked", "cutout", "glass"}; const float w[4] = {1, 1, 1, 1}; snprintf(t, sizeof t, "%s_%.40s%s", P[k], name, tag);
        mt[k] = geo_scene_mat(s, t, w, im[1] >= 0 ? 1 : 0, 1); GeoMat *a = &s->mat[mt[k]]; a->alpha = k; a->double_sided = h->two[k]; a->tex_base = im[0]; a->tex_mr = a->tex_occ = im[1]; a->tex_normal = im[2]; a->tex_emis = im[3]; if (im[3] >= 0) a->emissive[0] = a->emissive[1] = a->emissive[2] = 1;
    }
    const SiV z = {0, 0, 0}; const int root = geo_scene_node(s, turn ? "chassis" : name, -1, -1); if (extras) s->node[root].extras = geo_dup(extras);
    for (int p = 0; p < h->np && p < 64; p++) bone[p] = !turn ? root : h->part[p].wheel ? smf_node(s, h->part[p].bone, root, -1, h->part[p].c, 1) : root;
    for (int p = 0; g && p < h->np && p < 64; p++) {
        const SmfPart *q = &h->part[p]; GeoMesh *a = smf_sub(m, p, q->c, turn); if (!a) continue; for (int i = 0; i < a->nt; i++) a->mat[i] = mt[a->mat[i] & 3]; snprintf(t, sizeof t, "%s%s", turn && q->wheel ? q->bone : q->name, turn || !strcmp(q->name, name) ? "_mesh" : "");
        smf_node(s, t, bone[p], geo_scene_mesh(s, a, t), turn && q->wheel ? z : q->c, turn);
    }
    for (int i = 0; i < ns; i++) { const SmfPart *q = &h->part[sp[i]]; GeoMesh *a = geo_copy(sol[i]); GeoXf x = geo_xf_id(); if (turn) x.m[0] = x.m[10] = -1; x.m[3] = turn ? q->c.x : -q->c.x; x.m[7] = -q->c.y; x.m[11] = turn ? q->c.z : -q->c.z; geo_transform(a, x); geo_normals(a, 20); snprintf(t, sizeof t, "%.40s_%d%s", h->np > 1 ? q->name : name, i, turn ? "" : trimesh ? "-colonly" : "-convcolonly"); smf_node(s, t, bone[sp[i]], geo_scene_mesh(s, a, t), turn && q->wheel ? z : q->c, turn); }
    const int ok = geo_glb_save(s, path); if (!ok) si_fail("choose another folder, or look at the message", "%s", geo_err()); geo_scene_free(s); return ok;
}

/* ---- partes ---- */
static int smf_part_add(SmfHigh *h, const char *name, const char *bone, SiV c) { h->part = realloc(h->part, (size_t)(h->np + 1) * sizeof *h->part); if (!h->part) die("out of memory"); SmfPart *p = &h->part[h->np]; memset(p, 0, sizeof *p); snprintf(p->name, sizeof p->name, "%s", name); snprintf(p->bone, sizeof p->bone, "%s", bone); p->c = c; return h->np++; }
static void smf_wheel_parts(SmfHigh *h, const char *name) {
    double zl = 1e9; for (int i = 0; i < h->car.n; i++) zl = si_min(zl, h->car.w[i].c.z); int mid = 0; double zm = 1e9; smf_part_add(h, name, "chassis", si_v(0, 0, 0));
    for (int i = 0; i < h->car.n; i++) {
        const SiWheel *w = &h->car.w[i]; char b[32]; const char s = w->side >= 0 ? 'l' : 'r'; const int back = w->c.z < zl + 1e-3; if (!w->front && !back && fabs(w->c.z - zm) > 1e-3) { mid++; zm = w->c.z; }
        if (w->front) snprintf(b, sizeof b, "wheel_%cf", s); else if (back) snprintf(b, sizeof b, "wheel_%cr", s); else snprintf(b, sizeof b, "wheel_%cm%d", s, mid); const int p = smf_part_add(h, w->name, b, w->c); h->part[p].wheel = 1; h->part[p].front = w->front; h->part[p].r = w->r; h->part[p].width = w->x1 - w->x0;
    }
    for (int t = 0; t < h->m.nt; t++) { int p = 0; for (int i = 0; i < h->car.n; i++) if (h->m.T[t].obj == h->car.w[i].obj) p = i + 1; h->m.T[t].obj = p; }
}
/* partes pelos nos do arquivo (how 'n') ou pelas pecas soltas com mais de 3% da area ('l'); a primeira e a maior e fica com as miudezas */
static void smf_split_parts(SmfHigh *h, char how, const char *name) {
    SiModel *m = &h->m; int np, k = m->no, *id = xalloc((size_t)m->nt + 1, sizeof *id); if (how == 'l') { int *pid = si_posid(m, &np), *pc = si_pieces(m, pid, np, &k); for (int t = 0; t < m->nt; t++) id[t] = pc[pid[m->T[t].v[0]]]; free(pid); free(pc); } else for (int t = 0; t < m->nt; t++) id[t] = m->T[t].obj;
    double *A = xalloc((size_t)k + 1, 8), all = 0; SiV *lo = xalloc((size_t)k + 1, sizeof *lo), *hi = xalloc((size_t)k + 1, sizeof *hi); int *to = xalloc((size_t)k + 1, sizeof *to), big = 0; for (int i = 0; i < k; i++) { lo[i] = si_v(1e30, 1e30, 1e30); hi[i] = si_v(-1e30, -1e30, -1e30); to[i] = -1; }
    for (int t = 0; t < m->nt; t++) { const int i = id[t]; const double a = si_len(si_tn(m, t)); A[i] += a; all += a; for (int e = 0; e < 3; e++) { const float *p = m->V[m->T[t].v[e]].p; lo[i] = si_v(si_min(lo[i].x, p[0]), si_min(lo[i].y, p[1]), si_min(lo[i].z, p[2])); hi[i] = si_v(si_max(hi[i].x, p[0]), si_max(hi[i].y, p[1]), si_max(hi[i].z, p[2])); } }
    for (int i = 1; i < k; i++) if (A[i] > A[big]) big = i; to[big] = smf_part_add(h, how == 'n' && m->O[big].name[0] ? m->O[big].name : name, "chassis", si_v(0, 0, 0));
    for (int n = 1; n < 32; n++) { int b = -1; for (int i = 0; i < k; i++) if (to[i] < 0 && A[i] > (how == 'n' ? .01 : .03) * all && (b < 0 || A[i] > A[b])) b = i; if (b < 0) break; char nm[80]; if (how == 'n') snprintf(nm, sizeof nm, "%s", m->O[b].name); else snprintf(nm, sizeof nm, "%.50s_part%d", name, n); const SiV c = how == 'n' && si_len(si_f3(m->O[b].piv)) > 0 ? si_f3(m->O[b].piv) : si_mul(si_add(lo[b], hi[b]), .5); to[b] = smf_part_add(h, nm, "chassis", c); }
    for (int i = 0; i < k; i++) if (to[i] < 0) {      /* miudeza: vai com a parte cuja caixa esta mais perto */
        double bd = 1e300; int b = 0; const SiV c = si_mul(si_add(lo[i], hi[i]), .5); for (int j = 0; j < k; j++) if (to[j] >= 0 && to[j] >= 0) { const SiV d = {si_max(0, si_max(lo[j].x - c.x, c.x - hi[j].x)), si_max(0, si_max(lo[j].y - c.y, c.y - hi[j].y)), si_max(0, si_max(lo[j].z - c.z, c.z - hi[j].z))}; const double q = si_len(d) + 1e-3 * si_len(si_sub(hi[j], lo[j])); if (q < bd) { bd = q; b = to[j]; } } to[i] = -2 - b; }
    for (int t = 0; t < m->nt; t++) { const int q = to[id[t]]; m->T[t].obj = q < -1 ? -2 - q : q; } free(id); free(A); free(lo); free(hi); free(to);
}

/* ---- antes e depois: a origem, o resultado, as copias e a colisao, pelo renderizador do estudio ---- */
static int smf_sheet(SmfHigh *h, const char *glb, const char *l1, const char *ln, const char *col, const char *path) {
    const int W = 420, H = 360; SiPic o = si_pic(4 * W, 3 * H); SiV lo, hi; si_box(&h->m, &lo, &hi); const SiV c = si_mul(si_add(lo, hi), .5), d = si_sub(hi, lo); const double sp = 1.08 * si_max(d.y + .3 * sqrt(d.x * d.x + d.z * d.z), sqrt(d.x * d.x + d.z * d.z) * H / W); static const double A[4][2] = {{35, 16}, {90, 0}, {0, 4}, {215, 16}};
    for (int i = 0; i < h->m.nm; i++) if (h->m.M[i].te >= 0) memset(h->m.M[i].emis, 0, sizeof h->m.M[i].emis);      /* quem desenha nao abre a textura do brilho */
    SiTx tx = si_textures(&h->m, 1); for (int i = 0; i < 4; i++) si_view1(&o, i * W, 0, W, H, &h->m, &tx, NULL, NULL, A[i][0], A[i][1], c, sp); si_txfree(&tx); int ok = 1; const char *f[4] = {glb, l1, ln, col};
    for (int k = 0; k < 4 && ok; k++) { if (!f[k][0]) continue; SiModel m; if (!si_load(f[k], &m)) { ok = 0; break; } for (int i = 0; i < m.nm; i++) if (m.M[i].te >= 0) memset(m.M[i].emis, 0, sizeof m.M[i].emis); tx = si_textures(&m, 1); for (int i = 0; i < (k ? 1 : 4); i++) si_view1(&o, k ? (k - 1) * W : i * W, k ? 2 * H : H, W, H, &m, &tx, NULL, NULL, A[i][0], A[i][1], c, sp); if (k == 1 || (k == 0 && !l1[0])) si_view1(&o, 3 * W, 2 * H, W, H, &m, &tx, NULL, NULL, 35, -30, c, sp); si_txfree(&tx); si_free(&m); }      /* a ultima: por baixo */
    ok = ok && si_png(path, o.px, o.w, o.h, 3); free(o.px); return ok;
}
static long smf_file(const char *p) { struct stat st; return stat(p, &st) ? 0 : (long)st.st_size; }
static double smf_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec; }
static int smf_unwrap(GeoMesh *m, int tex, int *charts, double *fill) { GeoUnwrap o = {60, fmax(2, tex / 512.0), tex}; GeoUvInfo u; memset(&u, 0, sizeof u); for (int t = 0; t < m->nt; t++) m->grp[t] = -1; if (!geo_unwrap(m, &o, &u)) return si_fail("use a larger --texture or fewer --tris", "%s", geo_err()); *charts = u.charts; *fill = u.fill; smf_normals(m, 45); return geo_tangents(m) ? 1 : si_fail("report this model", "%s", geo_err()); }

/* reducao das copias: cada roda tem uma parte garantida, senao vira um caco antes do resto do carro */
static void smf_reduce(GeoMesh **pm, const SmfHigh *h, int target) {
    GeoMesh *m = *pm; int nw = 0; for (int p = 0; p < h->np; p++) nw += h->part[p].wheel; if (!nw) { GeoSimplify s = {target, 0, 0}; geo_simplify(m, &s, NULL); return; }
    GeoMesh *out = geo_new(); uint8_t *k = GEO_NEW(uint8_t, m->nt); const double f = (double)target / m->nt; int left = target;
    for (int p = h->np - 1; p >= 0; p--) {
        if (p && !h->part[p].wheel) continue; int n = 0; for (int t = 0; t < m->nt; t++) { const int q = m->mat[t] / 4; n += k[t] = p ? q == p : !h->part[q].wheel; } if (!n) continue;
        GeoMesh *a = geo_copy(m); geo_keep(a, k); geo_compact(a); const int least = target / (4 * nw) < 120 ? target / (4 * nw) : 120; GeoSimplify s = {p ? (int)fmax(least, n * f) : left, 0, 0}; if (n > s.target) geo_simplify(a, &s, NULL); left -= a->nt; if (left < 24) left = 24; geo_append(out, a, NULL); geo_free(a);
    }
    free(k); geo_free(m); *pm = out;
}
static int smf_run(const SmfOpt *o, SiRep *rep, char *next, size_t ncap) {
    SmfHigh h; memset(&h, 0, sizeof h); const double t0 = smf_now(); const char *car; const SmfClass *C = smf_class(o->cls, &car); char all[900]; if (!C) { smf_names(all, sizeof all); return si_fail(all, "\"%.60s\" is not a class", o->cls); }
    char name[64]; if (o->name) snprintf(name, sizeof name, "%s", o->name); else si_mkname(o->in, name, sizeof name); if (!si_isname(name)) return si_fail("give --name", "\"%.60s\" is not a name: small letters, digits and _, starting with a letter, up to 40", name);
    SiV ax; if ((o->up && !si_axis(o->up, &ax)) || (o->front && (!si_axis(o->front, &ax) || ax.y != 0))) return si_fail("use y, z, x, -y, -z, -x for --up; +z, -z, +x, -x for --front", "a direction is not valid"); if (!si_load(o->in, &h.m)) return 0;
    SiModel *m = &h.m; const int src = m->nt; GeoMesh *w = NULL, *L = NULL, *lod[4] = {0}, *sol[80]; int sp[80], ns = 0, ok = 0; SmfTree tr = {0}; SmfPhoto *photo = NULL; SmfMaps mp = {0}, lm = {0}; SmfPng png = {0}; CyBuf ex = {0};

    /* lugar, direcao, tamanho, partes */
    if (m->nb) { si_dropbones(m); si_note(m, "the skeleton was left out: a person or animal goes through StudioModel"); } m->nmo = 0;
    si_upright(m, o->up); si_clean(m, 1); { const int k = smf_dust(m); if (k) si_rep(rep, 0, "%d loose specks around the object were dropped", k); } if (!m->nt) { si_fail("export the model again", "nothing was left after cleaning"); goto end; }
    if (o->opaque) { const int k = smf_unclear(m); if (k) si_rep(rep, 0, "%d points the network made see-through by mistake took the color around them", k); }
    if (car) {
        if (!o->up) { SiV a, b; si_box(m, &a, &b); const SiV d = si_sub(b, a); if (d.y > .95 * si_max(d.x, d.z) && d.z < .8 * si_max(d.x, d.y)) { si_xform(m, si_qarc(si_v(0, 0, 1), si_v(0, 1, 0)), 1, si_v(0, 0, 0)); si_note(m, "the file had the vehicle standing on its end: Z was taken as up; --up changes it"); } }
        if (!(o->front && *o->front)) smf_square(m); const char k = o->parts ? o->parts[0] : 'a';
        if (k == 'n' || !si_vehicle(m, &h.car, car, o->size, o->front)) { if (k != 'n') si_note(m, "DEFECT: wheels were not separated: %s; %s", g_si_err, g_si_next); g_si_err[0] = g_si_next[0] = 0; h.car.n = 0; si_ground(m); smf_part_add(&h, name, "chassis", si_v(0, 0, 0)); for (int t = 0; t < m->nt; t++) m->T[t].obj = 0; } else smf_wheel_parts(&h, name);
    } else {
        const char *what; smf_orient(m, C, o->up, o->front); smf_scale(m, C, o->size, o->axis); const char pk = o->pivot ? (!strcmp(o->pivot, "grip") ? 'g' : !strcmp(o->pivot, "handle") ? 'k' : !strcmp(o->pivot, "hinge") ? 'h' : !strcmp(o->pivot, "top") ? 't' : !strcmp(o->pivot, "center") ? 'c' : 'b') : C->piv;
        const SiV p = smf_pivot(m, pk, &what); si_xform(m, (SiQ){0, 0, 0, 1}, 1, si_mul(p, -1)); si_rep(rep, 0, "pivot: %s", what); const char k = o->parts ? o->parts[0] : 'a';
        if (k == 'l') smf_split_parts(&h, 'l', name); else if (k == 'a' && m->no > 1 && m->no <= 32) smf_split_parts(&h, 'n', name); else { smf_part_add(&h, name, "chassis", si_v(0, 0, 0)); for (int t = 0; t < m->nt; t++) m->T[t].obj = 0; }
    }
    smf_open(&h); smf_groups(&h); smf_look(&h); h.solid = o->opaque; h.carry = o->carry; if (o->opaque) { for (int t = 0; t < m->nt; t++) h.code[t] &= ~3; h.two[SMF_SOLID] = 1; } if (!m->nt) { si_fail("export the model again", "nothing can be seen"); goto end; }
    SiV lo, hi; si_box(m, &lo, &hi); const SiV sz = si_sub(hi, lo); const double D = si_len(sz); si_rep(rep, 0, "class %s: %.3f wide, %.3f high, %.3f long, in metres", C->n, sz.x, sz.y, sz.z);
    if (h.hidden) si_rep(rep, 0, "%ld triangles inside, which nobody sees, were dropped", h.hidden); if (h.turned) si_rep(rep, 0, "%ld triangles were inside out and were turned", h.turned);

    /* malha de trabalho */
    SmfFix fx; double shut = 0; memset(&fx, 0, sizeof fx); w = smf_work(&h); smf_tidy(w, &fx); const char mk = o->mesh ? o->mesh[0] : 'a'; const long want = o->tris > 0 ? o->tris : C->tris;
    const int blade = m->has_c && (!strcmp(C->n, "sword") || !strcmp(C->n, "knife") || !strcmp(C->n, "axe"));      /* lamina da rede: sempre com casca nova; as faces dela apontam para qualquer lado e metade da textura se perdia */
    if (mk == 's' || (mk == 'a' && w->nt > 500 && (blade || (m->has_c && !strcmp(C->n, "strap")) || fx.broken > (h.solid && o->carry ? .02 : .06)))) { int res = want >= 20000 ? 384 : 256; const double big = si_max(sz.x, si_max(sz.y, sz.z)), fine = cbrt(15e6 / si_max(sz.x * sz.y * sz.z / (big * big * big), 1e-3)); if (fine > 1.5 * res) res = (int)si_min(fine, 900);      /* coisa comprida e fina (lamina, tira): a grade cabe mais fina, e o fio nao sai em dentes */
        fx.shell = smf_shell(&w, h.np, res, 1, want, &shut, h.solid); if (!fx.shell) si_note(m, "DEFECT: the new surface could not be made: %s", geo_err()); else { h.two[SMF_SOLID] = 1; if (blade) smf_sand(w, 10); geo_drop_bad(w, NULL, NULL); fx.after = geo_check(w, 0); } }
    si_rep(rep, 0, "mesh: %d triangles, %d pieces, %d open edges, %d edges with more than two faces; %d small holes closed%s; now %d open edges%s", src, fx.before.components, fx.before.open_edges, fx.before.nonmanifold_edges, fx.holes, fx.shell ? "; a new closed surface was made around it" : "", fx.after.open_edges, fx.after.closed ? ", closed" : "");
    if (shut > 0) si_rep(rep, 0, "openings up to %.0f mm were closed: there were more of them than %ld triangles can draw", 1000 * shut, want);
    if (w->nt > want) { smf_crumbs(w, .003 * D, 0); GeoSimplify f = {(int)(o->tris > 0 ? want : want / 8), o->tris > 0 ? 0 : .0004 * D, 0}, s = {(int)want, 0, 0}; geo_simplify(w, &f, NULL); if (w->nt > want) geo_simplify(w, &s, NULL); if (w->nt > 1.3 * want) { smf_crumbs(w, .012 * D, 0); geo_simplify(w, &s, NULL); } }
    if (w->nt > 1.6 * want) si_note(m, "the shape did not go under %d triangles without breaking; --mesh shell does", w->nt);
    double mx, mean; smf_dev(&h, w, &mx, &mean); si_rep(rep, 0, "reduced to %d triangles; the surface moved %.2f mm on average, %.1f mm at most (%.2f%% of the size)", w->nt, 1000 * mean, 1000 * mx, 100 * mx / D);

    /* UV e texturas */
    int tex = o->tex > 0 ? o->tex : C->tex, any = 0; if (!(o->tex > 0)) { double px = 0; for (int i = 0; i < m->ni; i++) if (h.tx[i].rgb) for (int k = 0; k < m->nm; k++) if (m->M[k].tb == i) { px += (double)h.tx[i].w * h.tx[i].h; break; } if (!(px > 0) && m->has_c) px = m->nv / .25;      /* a UV usa parte do mapa, e cada ponto pede mais de um texel */ int lim = car ? 2048 : 1024; while (px > 0 && lim * (double)lim < .9 * px) lim *= 2; if (tex > lim) tex = lim; } { int q = 256; while (q < tex && q < 8192) q *= 2; tex = q; }
    L = w; w = NULL; int charts, fl, ov; double fill; if (!smf_unwrap(L, tex, &charts, &fill)) goto end; const int uvok = geo_uv_check(L, &fl, &ov); const double tuv = smf_now();
    tr = smf_tree(&h); const double cage = si_clamp(1.3 * mx, .004 * D, .02 * D); if (o->photo) { double fit; photo = smf_photo(&h, tr.b[tr.n - 1], tr.map[tr.n - 1], L, o->photo, &fit); if (photo) si_rep(rep, 0, "photo: its camera was found (outlines match %.0f%%); its colors and fine drawing are on the object%s", 100 * fit, photo->mx || photo->mz ? ", mirrored to the side it does not show" : ""); if (photo && photo->moved > 0) si_rep(rep, 0, "photo: seen from %.0f degrees to the side and %.0f up; pulled onto the features of the object, %.1f points on average", fmod(fmod(photo->q.yaw, 360) + 540, 360) - 180, photo->q.pitch, photo->moved); if (photo && fit < .91) si_rep(rep, 0, "the shape differs from the picture in places (outlines match %.0f%%): another seed gives another shape", 100 * fit); if (!photo) si_rep(rep, 0, "photo: not used, the outline of the object does not match it (%.0f%%); the colors are the ones of the network", 100 * fit); }
    if (photo && photo->weave) { int k = 0; for (int i = 0; i < photo->weave->n; i++) { k += photo->weave->m[i].amp > .1f; if (getenv("SMF_DBG")) { const SmfStuff *M = &photo->weave->m[i]; fprintf(stderr, "stuff %d key %.2f %.2f %.2f rms %.3f full %.2f amp %.2f n %d\n", i, M->key[0], M->key[1], M->key[2], M->rms, M->full, M->amp, M->n); } } if (k) si_rep(rep, 0, "photo: the fine drawing of %d materials (fur, wool) also covers the side it does not show", k); }
    mp = smf_bake(&h, &tr, L, tex, tex <= 2048 ? 2 : 1, cage, 0, fx.shell ? .005 * D : h.solid ? .002 * D : 0, photo); for (int t = 0; t < L->nt; t++) any |= (L->mat[t] & 3) != SMF_SOLID;
    si_rep(rep, !uvok, "UV: %d pieces, %.0f%% of the map used, %s", charts, 100 * fill, uvok ? "no overlap" : geo_err()); si_rep(rep, !fx.shell && mp.hit && mp.miss > .1 * mp.hit, "textures: %d px, color, normal, roughness and metal%s, baked from the heavy mesh; %.1f%% of the points had no direct hit and took the nearest", tex, mp.emis ? ", light" : "", mp.hit ? 100.0 * mp.miss / mp.hit : 0);

    /* extras, colisao */
    if (!si_mkdirs(o->out)) goto end; const int trimesh = !C->solid; { GeoMesh *q = geo_copy(L); geo_drop(q, GEO_UV | GEO_NR | GEO_TG); for (int t = 0; t < q->nt; t++) q->mat[t] = q->mat[t] / 4; GeoSimplify s = {trimesh ? 3000 : 40000, 0, 0}; geo_weld(q, 1e-5 * D); smf_slight(q); if (q->nt > s.target) geo_simplify(q, &s, NULL);
        int *tri = xalloc((size_t)q->nt + 1, sizeof *tri), nb = 0; for (int p = 0; p < h.np; p++) nb += !h.part[p].wheel; for (int p = 0; p < h.np && ns < 78; p++) {
            const SmfPart *P = &h.part[p]; if (P->wheel) { sol[ns] = smf_wheel_solid(P->r, P->width); GeoXf x = geo_xf_id(); x.m[3] = P->c.x; x.m[7] = P->c.y; x.m[11] = P->c.z; geo_transform(sol[ns], x); sp[ns++] = p; continue; } int n = 0; for (int t = 0; t < q->nt; t++) if (q->mat[t] == p) tri[n++] = t; if (!n) continue;
            if (trimesh) { uint8_t *k = GEO_NEW(uint8_t, q->nt); for (int t = 0; t < q->nt; t++) k[t] = q->mat[t] == p; GeoMesh *a = geo_copy(q); geo_keep(a, k); geo_compact(a); for (int t = 0; t < a->nt; t++) a->mat[t] = 0; free(k); sol[ns] = a; sp[ns++] = p; continue; }
            int cap = nb > 1 ? C->solid / nb : C->solid; if (cap < 1) cap = 1; if (cap > 78 - ns) cap = 78 - ns; const int k = smf_solids(q, tri, n, cap, sol + ns); for (int i = 0; i < k; i++) sp[ns + i] = p; ns += k; }
        free(tri); geo_free(q); }
    const double base = C->size, now = C->ax == 'h' ? sz.y : C->ax == 'w' ? sz.x : C->ax == 'l' ? sz.z : si_max(sz.x, si_max(sz.y, sz.z)), mass = car && h.car.n ? h.car.mass : C->mass * pow(now / base, 3); int nf = 0; for (int i = 0; i < ns; i++) nf += sol[i]->nt;
    si_pf(&ex, "{\"kind\":\"%s\",\"class\":\"%s\",\"collision\":{\"shape\":\"box\",\"size\":[%.4f,%.4f,%.4f],\"mass\":%.4g,\"file\":\"%s_col.glb\"}", car ? "vehicle" : "model", car && *car ? car : C->n, sz.x, sz.y, sz.z, mass, name);
    if (h.car.n) { cy_str(&ex, ",\"vehicle\":{\"wheels\":["); for (int i = 0; i < h.car.n; i++) { const SiWheel *q = &h.car.w[i]; si_pf(&ex, "%s{\"node\":\"%s\",\"at\":[%.4f,%.4f,%.4f],\"radius\":%.4f,\"width\":%.4f,\"steer\":%s,\"drive\":%s}", i ? "," : "", q->name, q->c.x, q->c.y, q->c.z, q->r, q->x1 - q->x0, q->front ? "true" : "false", q->front ? "false" : "true"); } cy_str(&ex, "]}"); } cy_put(&ex, '}'); cy_put(&ex, 0);
    const int fm = car && h.car.n; char f[1500], l1[1500] = "", ln[1500] = "", fd[1300], col[1500]; snprintf(fd, sizeof fd, "%.1200s/fivem", o->out); if (fm && !si_mkdirs(fd)) goto end;
    snprintf(col, sizeof col, "%.1200s/%s_col.glb", o->out, name); if (!smf_write(col, name, &h, NULL, NULL, "", sol, sp, ns, trimesh, 0, NULL)) goto end; if (fm) { snprintf(f, sizeof f, "%s/%s_col.glb", fd, name); if (!smf_write(f, name, &h, NULL, NULL, "", sol, sp, ns, 0, 1, NULL)) goto end; }
    if (trimesh) si_rep(rep, 0, "collision: the mesh itself with %d triangles (for things that do not move)", nf); else si_rep(rep, 0, "collision: %d convex solids, %d faces; mass %.3g kg", ns, nf, mass);

    /* niveis: o 0 e o principal; as copias usam a mesma UV enquanto ela deixa, com a textura pela metade a cada nivel */
    static const double R[5] = {1, .4, .13, .04, .015}, CR[5] = {0, .004, .01, .02, .03}; char glb[1500]; snprintf(glb, sizeof glb, "%.1200s/%s.glb", o->out, name); long prev = 0; const int lods = o->lods >= 0 ? o->lods : car ? 4 : 3; CyBuf ls = {0}; lm = mp; int fine = 1;
    for (int k = 1; k < 5; k++) { snprintf(f, sizeof f, "%.1200s/%s_lod%d.glb", o->out, name, k); remove(f); if (fm) { snprintf(f, sizeof f, "%s/%s_lod%d.glb", fd, name, k); remove(f); } }      /* copia de uma vez anterior nao pode ir junto */
    for (int k = 0; k <= lods && fine; k++) {
        GeoMesh *a = L; SmfMaps own = {0}; char tag[16] = ""; if (k) {
            if (lm.W > 256) { SmfMaps x = smf_half(&lm); if (lm.base != mp.base) smf_maps_free(&lm); lm = x; } a = geo_copy(L); geo_drop(a, GEO_NR | GEO_TG); smf_crumbs(a, CR[k] * D, 0); const int goal = (int)si_max(24, L->nt * R[k]); smf_reduce(&a, &h, goal);
            const int many = k >= 3 && (fx.after.components > 40 || a->nt > 1.4 * goal); if (many || a->nt > 1.4 * goal) {      /* costuras da UV seguram a forma, ou muitas pecas pequenas que se desfazem: UV e texturas proprias; com muitas pecas, uma casca unica */
                GeoMesh *b = geo_copy(many ? L : a); geo_drop(b, GEO_UV | GEO_NR | GEO_TG); int c2, shell = 0; double f2; if (many) { for (int t = 0; t < b->nt; t++) b->mat[t] = b->mat[t] / 4 * 4; geo_weld(b, 1e-5 * D); shell = smf_shell(&b, h.np, k == 3 ? 110 : 80, 0, goal, NULL, h.solid); geo_drop_bad(b, NULL, NULL); } if (shell && h.np == 1) { GeoSimplify s = {goal, .012 * D, 0}; geo_simplify(b, &s, NULL); } else smf_reduce(&b, &h, goal);
                int W2 = lm.W, fit = 0; if (shell || (!many && b->nt < .8 * a->nt)) while (!(fit = smf_unwrap(b, W2, &c2, &f2)) && W2 < 2 * lm.W) { W2 *= 2; g_si_err[0] = 0; }
                if (fit) { double x2, y2; smf_dev(&h, b, &x2, &y2); own = smf_bake(&h, &tr, b, W2, 1, si_clamp(1.3 * x2, .004 * D, .05 * D), shell, fx.shell ? .01 * D : 0, photo); geo_free(a); a = b; snprintf(tag, sizeof tag, "_lod%d", k); } else { geo_free(b); g_si_err[0] = 0; }
            }
            if (a->nt > .88 * prev) { geo_free(a); smf_maps_free(&own); break; } if (!own.W) { smf_normals(a, 45); geo_tangents(a); } lod[k - 1] = a;
        }
        smf_png_free(&png); png = smf_png(own.W ? &own : &lm, any); const int px = own.W ? own.W : lm.W; smf_maps_free(&own); if (k) snprintf(f, sizeof f, "%.1200s/%s_lod%d.glb", o->out, name, k); else snprintf(f, sizeof f, "%s", glb);
        fine = smf_write(f, name, &h, a, &png, tag, NULL, NULL, 0, 0, 0, (char *)ex.p); if (k == 1) snprintf(l1, sizeof l1, "%s", f); if (k > 1) snprintf(ln, sizeof ln, "%s", f); si_pf(&ls, "%s%d (%d px, %.1f MB%s)", k ? ", " : "", a->nt, px, (double)smf_file(f) / 1048576, tag[0] ? ", own UV" : "");
        if (fine && fm) { if (k) snprintf(f, sizeof f, "%s/%s_lod%d.glb", fd, name, k); else snprintf(f, sizeof f, "%s/%s.glb", fd, name); fine = smf_write(f, name, &h, a, &png, tag, NULL, NULL, 0, 0, 1, NULL); } prev = a->nt;
    }
    cy_put(&ls, 0); if (fine) si_rep(rep, 0, "triangles by distance: %s", (char *)ls.p); cy_free(&ls); if (!fine) goto end;
    { char *sv = NULL, nt[1500]; snprintf(nt, sizeof nt, "%s", m->note); for (char *l = strtok_r(nt, "\n", &sv); l; l = strtok_r(NULL, "\n", &sv)) { if (!strncmp(l, "DEFECT: ", 8)) si_rep(rep, 1, "%s", l + 8); else si_rep(rep, 0, "%s", l); } }
    if (h.np > 1) { CyBuf s = {0}; for (int p = 0; p < h.np; p++) si_pf(&s, "%s%s", p ? " " : "", h.part[p].name); cy_put(&s, 0); si_rep(rep, 0, "parts: %s", (char *)s.p); cy_free(&s); }
    snprintf(f, sizeof f, "%.1200s/%s.png", o->out, name); if (!smf_sheet(&h, glb, l1, ln, col, f)) goto end; si_rep(rep, 0, "time: %.0f s (%.0f until the UV)", smf_now() - t0, tuv - t0); si_rep(rep, 0, "model: %s", glb); si_rep(rep, 0, "picture: %s (top: what came; middle: the result; bottom: two copies for distance, the collision, from below)", f);
    if (fm) snprintf(next, ncap, "look at the picture; for FiveM use %s/%s.glb", fd, name); else snprintf(next, ncap, "look at the picture"); ok = 1;
end:
    if (lm.base && lm.base != mp.base) smf_maps_free(&lm); smf_maps_free(&mp); smf_png_free(&png); smf_tree_free(&tr); smf_photo_free(photo); for (int i = 0; i < ns; i++) geo_free(sol[i]); for (int i = 0; i < 4; i++) if (lod[i]) geo_free(lod[i]); if (L) geo_free(L); if (w) geo_free(w); cy_free(&ex); smf_high_free(&h); return ok;
}
#include "studio/finish/far.c"        /* copias para distancia de uma figura com esqueleto */
static int smf_main(int argc, char **argv) {
    g_si_err[0] = g_si_next[0] = 0; if (argc < 1 || !strcmp(argv[0], "help") || !strcmp(argv[0], "--help")) { fputs(SMF_HELP, stdout); return argc < 1 ? 2 : 0; }
    if (!strcmp(argv[0], "classes")) { static const char *const P[] = {"base", "center", "grip", "handle", "hinge"}; for (int i = 0; i < SMF_NCLS; i++) { const SmfClass *c = &SMF_CLS[i]; printf("%-12s %5.2f m %-8s pivot %-7s %6d triangles  %s\n", c->n, c->size, c->ax == 'h' ? "high" : c->ax == 'w' ? "wide" : c->ax == 'l' ? "long" : "longest", P[c->piv == 'b' ? 0 : c->piv == 'c' ? 1 : c->piv == 'g' ? 2 : c->piv == 'k' ? 3 : 4], c->tris, c->alias); } printf("vehicle      ground   %d triangles:", SMF_CAR.tris); for (int i = 0; i < SI_NCLS; i++) printf(" %s (%.2f m)", SI_CLS[i].n, SI_CLS[i].len); printf("\n"); return 0; }
    if (!strcmp(argv[0], "lods")) { if (argc != 3) { fputs(SMF_HELP, stdout); return 2; } const int n = smf_far(argv[1], argv[2]); if (!n) { fprintf(stderr, "error: %s\nnext: %s\n", g_si_err, g_si_next); return 1; } printf("studio finish lods: ok, %d\n", n); return 0; }
    SmfOpt o; memset(&o, 0, sizeof o); o.lods = -1; const struct { const char *k; const char **s; const char *in; } K[] = {{"-o", &o.out, NULL}, {"--name", &o.name, NULL}, {"--class", &o.cls, NULL}, {"--axis", &o.axis, "height|width|length|longest"}, {"--up", &o.up, NULL}, {"--front", &o.front, NULL}, {"--pivot", &o.pivot, "base|center|grip|handle|hinge|top"}, {"--mesh", &o.mesh, "auto|keep|shell"}, {"--parts", &o.parts, "auto|none|loose"}, {"--photo", &o.photo, NULL}};
    for (int i = 0; i < argc; i++) {
        const char *a = argv[i]; if (a[0] != '-') { if (o.in) { fprintf(stderr, "error: too many arguments: %s\n", a); return 2; } o.in = a; continue; } if (i + 1 >= argc) { fprintf(stderr, "error: %s needs a value\n", a); return 2; } const char *v = argv[++i]; size_t k = 0; while (k < sizeof K / sizeof *K && strcmp(a, K[k].k)) k++;
        if (k < sizeof K / sizeof *K) { if (K[k].in && !smf_word(K[k].in, v)) { fprintf(stderr, "error: %s takes one of: %s\n", a, K[k].in); return 2; } *K[k].s = v; continue; }
        char *e; const double x = strtod(v, &e); if (*e || !si_fin(x) || x < 0) { fprintf(stderr, "error: %s needs a number, not \"%s\"\n", a, v); return 2; }
        if (!strcmp(a, "--opaque")) { o.opaque = x != 0; } else if (!strcmp(a, "--carry")) o.carry = x != 0; else if (!strcmp(a, "--size")) o.size = x; else if (!strcmp(a, "--tris")) o.tris = (long)si_clamp(x, x > 0 ? 50 : 0, 2000000); else if (!strcmp(a, "--texture")) o.tex = (int)si_clamp(x, 0, 8192); else if (!strcmp(a, "--lods")) o.lods = (int)si_clamp(x, 0, 4); else { fprintf(stderr, "error: %s is not an option\n%s", a, SMF_HELP); return 2; }
    }
    if (!o.in || !o.out) { fprintf(stderr, "error: say the model and the folder\nnext: katana studio finish chair.glb -o parts --class chair\n"); return 2; }
    SiRep r = {{0}, 0}; char next[1500] = ""; const int ok = smf_run(&o, &r, next, sizeof next); if (r.o.n) printf("%.*s", (int)r.o.n, (char *)r.o.p); cy_free(&r.o); if (!ok) return si_errout(); printf("studio finish: %s\nnext: %s\n", r.bad ? "DONE, WITH DEFECTS (above)" : "ok", next); return 0;
}
