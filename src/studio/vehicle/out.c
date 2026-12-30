/* ---------- studio/vehicle/out.c: o veiculo vira arquivos: GLB com os ossos do jogo, copias de longe, colisao, fotos (docs/studio/vehicle.md) ----------
 * Por dentro a frente e +Z; nos arquivos e -Z (o que o exportador do FiveM pede): meia volta em Y na hora de gravar. */
enum { VO_LIGHT = VM_N, VO_N = VM_N + 13 };      /* um material por lampada do jogo: light_id 1 a 13 */
static const char *const VO_LNAME[13] = {"light_head_l", "light_head_r", "light_tail_l", "light_tail_r", "light_ind_lf", "light_ind_rf", "light_ind_lr", "light_ind_rr", "light_brake_l", "light_brake_r", "light_brake_m", "light_rev_l", "light_rev_r"};
typedef struct { VhModel *m; HsSurf a; int t0[73], uv_left; } VhWhole;      /* tudo numa malha so; os triangulos da parte i vao de t0[i] a t0[i + 1] */
static GV3 vo_scale(const VhAskd *q, GV3 p) { return gv(p.x * q->k[0], p.y * q->k[1], p.z * q->k[2]); }
static GV3 vo_turn(GV3 p) { return gv(-p.x, p.y, -p.z); }
static int vo_wheel(const char *b) { return !strncmp(b, "wheel_", 6) || !strncmp(b, "hub_", 4); }
/* cada lampada acende sozinha no jogo: separa luz branca, vermelha e ambar pelo lugar */
static void vo_lights(VhWhole *w) {
    HsSurf *a = &w->a; double red = 0, n = 0; for (int e = 0; e < 2; e++) for (int p = 0; p < w->m->np; p++) {
        const char *b = w->m->part[p].bone; if (!strcmp(b, "interior")) continue; const int boot = !strcmp(b, "boot");
        for (int i = w->t0[p]; i < w->t0[p + 1]; i++) {
            const int M = a->mat[i]; if (M != VM_LED && M != VM_RED && M != VM_AMBER) continue; GV3 c = gv(0, 0, 0); for (int k = 0; k < 3; k++) c = gv_mad(c, a->p[a->t[i][k]], 1 / 3.); const double x = fabs(c.x), W = w->m->c.s.W / 2; const int R = c.x < 0;
            if (!e) { if (M == VM_RED && !boot) { red += x; n++; } continue; }
            const double cut = n > 0 ? red / n : .5 * W; int id; if (M == VM_LED) id = c.z > 0 ? 1 + R : 12 + R; else if (M == VM_AMBER) id = (c.z > 0 ? 5 : 7) + R; else if (boot) id = x < .30 * W ? 11 : n > 0 ? 11 : x < .60 * W ? 9 + R : 3 + R; else id = (x > cut ? 3 : 9) + R; a->mat[i] = VO_LIGHT + id - 1;
        }
    }
}
static VhWhole vo_whole(const VhAskd *q, double detail) {
    VhWhole w; memset(&w, 0, sizeof w); w.a = hs_new(); w.m = vh_build(&q->s, detail); vh_interior(w.m); for (int i = 0; i < w.m->np; i++) { w.t0[i] = w.a.nt; hs_add(&w.a, &w.m->part[i].s); hs_free(&w.m->part[i].s); w.m->part[i].s = hs_new(); } w.t0[w.m->np] = w.a.nt;
    const VhAtlas at = vh_atlas(&q->s); w.uv_left = vh_paint_atlas(&w.a, &at, &q->s); vo_lights(&w); return w;
}
static void vo_free(VhWhole *w) { hs_free(&w->a); vh_free(w->m); }
/* medidas pedidas: a carroceria estica; a roda so cresce por igual, para continuar redonda */
static void vo_fit(VhWhole *w, const VhAskd *q) {
    HsSurf *a = &w->a; VhModel *m = w->m; char *done = GEO_NEW(char, a->nv + 1);
    for (int p = 0; p < m->np; p++) { VhPart *P = &m->part[p]; const int wh = vo_wheel(P->bone); const GV3 c = P->pivot, C = vo_scale(q, c); for (int i = w->t0[p]; i < w->t0[p + 1]; i++) for (int k = 0; k < 3; k++) { const int v = a->t[i][k]; if (done[v]) continue; done[v] = 1; if (wh) a->p[v] = gv_mad(C, gv_sub(a->p[v], c), q->k[1]); else { a->p[v] = vo_scale(q, a->p[v]); a->n[v] = gv_norm(gv(a->n[v].x / q->k[0], a->n[v].y / q->k[1], a->n[v].z / q->k[2])); } } P->pivot = C; }
    free(done); for (int i = 0; i < m->nd; i++) m->dm[i].at = vo_scale(q, m->dm[i].at);
    for (int p = 0; p < m->np; p++) if (!strncmp(m->part[p].bone, "wind", 4) && w->t0[p + 1] > w->t0[p]) { GV3 lo = gv(1e9, 1e9, 1e9), hi = gv(-1e9, -1e9, -1e9); for (int i = w->t0[p]; i < w->t0[p + 1]; i++) for (int k = 0; k < 3; k++) { const GV3 v = a->p[a->t[i][k]]; lo = gv(fmin(lo.x, v.x), fmin(lo.y, v.y), fmin(lo.z, v.z)); hi = gv(fmax(hi.x, v.x), fmax(hi.y, v.y), fmax(hi.z, v.z)); } m->part[p].pivot = gv_mul(gv_add(lo, hi), .5); }      /* vidro gira em volta do proprio meio */
}
/* materiais: os da foto, os das lampadas, e o que o jogo precisa saber de cada um */
static void vo_mats(const VhSpec *s, VhMat *M) { vh_mats(s, M); for (int i = 0; i < 13; i++) { M[VO_LIGHT + i] = M[i < 2 || i > 10 ? VM_LED : i >= 4 && i < 8 ? VM_AMBER : VM_RED]; M[VO_LIGHT + i].name = VO_LNAME[i]; } }
static int vo_mat(GeoScene *g, const VhSpec *s, const VhMat *M, int i, int base, int mr, int scr) {
    static const char *const GTA[VM_N] = {"vehicle_paint4", "vehicle_shuts", "vehicle_generic", "vehicle_generic", "vehicle_vehglass", "vehicle_generic", "vehicle_mesh", "vehicle_mesh", "vehicle_tire", "vehicle_vehglass_inner", "vehicle_generic", "vehicle_vehglass_inner", "vehicle_generic", "vehicle_generic", "vehicle_mesh", "vehicle_mesh", "vehicle_interior", "vehicle_interior", "vehicle_generic", "vehicle_mesh", "vehicle_licenseplate", "vehicle_dash_emissive",
        "vehicle_interior", "vehicle_interior", "vehicle_interior", "vehicle_interior", "vehicle_mesh", "vehicle_dash_emissive", "vehicle_generic"};
    const VhMat *v = &M[i]; const int tex = v->tex == 1 && base >= 0, em = v->emit > 0; float c[4] = {v->base[0], v->base[1], v->base[2], 1}; if (tex) c[0] = c[1] = c[2] = 1; if (v->trans > 0) { c[3] = i == VM_GLASS ? (float)(.35 + .45 * s->tint) : i == VM_LENS ? .18f : .55f; if (i == VM_GLASS) c[0] = c[1] = c[2] = .012f; }
    const int id = geo_scene_mat(g, v->name, c, tex ? 1 : v->metal, tex ? 1 : v->rough); GeoMat *o = &g->mat[id]; o->coat = v->coat; o->coat_rough = v->coat_rough; if (tex) { o->tex_base = base; o->tex_mr = mr; } if (em) { memcpy(o->emissive, v->base, 12); o->glow = v->emit; } if (v->tex == 2 && scr >= 0) o->tex_base = o->tex_emis = scr; o->double_sided = v->trans > 0;
    if (i >= VO_LIGHT) snprintf(o->extras, sizeof o->extras, "{\"katana\":{\"class\":\"plastic\",\"gta\":\"vehicle_lightsemissive\",\"light_id\":%d}}", i - VO_LIGHT + 1);
    else snprintf(o->extras, sizeof o->extras, "{\"katana\":{\"class\":\"%s\",\"gta\":\"%s\"%s}}", !strcmp(v->klass, "carpaint") ? "paint" : !strcmp(v->klass, "rubber") || !strcmp(v->klass, "light") ? "plastic" : v->klass, GTA[i], i == VM_RIM ? ",\"layer\":\"WHEEL\"" : (i == VM_PAINT || i == VM_JAMB) && s->decal == VD_NONE ? ",\"layer\":\"PRIMARY\"" : "");      /* com desenho a cor ja esta na textura: sem camada, o jogo nao tinge */
    return id;
}
/* costura: cada ponto sao 4 triangulos em volta de um topo; cada um ganha o seu quadradinho do mapa, visto de cima */
static void vo_stitch_uv(GeoMesh *g) {
    int n = 0; for (int i = 0; i < g->nt; i++) n += g->mat[i] == VM_STITCH; if (!n) return; const int q = (n + 3) / 4, side = (int)ceil(sqrt(q)); int c = 0, id[4], k = 0; for (int i = 0; i < g->nt; i++) if (g->mat[i] == VM_STITCH) { id[k++] = i; if (k < 4) continue; k = 0;
        GV3 m = gv(0, 0, 0), N = m; double L = 0; GV3 ax = VX; for (int e = 0; e < 4; e++) { const int *t = g->t[id[e]]; N = gv_add(N, gv_cross(gv_sub(g->p[t[1]], g->p[t[0]]), gv_sub(g->p[t[2]], g->p[t[0]]))); for (int j = 0; j < 3; j++) { m = gv_mad(m, g->p[t[j]], 1 / 12.); const GV3 d = gv_sub(g->p[t[(j + 1) % 3]], g->p[t[j]]); if (gv_len(d) > L) { L = gv_len(d); ax = d; } } }
        N = gv_norm(N); ax = gv_norm(gv_mad(ax, N, -gv_dot(ax, N))); const GV3 ay = gv_cross(N, ax); double R = 1e-9; for (int e = 0; e < 4; e++) for (int j = 0; j < 3; j++) R = fmax(R, gv_dist(g->p[g->t[id[e]][j]], m)); for (int e = 0; e < 4; e++) for (int j = 0; j < 3; j++) { const GV3 d = gv_sub(g->p[g->t[id[e]][j]], m); g->uv[3 * id[e] + j][0] = (float)((c % side + .5 + .45 * gv_dot(d, ax) / R) / side); g->uv[3 * id[e] + j][1] = (float)((c / side + .5 + .45 * gv_dot(d, ay) / R) / side); } c++; }
}
/* tira do modelo de perto o que nao muda a forma em 0,3 mm: caixas e placas saem dos cortes com muito triangulo no plano. Pintura, telas e costura ficam como estao */
static GeoMesh *vo_trim(GeoMesh *g) {
    GeoMesh *r[2]; for (int e = 0; e < 2; e++) { r[e] = geo_new(); geo_attr(r[e], GEO_NR | GEO_UV); int *id = GEO_NEW(int, g->nv + 1); memset(id, 0xff, sizeof(int) * (size_t)g->nv); for (int i = 0; i < g->nt; i++) { const int M = g->mat[i]; if ((M == VM_PAINT || M == VM_SCREEN || M == VM_STITCH) == e) continue; int v[3]; for (int k = 0; k < 3; k++) { const int x = g->t[i][k]; if (id[x] < 0) id[x] = geo_vert(r[e], g->p[x]); v[k] = id[x]; } const int t = geo_tri(r[e], v[0], v[1], v[2], M); memcpy(r[e]->nr[3 * t], g->nr[3 * i], 36); memcpy(r[e]->uv[3 * t], g->uv[3 * i], 24); } free(id); }
    if (r[1]->nt) { for (int i = 0; i < 3 * r[1]->nt; i++) r[1]->uv[i][0] = r[1]->uv[i][1] = 0; geo_weld(r[1], 1e-6); const GeoSimplify o = {1, .0003, 0}; geo_simplify(r[1], &o, NULL); }
    const int b = r[0]->nv; for (int i = 0; i < r[1]->nv; i++) geo_vert(r[0], r[1]->p[i]); for (int i = 0; i < r[1]->nt; i++) { const int t = geo_tri(r[0], r[1]->t[i][0] + b, r[1]->t[i][1] + b, r[1]->t[i][2] + b, r[1]->mat[i]); memcpy(r[0]->nr[3 * t], r[1]->nr[3 * i], 36); memset(r[0]->uv[3 * t], 0, 24); } geo_free(r[1]); geo_free(g); return r[0];
}
/* a parte p em volta do seu osso, ja virada; UV proprio para o que nao e pintura */
static GeoMesh *vo_mesh(const VhWhole *w, int p, int level, int *uvbad) {
    const HsSurf *a = &w->a; const GV3 c = w->m->part[p].pivot; GeoMesh *g = geo_new(); geo_attr(g, GEO_NR | GEO_UV); int *id = GEO_NEW(int, a->nv + 1); memset(id, 0xff, sizeof(int) * (size_t)a->nv);
    for (int i = w->t0[p]; i < w->t0[p + 1]; i++) { if (level >= 2 && a->mat[i] == VM_JAMB) continue; int v[3]; for (int k = 0; k < 3; k++) { const int x = a->t[i][k]; if (id[x] < 0) id[x] = geo_vert(g, vo_turn(gv_sub(a->p[x], c))); v[k] = id[x]; } if (gv_len(gv_cross(gv_sub(g->p[v[1]], g->p[v[0]]), gv_sub(g->p[v[2]], g->p[v[0]]))) < 1e-10) continue;
        const GV3 fn = gv_cross(gv_sub(g->p[v[1]], g->p[v[0]]), gv_sub(g->p[v[2]], g->p[v[0]])); GV3 an = gv(0, 0, 0); for (int k = 0; k < 3; k++) an = gv_add(an, vo_turn(a->n[a->t[i][k]])); const int fl = gv_dot(fn, an) < 0;      /* o jogo so desenha a frente: quem manda e a normal */
        const int t = geo_tri(g, v[0], v[fl ? 2 : 1], v[fl ? 1 : 2], a->mat[i]); for (int k = 0; k < 3; k++) { const int x = a->t[i][fl && k ? 3 - k : k]; const GV3 n = vo_turn(a->n[x]); g->nr[3 * t + k][0] = (float)n.x; g->nr[3 * t + k][1] = (float)n.y; g->nr[3 * t + k][2] = (float)n.z; memcpy(g->uv[3 * t + k], a->uv[x], 8); } }
    free(id); if (!level) g = vo_trim(g);
    GeoMesh *u = geo_new(); int *ls = GEO_NEW(int, g->nt + 1), n = 0; for (int i = 0; i < g->nt; i++) if (g->mat[i] != VM_PAINT && g->mat[i] != VM_SCREEN && g->mat[i] != VM_STITCH) { int v[3]; for (int k = 0; k < 3; k++) v[k] = geo_vert(u, g->p[g->t[i][k]]); geo_tri(u, v[0], v[1], v[2], 0); ls[n++] = i; }
    if (n) { geo_weld(u, 0); const GeoUnwrap o = {70, 2, 2048}; int ok = u->nt == n && geo_unwrap(u, &o, NULL); if (!ok) { const GeoUnwrap o2 = {70, 1, 4096}; ok = u->nt == n && geo_unwrap(u, &o2, NULL); } if (ok) for (int i = 0; i < n; i++) memcpy(g->uv[3 * ls[i]], u->uv[3 * i], 24); else { ++*uvbad; fprintf(stderr, "uv %s: %s\n", w->m->part[p].bone, geo_err()); } }
    free(ls); geo_free(u); vo_stitch_uv(g); return g;
}
static int vo_node(const GeoScene *g, const char *n) { for (int i = 0; i < g->nnode; i++) if (!strcmp(g->node[i].name, n)) return i; return 0; }
static void vo_place(GeoScene *g, int i, GV3 at, GV3 up) { const GV3 d = vo_turn(gv_sub(at, up)); g->node[i].t[0] = d.x; g->node[i].t[1] = d.y; g->node[i].t[2] = d.z; }
/* esqueleto igual em todos os arquivos: ossos sao nos sem malha */
static GeoScene *vo_bones(const VhWhole *w, const VhAskd *q, int level) {
    GeoScene *g = geo_scene(); const VhModel *m = w->m; const VhSpec *s = &q->s; char x[400]; geo_scene_node(g, "chassis", -1, -1);
    snprintf(x, sizeof x, "{\"katana\":{\"kind\":\"vehicle\",\"level\":%d,\"mass\":%.0f,\"body\":\"%s\",\"wheel_radius\":%.4f,\"wheel_width\":%.4f,\"rim_radius\":%.4f,\"seats\":%d,\"doors\":%d,\"decal\":\"%s\"}}", level, q->mass, VB_NAME[s->body], s->R * q->k[1], s->tw * q->k[1], s->rim * q->k[1], s->seats, s->doors, VD_NAME[s->decal]); g->node[0].extras = geo_dup(x);
    for (int i = 0; i < m->np; i++) if (strcmp(m->part[i].bone, "interior")) geo_scene_node(g, m->part[i].bone, 0, -1); for (int i = 0; i < m->nd; i++) geo_scene_node(g, m->dm[i].bone, 0, -1);
    for (int i = 0; i < m->np; i++) if (strcmp(m->part[i].bone, "interior")) { const VhPart *P = &m->part[i]; const int k = vo_node(g, P->bone), u = vo_node(g, P->parent); GV3 up = gv(0, 0, 0); for (int j = 0; j < m->np; j++) if (!strcmp(m->part[j].bone, P->parent)) up = m->part[j].pivot; g->node[k].parent = u; vo_place(g, k, P->pivot, up); }
    for (int i = 0; i < m->nd; i++) { const VhDummy *D = &m->dm[i]; const int k = vo_node(g, D->bone); GV3 up = gv(0, 0, 0); for (int j = 0; j < m->np; j++) if (!strcmp(m->part[j].bone, D->parent)) up = m->part[j].pivot; g->node[k].parent = vo_node(g, D->parent); vo_place(g, k, D->at, up); }
    return g;
}
/* PNG RGB comprimido na memoria; half: quantas vezes a imagem cai pela metade */
static void vo_chunk(CyBuf *o, const char *ty, const uint8_t *d, size_t n) { uint8_t b[4]; png_be32(b, (uint32_t)n); cy_add(o, b, 4); const size_t at = o->n; cy_add(o, ty, 4); if (n) cy_add(o, d, n); png_be32(b, cy_crc32(0, o->p + at, n + 4, 0xEDB88320u)); cy_add(o, b, 4); }
static void vo_png(CyBuf *o, const TqTex *t, int half) {
    int w = t->w, h = t->h; uint8_t *p = xalloc((size_t)w * h, 3); for (size_t i = 0; i < (size_t)w * h; i++) memcpy(p + 3 * i, t->px + 4 * i, 3); while (half-- > 0 && w > 512) { const int W = w / 2, H = h / 2; for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) for (int k = 0; k < 3; k++) p[3 * ((size_t)y * W + x) + k] = (uint8_t)((p[3 * ((size_t)2 * y * w + 2 * x) + k] + p[3 * ((size_t)2 * y * w + 2 * x + 1) + k] + p[3 * ((size_t)(2 * y + 1) * w + 2 * x) + k] + p[3 * ((size_t)(2 * y + 1) * w + 2 * x + 1) + k] + 2) / 4); w = W; h = H; }
    const size_t row = 3 * (size_t)w + 1; uint8_t *r = xalloc(row * h, 1); for (int y = 0; y < h; y++) { r[y * row] = y ? 2 : 0; for (size_t i = 0; i < row - 1; i++) r[y * row + 1 + i] = (uint8_t)(p[y * (row - 1) + i] - (y ? p[(y - 1) * (row - 1) + i] : 0)); }
    CyBuf z = {0}; cy_compress(&z, r, row * h, CYZ_ZLIB); uint8_t hd[13]; png_be32(hd, (uint32_t)w); png_be32(hd + 4, (uint32_t)h); hd[8] = 8; hd[9] = 2; hd[10] = hd[11] = hd[12] = 0; cy_add(o, "\x89PNG\r\n\x1a\n", 8); vo_chunk(o, "IHDR", hd, 13); vo_chunk(o, "IDAT", z.p, z.n); vo_chunk(o, "IEND", NULL, 0); cy_free(&z); free(r); free(p);
}
/* o que some de longe */
static int vo_skip(const char *b, int level) { return (level >= 2 && (!strcmp(b, "steeringwheel") || !strncmp(b, "hub_", 4))) || (level >= 3 && !strcmp(b, "interior")); }
static GeoScene *vo_scene(const VhWhole *w, const VhAskd *q, const VhMat *M, int level, long target, const TqTex *tb, const TqTex *tr, int *uvbad) {
    GeoScene *g = vo_bones(w, q, level); const VhModel *m = w->m; GeoMesh *mesh[72] = {0}; long tot = 0, fix = 0; int as[72], used[VO_N], map[VO_N]; memset(used, 0, sizeof used);
    for (int p = 0; p < m->np; p++) {
        as[p] = p; if (vo_skip(m->part[p].bone, level) || w->t0[p + 1] == w->t0[p]) continue; if (vo_wheel(m->part[p].bone)) { char b[32]; snprintf(b, sizeof b, "%s", m->part[p].bone); char *e = b + strlen(b) - 1; if (*e == 'r') { *e = 'f'; for (int j = 0; j < p; j++) if (!strcmp(m->part[j].bone, b)) as[p] = j; } }      /* roda de tras usa a malha da frente */
        if (as[p] == p) mesh[p] = vo_mesh(w, p, level, uvbad); if (mesh[as[p]]) { tot += mesh[as[p]]->nt; if (level >= 2 && vo_wheel(m->part[p].bone)) fix += mesh[as[p]]->nt; }
    }
    if (target > 0 && tot > target) { const double r = fmax(.01, (double)(target - fix) / (double)(tot - fix)); for (int p = 0; p < m->np; p++) { if (mesh[p] && !(level >= 2 && vo_wheel(m->part[p].bone))) { const GeoSimplify o = {(int)fmax(12, mesh[p]->nt * r), 0, 0}; geo_simplify(mesh[p], &o, NULL); if (level >= 2 && mesh[p]->nt) geo_normals(mesh[p], 40); } } }
    for (int p = 0; p < m->np; p++) if (mesh[p]) for (int i = 0; i < mesh[p]->nt; i++) { if (level >= 3 && mesh[p]->mat[i] == VM_GLASS) mesh[p]->mat[i] = VM_TINT; used[mesh[p]->mat[i]] = 1; }      /* sem interior, o vidro de longe e escuro e opaco */
    int base = -1, mr = -1; if (tb && tb->px) for (int e = 0; e < 2; e++) { CyBuf z = {0}; vo_png(&z, e ? tr : tb, level); const int id = geo_scene_image(g, z.p, z.n, "image/png"); if (e) mr = id; else base = id; cy_free(&z); }
    int scr = -1; if (used[VM_SCREEN] && g_vh_screen.px) { CyBuf z = {0}; vo_png(&z, &g_vh_screen, level); scr = geo_scene_image(g, z.p, z.n, "image/png"); cy_free(&z); }
    for (int i = 0; i < VO_N; i++) map[i] = used[i] ? vo_mat(g, &q->s, M, i, base, mr, scr) : 0;
    int at[72]; for (int p = 0; p < m->np; p++) { at[p] = -1; if (mesh[p]) { for (int i = 0; i < mesh[p]->nt; i++) mesh[p]->mat[i] = map[mesh[p]->mat[i]]; char nm[48]; snprintf(nm, sizeof nm, "%s_mesh", m->part[p].bone); at[p] = geo_scene_mesh(g, mesh[p], nm); } if (at[as[p]] < 0) continue; char nm[48]; snprintf(nm, sizeof nm, "%s_mesh", m->part[p].bone); geo_scene_node(g, nm, strcmp(m->part[p].bone, "interior") ? vo_node(g, m->part[p].bone) : 0, at[as[p]]); }
    return g;
}
/* colisao: solidos convexos nos mesmos ossos */
static GeoScene *vo_col(const VhWhole *w, const VhAskd *q) {
    GeoScene *g = vo_bones(w, q, 0); const VhModel *m = w->m; const VhSpec *s = &m->c.s; const HsSurf *H = &m->c.hull; static const float C[3][4] = {{.2f, .5f, .9f, 1}, {.4f, .9f, .9f, 1}, {.2f, .2f, .2f, 1}}; static const char *const N[3] = {"col_metal", "col_glass", "col_rubber"}, *const K[3] = {"CAR_METAL", "CAR_GLASS_WEAK", "RUBBER"};
    for (int i = 0; i < 3; i++) { const int id = geo_scene_mat(g, N[i], C[i], 0, .5f); snprintf(g->mat[id].extras, sizeof g->mat[id].extras, "{\"katana\":{\"gta_collision\":\"%s\"}}", K[i]); }
    const double by = (s->belt + s->beltr) / 2, z1 = s->cowl - .1, z2 = s->body == VB_PICKUP ? s->glassr - .03 : m->c.ax[1] + s->R; const int bed = s->body == VB_PICKUP; static const char *const PN[4] = {"chassis.front", "chassis.middle", "chassis.rear", "chassis.cabin"};
#define VO_ADD(pts, dirs, pad, mt, bone, nm) { for (int i_ = 0; i_ < (pts).n; i_++) (pts).p[i_] = vo_turn((pts).p[i_]); GeoMesh *c_ = hs_convex(&(pts), dirs, pad, mt); if (c_) geo_scene_node(g, nm, vo_node(g, bone), geo_scene_mesh(g, c_, nm)); free((pts).p); }
    for (int k = 0; k < 4; k++) { if (k == 2 && bed) continue; HsPts P = {0}; for (int i = 0; i < H->nv; i++) { const GV3 p = H->p[i]; const int in = k == 3 ? p.y > by - .06 && (s->body != VB_WEDGE || p.z > -s->L * .30) && (s->body == VB_WEDGE ? p.z < s->cowl : 1) && !(p.y < by + .10 && (p.z > s->cowl + .12 || (s->body != VB_WEDGE && p.z < s->glassr - .12))) : k == 0 ? p.z > z1 && p.y < by + .25 : k == 1 ? p.z <= z1 + .06 && p.z >= z2 - .06 && p.y < by + .02 : p.z < z2; if (in) hs_pts(&P, vo_scale(q, p)); } VO_ADD(P, 40, .05, 0, "chassis", PN[k]) }
    if (bed) { const double x = s->W / 2, a = m->c.zr + .09, b = z2, f = s->clear + .36; const double B[4][6] = {{-x + .02, x - .02, s->clear, f, a, b}, {.795 * x, x - .01, f - .02, s->deck, a, b}, {-x + .01, -.795 * x, f - .02, s->deck, a, b}, {-x + .06, x - .06, f - .02, s->deck, b - .05, b}}; static const char *const BN[4] = {"chassis.floor", "chassis.wall_l", "chassis.wall_r", "chassis.wall_f"}; for (int k = 0; k < 4; k++) { HsPts P = {0}; for (int i = 0; i < 8; i++) hs_pts(&P, vo_scale(q, gv(B[k][i & 1], B[k][2 + (i >> 1 & 1)], B[k][4 + (i >> 2)]))); VO_ADD(P, 8, .02, 0, "chassis", BN[k]) } }
    for (int p = 0; p < m->np; p++) { const char *b = m->part[p].bone; const int wh = !strncmp(b, "wheel_", 6), gl = !strncmp(b, "wind", 4); if (!wh && !gl && strncmp(b, "door_", 5) && strcmp(b, "bonnet") && strcmp(b, "boot") && strncmp(b, "bumper_", 7)) continue; if (w->t0[p + 1] == w->t0[p]) continue; HsPts P = {0}; for (int i = w->t0[p]; i < w->t0[p + 1]; i++) for (int k = 0; k < 3; k++) hs_pts(&P, gv_sub(w->a.p[w->a.t[i][k]], m->part[p].pivot)); char nm[48]; snprintf(nm, sizeof nm, "%s.0", b); VO_ADD(P, wh ? 60 : 26, .03, wh ? 2 : gl ? 1 : 0, b, nm) }
#undef VO_ADD
    return g;
}
/* para a foto: portas, capo e tampa girados nas dobradicas. o que: 1 portas, 2 capo, 4 tampa de tras; 8 sem os vidros: a camera esta dentro, e o tracado so acha a luz do ceu por um vao livre */
static HsSurf vo_open(const VhWhole *w, int what) {
    HsSurf a = hs_copy(&w->a); if (what & 8) { for (int i = 0; i < a.nt; i++) if (a.mat[i] == VM_GLASS || a.mat[i] == VM_TINT) a.t[i][1] = a.t[i][2] = a.t[i][0]; } const VhModel *m = w->m; const int body = m->c.s.body; for (int p = 0; p < m->np; p++) {
        const char *b = m->part[p].bone; int r = -1; for (int j = 0; j < m->np; j++) if (!strcmp(m->part[j].bone, m->part[p].parent)) r = j; if (r >= 0 && strncmp(m->part[r].bone, "door_", 5) && strcmp(m->part[r].bone, "boot")) r = -1; const VhPart *h = &m->part[r >= 0 ? r : p]; b = h->bone;
        const int door = !strncmp(b, "door_", 5), hood = !strcmp(b, "bonnet"), boot = !strcmp(b, "boot"); if (!((door && what & 1) || (hood && what & 2) || (boot && what & 4))) continue; const double g = (door ? (strstr(b, "dside") ? -64 : 64) : hood ? -52 : body == VB_PICKUP || body == VB_WEDGE ? -86 : body == VB_HATCH ? 78 : 66) * GEO_PI / 180, co = cos(g), si = sin(g); const GV3 c = h->pivot;
        char *done = GEO_NEW(char, a.nv + 1); for (int i = w->t0[p]; i < w->t0[p + 1]; i++) for (int k = 0; k < 3; k++) { const int v = a.t[i][k]; if (done[v]) continue; done[v] = 1; GV3 d = gv_sub(a.p[v], c), n = a.n[v]; if (door) { d = gv(d.x * co + d.z * si, d.y, -d.x * si + d.z * co); n = gv(n.x * co + n.z * si, n.y, -n.x * si + n.z * co); } else { d = gv(d.x, d.y * co - d.z * si, d.y * si + d.z * co); n = gv(n.x, n.y * co - n.z * si, n.y * si + n.z * co); } a.p[v] = gv_add(c, d); a.n[v] = n; } free(done);
    } return a;
}
/* de onde cada foto e tirada; devolve o que fica aberto */
static void vo_look(VhView *v, GV3 eye, GV3 d, double fov, double ex) { const double l = gv_len(d); v->dist = l; v->at = gv_add(eye, d); v->az = atan2(-d.x, -d.z) * 180 / GEO_PI; v->el = asin(geo_clamp(-d.y / l, -1, 1)) * 180 / GEO_PI; v->fov = fov; v->exposure = ex; v->day = 1; }
static int vo_view(const VhWhole *w, const VhAskd *q, const char *n, VhView *v) {
    const VhSpec *s = &q->s; const double L = s->L * q->k[2], H = s->H * q->k[1], zf = s->L / 2; const VhCab b = vh_cab(&w->m->c); *v = (VhView){40, 5, 1.62 * L, 27, gv(0, H * .47, 0), q->w, q->h, q->spp, 1.0};
#define IS(t) (!strcmp(n, t))
    if (IS("front34_r")) v->az = -40; else if (IS("rear34")) v->az = 145, v->el = 8; else if (IS("side")) v->az = 90, v->el = 3; else if (IS("front")) v->az = 0, v->el = 4, v->dist = 1.3 * L; else if (IS("rear")) v->az = 180, v->el = 5, v->dist = 1.3 * L; else if (IS("top")) v->az = 90, v->el = 62;
    else if (IS("lamp")) v->az = 32, v->el = 6, v->dist = .52 * L, v->at = gv(s->W * .33, s->hood * .88 * q->k[1], L / 2 - .1); else if (IS("cabin")) v->az = 62, v->el = 16, v->dist = .72 * L, v->at = gv(0, H * .72, s->cowl * .4);
    else if (IS("driver")) vo_look(v, vo_scale(q, b.eye), gv(-.20, -.29, 1), 58, 1.8), v->open = 8; else if (IS("dash")) vo_look(v, vo_scale(q, gv(0, b.belt + .20, b.zd - .78)), gv(0, -.24, 1), 52, 1.8), v->open = 8; else if (IS("seats")) vo_look(v, vo_scale(q, gv(.06, b.belt + .20, b.zd + .02)), gv(-.10, -.36, -1), 68, 1.8), v->open = 8;
    else if (IS("open")) { v->az = 48; v->el = 13; v->dist = 1.75 * L; v->exposure = 1.25; return 7; } else if (IS("open_rear")) { v->az = 146; v->el = 17; v->dist = 1.75 * L; v->exposure = 1.25; return 7; }
    else if (IS("engine")) { v->az = 16; v->el = 47; v->dist = 2.5; v->fov = 34; v->at = vo_scale(q, gv(0, s->hood - .10, (zf + s->cowl) / 2 - .02)); v->exposure = 1.5; return 2; } else if (IS("trunk")) { v->az = 162; v->el = 30; v->dist = 2.9; v->fov = 34; v->at = vo_scale(q, gv(0, s->deck - .30, -zf + .45)); v->exposure = 1.6; return 4; }
    else if (IS("door")) { v->az = 122; v->el = 16; v->dist = 3.0; v->fov = 40; v->at = vo_scale(q, gv(s->W * .42, s->belt - .16, b.zs + .30)); v->exposure = 1.7; return 1; }
#undef IS
    return v->open;
}
static long vo_tris(const GeoScene *g) { long n = 0; for (int i = 0; i < g->nnode; i++) if (g->node[i].mesh >= 0) n += g->mesh[g->node[i].mesh]->nt; return n; }
static const char VH_HELP[] =
    "katana studio vehicle <folder> [JSON | @file]     a car or pickup modelled by the engine: model, distance copies, collision, pictures\n"
    "  {\"body\": \"wedge\", \"color\": \"black\", \"decal\": \"flames\"}\n"
    "  body sedan|hatch|sport|pickup|wedge   color, color2, wheel_color, caliper_color, trim_color, interior_color: name or #rrggbb\n"
    "  finish metallic|gloss|pearl|satin|matte   decal none|flames|stripes|two_tone, decal_colors, decal_length   doors 2|4   spokes 4..14\n"
    "  length width height (metres, 12% around the body's own)   tint 0..1   lights true|false   mass   seed   name\n"
    "  quality game|show   texture 512..8192   lods 0..4   pictures [front34, rear34, side, front, rear, top, lamp, cabin, driver, dash, seats, door, engine, trunk, open, open_rear, front34_r]   picture_size [w, h]   samples\n";
static int vh_main(int argc, char **argv) {
    if (argc < 1 || !strcmp(argv[0], "help") || argv[0][0] == '-') { fputs(VH_HELP, argc ? stdout : stderr); return argc ? 0 : 2; }
    const char *dir = argv[0], *txt = argc > 1 ? argv[1] : "{}"; char *own = NULL, er[200] = ""; size_t tn = strlen(txt); int rc = 1; StJ *j = NULL; VhAskd *q = xalloc(1, sizeof *q); const double t = tq_now();
    if (*txt == '@' && !(txt = own = stu_slurp(txt + 1, &tn))) { fprintf(stderr, "error: cannot read %s\n", argv[1] + 1); free(q); return 2; }
    j = sj_parse(txt, tn, er, sizeof er); if (!j || j->t != SJ_OBJ) { fprintf(stderr, "error: the request is not a JSON object: %s\nnext: katana studio vehicle %s '{\"body\": \"sedan\", \"color\": \"dark blue\"}'\n", er, dir); goto end; }
    if (!vh_request(j, q)) { fprintf(stderr, "error: %s\nnext: %s\n", q->err, q->next); goto end; }
    if (q->warn[0]) printf("ignored, not a parameter: %s\n", q->warn);
    { char f[1400]; snprintf(f, sizeof f, "%s/x", dir); mkdir_parents(f); }
    {
        VhWhole w = vo_whole(q, q->detail); VhMat M[VO_N]; vo_mats(&q->s, M); TqTex tb = {0}, tr = {0}; vh_screens(&q->s, &g_vh_screen); M[VM_PAINT].tex = vh_paint(w.m, &w.a, q->s.tex, &tb, &tr); vo_fit(&w, q); int uvbad = 0, ok = 1; char f[1400]; const char *nm = q->s.name;
        static const double D[4] = {.35, .20, .10, .06}; static const long T[4] = {60000, 24000, 9000, 3000};
        for (int l = 0; l <= q->lods && ok; l++) { VhWhole v = w; if (l) { v = vo_whole(q, fmin(q->detail, D[l - 1])); vo_fit(&v, q); } int ub = 0; GeoScene *g = vo_scene(&v, q, M, l, l ? T[l - 1] : 0, &tb, &tr, &ub); if (!l) { uvbad = ub; snprintf(f, sizeof f, "%s/%s.glb", dir, nm); } else snprintf(f, sizeof f, "%s/%s_lod%d.glb", dir, nm, l); ok = geo_glb_save(g, f); if (ok) { int nb = 0; for (int i = 0; i < g->nnode; i++) nb += g->node[i].mesh < 0; printf("%s: %ld triangles, %d bones\n", f, vo_tris(g), nb); } geo_scene_free(g); if (l) vo_free(&v); }
        if (ok) { GeoScene *g = vo_col(&w, q); snprintf(f, sizeof f, "%s/%s_col.glb", dir, nm); ok = geo_glb_save(g, f); if (ok) printf("%s: %d convex solids, %ld triangles\n", f, g->nmesh, vo_tris(g)); geo_scene_free(g); }
        if (!ok) fprintf(stderr, "error: %s\nnext: choose another folder\n", geo_err());
        else {
            printf("size %.2f x %.2f x %.2f m (length, width, height); uv: %s\n", q->s.L * q->k[2], q->s.W * q->k[0], q->s.H * q->k[1], w.uv_left || uvbad ? "some pieces overlap" : "no overlap"); if (w.uv_left || uvbad) printf("  paint: %d crossings left; %d parts without a map\n", w.uv_left, uvbad); fflush(stdout);
            const double L = q->s.L * q->k[2];
            for (int i = 0; i < q->nv && ok; i++) { const char *n = q->view[i]; VhView v; const int op = vo_view(&w, q, n, &v); HsSurf a = vo_open(&w, op); TqMesh o; vh_tq(&o, &a); hs_free(&a); snprintf(f, sizeof f, "%s/%s_%s.png", dir, nm, n); ok = vh_photo(&o, M, VO_N, &tb, &tr, &v, L, f); fflush(stdout); tq_mesh_free(&o); }
        }
        free(tb.px); free(tr.px); free(g_vh_screen.px); g_vh_screen.px = NULL; vo_free(&w); if (ok) { printf("studio vehicle: ok, %.0f s\n", tq_now() - t); rc = 0; }
    }
end:
    sj_free(j); free(own); free(q); return rc;
}
