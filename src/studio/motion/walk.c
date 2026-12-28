/* ---------- studio/motion/walk.c: katana studio walk: uma pessoa anda no cenario ----------
 * Capsula com degrau, rampa, deslizamento na parede e atrito da superficie (src/body/motion_character.c), solta em cada lugar de uma malha e empurrada
 * para os oito vizinhos: o que ela alcanca e o que uma pessoa alcanca no jogo. O cenario do modulo studio_world traz as formas de colisao; de um modelo
 * qualquer, a colisao sao os proprios triangulos. */
#define SW_TRIS 3000000
#define SW_NODES 200000
typedef struct { MoWorld w; MoV *pts; int npts, tris, shapes; MoV spawn; int has_spawn; double lo[3], hi[3]; } SwScene;
static int sw_surf(const char *name) {      /* nome de superficie ou de material para a tabela de atrito */
    static const char *const K[][2] = {{"wet", "wet_tile"}, {"ice", "ice"}, {"snow", "snow"}, {"mud", "mud"}, {"sand", "sand"}, {"gravel", "gravel"}, {"grass", "grass"}, {"foliage", "grass"}, {"soil", "dirt"}, {"dirt", "dirt"}, {"earth", "dirt"}, {"wood", "wood"}, {"plank", "wood"}, {"tile", "tile"}, {"ceramic", "tile"}, {"metal", "metal"}, {"steel", "metal"}, {"carpet", "carpet"}, {"fabric", "cloth"}, {"cloth", "cloth"}, {"asphalt", "asphalt"}, {"rubber", "rubber"}};
    for (size_t i = 0; name && i < sizeof K / sizeof *K; i++) if (strcasestr(name, K[i][0])) return mo_surf(K[i][1]);
    return mo_surf("concrete");
}
static void sw_grow(SwScene *s, MoV p) { for (int a = 0; a < 3; a++) { const double v = mo_axis(p, a); if (v < s->lo[a]) s->lo[a] = v; if (v > s->hi[a]) s->hi[a] = v; } }
static void sw_tri(SwScene *s, MoV a, MoV b, MoV c, int surf) { const MoV n = mo_cross(mo_sub(b, a), mo_sub(c, a)); if (!(mo_len2(n) > 1e-16)) return; mo_world_tri(&s->w, a, b, c, surf); s->tris++; sw_grow(s, a); sw_grow(s, b); sw_grow(s, c); }
/* uma forma de extras.world.colliders: [forma, cx,cy,cz, hx,hy,hz, qx,qy,qz,qw, superficie] */
static void sw_shape(SwScene *s, const SiJ *j, int a) {
    double v[10] = {0}; const char *shape = "", *surf = ""; int i = 0; for (int q = j->v[a].kid; q >= 0; q = j->v[q].next, i++) { if (i == 0 && j->v[q].t == 's') shape = j->v[q].s; else if (i < 11 && j->v[q].t == 'n') v[i - 1] = j->v[q].n; else if (j->v[q].t == 's') surf = j->v[q].s; }
    if (i < 11) return; const double x = v[3], y = v[4], z = v[5]; if (!(x > 0 && y > 0 && z > 0)) return; MoX at; at.p = mo_v(v[0], v[1], v[2]); at.q = mo_qnorm((MoQ){v[6], v[7], v[8], v[9]}); const int sf = sw_surf(surf); int n = 0; MoV *p = s->pts + s->npts;
    if (!strcmp(shape, "cylinder")) for (int k = 0; k < 24; k++) { const double t = 2 * MO_PI * (k / 2) / 12; p[n++] = mo_v(x * cos(t), k & 1 ? y : -y, z * sin(t)); }
    else if (!strcmp(shape, "blob")) for (int e = -2; e <= 2; e++) for (int k = 0; k < (e == 2 || e == -2 ? 1 : 8); k++) { const double la = e * MO_PI / 4, t = MO_PI * k / 4; p[n++] = mo_v(x * cos(la) * cos(t), y * sin(la), z * cos(la) * sin(t)); }
    else if (!strcmp(shape, "gable")) { for (int k = 0; k < 4; k++) p[n++] = mo_v(k & 1 ? x : -x, -y, k & 2 ? z : -z); p[n++] = mo_v(0, y, -z); p[n++] = mo_v(0, y, z); }
    else if (!strcmp(shape, "wedge")) { for (int k = 0; k < 4; k++) p[n++] = mo_v(k & 1 ? x : -x, -y, k & 2 ? z : -z); p[n++] = mo_v(-x, y, z); p[n++] = mo_v(x, y, z); }
    else if (!strcmp(shape, "quarter")) { for (int k = 0; k <= 6; k++) for (int e = -1; e <= 1; e += 2) { const double t = MO_PI / 2 * k / 6; p[n++] = mo_v(-x + 2 * x * cos(t), e * y, -z + 2 * z * sin(t)); } p[n++] = mo_v(-x, -y, -z); p[n++] = mo_v(-x, y, -z); }
    s->npts += n; mo_world_add(&s->w, n ? mo_hull(p, n) : mo_box(x, y, z), at, sf); s->shapes++;
    for (int k = 0; k < 8; k++) sw_grow(s, mo_xp(at, mo_v(k & 1 ? x : -x, k & 2 ? y : -y, k & 4 ? z : -z)));
}
/* cenario do modulo studio_world: formas exatas e as malhas marcadas "solid" (o terreno). 1 = era um deles; 0 = nao e; -1 = estragado */
static int sw_world(SwScene *s, const char *path) {
    size_t n; uint8_t *f = si_read(path, &n, (size_t)1 << 31); if (!f) return -1; int r = 0; SiJ j; memset(&j, 0, sizeof j); size_t jn = 0; const uint8_t *bin = NULL; size_t bn = 0;
    if (n < 20 || memcmp(f, "glTF", 4) || memcmp(f + 16, "JSON", 4)) goto done; jn = im_le32(f + 12); if (jn > n - 20) goto done; if (20 + jn + 8 <= n) { bn = im_le32(f + 20 + jn); bin = f + 28 + jn; if (bn > n - 28 - jn) goto done; }
    if (!si_jopen(&j, (const char *)f + 20, jn)) goto done;
    int *nodes, nn, *acc, na, *vw, nv, *mesh, nm, *mat, nt; nodes = si_jlist(&j, si_jget(&j, 0, "nodes"), &nn); acc = si_jlist(&j, si_jget(&j, 0, "accessors"), &na); vw = si_jlist(&j, si_jget(&j, 0, "bufferViews"), &nv); mesh = si_jlist(&j, si_jget(&j, 0, "meshes"), &nm); mat = si_jlist(&j, si_jget(&j, 0, "materials"), &nt);
    for (int i = 0; i < nn && !r; i++) {
        const int wo = si_jget(&j, si_jget(&j, nodes[i], "extras"), "world"), co = si_jget(&j, wo, "colliders"); if (co < 0) continue;
        r = 1; const int k = si_jlen(&j, co); s->pts = xalloc((size_t)k * 26 + 1, sizeof *s->pts); for (int q = j.v[co].kid; q >= 0; q = j.v[q].next) if (j.v[q].t == 'a') sw_shape(s, &j, q); float sp[3]; if (si_jarr(&j, wo, "spawn", sp, 3)) { s->spawn = mo_v(sp[0], sp[1], sp[2]); s->has_spawn = 1; }
    }
    for (int i = 0; r == 1 && i < nn; i++) if (si_jnum(&j, si_jget(&j, nodes[i], "extras"), "solid", 0) > 0) {
        const int me = si_jint(&j, nodes[i], "mesh", -1); if (me < 0 || me >= nm) continue; float t[3] = {0, 0, 0}; si_jarr(&j, nodes[i], "translation", t, 3);
        const int pr = si_jget(&j, mesh[me], "primitives"); if (pr >= 0) for (int q = j.v[pr].kid; q >= 0; q = j.v[q].next) {
            const int mi = si_jint(&j, q, "material", -1), ma = mi >= 0 && mi < nt ? mat[mi] : -1; if (ma >= 0 && !strcmp(si_jtxt(&j, ma, "alphaMode", ""), "BLEND")) continue;      /* camada pintada por cima do mesmo terreno */
            const int ac[2] = {si_jint(&j, si_jget(&j, q, "attributes"), "POSITION", -1), si_jint(&j, q, "indices", -1)}; const uint8_t *p[2]; size_t cnt[2], st[2]; int bad = 0, ct[2];
            for (int e = 0; e < 2 && !bad; e++) { if (e && ac[1] < 0) { p[1] = NULL; cnt[1] = cnt[0]; st[1] = 0; ct[1] = 0; break; } bad = 1; if (ac[e] < 0 || ac[e] >= na) break; const int v = si_jint(&j, acc[ac[e]], "bufferView", -1); if (v < 0 || v >= nv) break; ct[e] = si_jint(&j, acc[ac[e]], "componentType", 0); const size_t w = e ? (ct[e] == 5125 ? 4 : ct[e] == 5123 ? 2 : 0) : ct[e] == 5126 ? 12 : 0; const double o = si_jnum(&j, vw[v], "byteOffset", 0) + si_jnum(&j, acc[ac[e]], "byteOffset", 0), c = si_jnum(&j, acc[ac[e]], "count", 0); st[e] = (size_t)si_jint(&j, vw[v], "byteStride", (int)w); if (!w || !(o >= 0 && c >= 1 && c < 1e9) || st[e] < w || st[e] > 256 || o + (c - 1) * (double)st[e] + (double)w > (double)bn) break; p[e] = bin + (size_t)o; cnt[e] = (size_t)c; bad = 0; }
            if (bad) { r = -1; si_fail("make the scene again with StudioWorld", "the terrain in the file is damaged"); break; }
            const int sf = sw_surf(ma >= 0 ? si_jtxt(&j, si_jget(&j, ma, "extras"), "surface", si_jtxt(&j, ma, "name", "")) : "");
            for (size_t k = 0; k + 2 < cnt[1]; k += 3) { MoV v[3]; int ok = 1; for (int e = 0; e < 3; e++) { const uint8_t *x = p[1] ? p[1] + (k + e) * st[1] : NULL; const uint32_t id = !x ? (uint32_t)(k + e) : ct[1] == 5125 ? im_le32(x) : (uint32_t)(x[0] | x[1] << 8); if (id >= cnt[0]) { ok = 0; break; } float g[3]; memcpy(g, p[0] + id * st[0], 12); v[e] = mo_v(g[0] + t[0], g[1] + t[1], g[2] + t[2]); } if (ok) sw_tri(s, v[0], v[1], v[2], sf); }
        }
        if (r < 0) break;
    }
    free(nodes); free(acc); free(vw); free(mesh); free(mat);
done:
    si_jclose(&j); free(f); return r;
}
static int sw_open(SwScene *s, const char *path) {
    memset(s, 0, sizeof *s); mo_world_init(&s->w); for (int a = 0; a < 3; a++) { s->lo[a] = 1e30; s->hi[a] = -1e30; } const int r = sw_world(s, path); if (r < 0) return 0;
    if (!r) {
        static SiModel m; if (!si_load(path, &m)) return 0; if (m.nt > SW_TRIS) { si_fail("give a simpler collision mesh of the same place", "%d triangles is too much to walk on; the limit is %d", m.nt, SW_TRIS); si_free(&m); return 0; }
        for (int t = 0; t < m.nt; t++) { const int *v = m.T[t].v, k = m.T[t].mat; sw_tri(s, smm_v(si_f3(m.V[v[0]].p)), smm_v(si_f3(m.V[v[1]].p)), smm_v(si_f3(m.V[v[2]].p)), sw_surf(k >= 0 && k < m.nm ? m.M[k].name : "")); } si_free(&m);
    }
    return s->w.n ? 1 : si_fail("give a scene with walls and floor", "the file has nothing to collide with");
}
typedef struct { MoV p; int from; double d; int surf; } SwNode;
typedef struct { SwNode *v; int n, *hash; double g; int drops, blocked, full; } SwMap;
static int sw_find(const SwMap *m, MoV p, int *slot) {      /* o mesmo quadrado e o mesmo andar (0,6 m) */
    const int64_t ix = llround(p.x / m->g), iz = llround(p.z / m->g); uint32_t h = (uint32_t)((uint64_t)(ix * 73856093 ^ iz * 19349663) * 2654435761u >> 7) & 0x7ffff;
    for (;; h = (h + 1) & 0x7ffff) { const int k = m->hash[h]; if (k < 0) { *slot = (int)h; return -1; } const MoV q = m->v[k].p; if (llround(q.x / m->g) == ix && llround(q.z / m->g) == iz && fabs(q.y - p.y) < 0.6) return k; }
}
static int sw_push(SwMap *m, MoV p, int from, double d, int surf) { int s; if (m->n >= SW_NODES) { m->full = 1; return -1; } if (sw_find(m, p, &s) >= 0) return -1; m->hash[s] = m->n; m->v[m->n] = (SwNode){p, from, d, surf}; return m->n++; }
static int sw_vec(const char *t, MoV *v) { double a[3]; int n = 0; if (sscanf(t, "%lf,%lf,%lf%n", &a[0], &a[1], &a[2], &n) != 3 || t[n]) return 0; *v = mo_v(a[0], a[1], a[2]); return fabs(a[0]) < 1e5 && fabs(a[1]) < 1e5 && fabs(a[2]) < 1e5; }
static int sw_die(const char *e, const char *n) { printf("error: %s\n", e); if (n && *n) printf("next: %s\n", n); return 1; }
static int smm_walk_main(int argc, char **argv) {
    static const char USE[] = "usage: katana studio walk <scene.glb> [--from x,y,z] [--to x,y,z]... [--map map.png] [--radius 0.3] [--height 1.75] [--step 0.35] [--drop 1.0]";
    const char *file = NULL, *png = NULL; MoV from = {0, 0, 0}, to[32]; int nt = 0, hf = 0; double rad = 0.3, hei = 1.75, step = 0.35, drop = 1.0;
    for (int i = 0; i < argc; i++) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : ""; if (a[0] != '-') { if (file) return sw_die(USE, NULL); file = a; continue; } i++; int ok = 1;
        if (!strcmp(a, "--from")) ok = hf = sw_vec(v, &from); else if (!strcmp(a, "--to")) { if (nt == 32) return sw_die("more than 32 places in --to", "check them in two calls"); ok = sw_vec(v, &to[nt]); nt++; } else if (!strcmp(a, "--map")) { png = v; ok = v[0] != 0; }
        else { double *d = !strcmp(a, "--radius") ? &rad : !strcmp(a, "--height") ? &hei : !strcmp(a, "--step") ? &step : !strcmp(a, "--drop") ? &drop : NULL; if (!d) return sw_die(USE, NULL); char *e; *d = strtod(v, &e); ok = e != v && !*e; }
        if (!ok) { char t[200]; snprintf(t, sizeof t, "%s cannot be \"%.60s\"", a, v); return sw_die(t, "a place is x,y,z in metres, like 4,0,-2.5"); }
    }
    if (!file) { puts(USE); return 2; }
    if (!(rad >= 0.05 && rad <= 2 && hei >= 2 * rad && hei <= 6 && step >= 0 && step < hei / 2 && drop >= 0 && drop <= 50)) return sw_die("the body does not make sense", "use --radius 0.05 to 2, --height at least twice the radius and at most 6, --step under half the height, --drop 0 to 50");
    static SwScene s; if (!sw_open(&s, file)) { mo_world_free(&s.w); return sw_die(g_si_err, g_si_next); }
    MoChar c0; mo_char_init(&c0, from); c0.radius = rad; c0.height = hei; c0.step = step; c0.speed = 1.4;
    if (!hf) from = s.has_spawn ? s.spawn : mo_v((s.lo[0] + s.hi[0]) / 2, s.hi[1], (s.lo[2] + s.hi[2]) / 2);
    MoTrace tr; const MoShape cs = mo_char_shape(&c0); const double up = hf || s.has_spawn ? 0.5 : 0.1; int flat = 0;
    if (s.has_spawn && s.shapes && !s.tris && !mo_world_ray(&s.w, mo_add(s.spawn, mo_v(0, 0.5, 0)), mo_v(0, -3, 0), &tr)) {      /* um predio sozinho nao traz o chao em volta: fica num plano em y = 0 */
        const double e = 3; mo_world_quad(&s.w, mo_v(s.lo[0] - e, 0, s.lo[2] - e), mo_v(s.lo[0] - e, 0, s.hi[2] + e), mo_v(s.hi[0] + e, 0, s.hi[2] + e), mo_v(s.hi[0] + e, 0, s.lo[2] - e), 0); s.lo[0] -= e; s.lo[2] -= e; s.hi[0] += e; s.hi[2] += e; flat = 1;
    }
    if (!mo_world_sweep(&s.w, &cs, mo_char_x(&c0, mo_add(from, mo_v(0, up, 0))), mo_v(0, -(up + (hf || s.has_spawn ? 3 : s.hi[1] - s.lo[1] + 1)), 0), &tr) || tr.start) {
        char t[200]; snprintf(t, sizeof t, "a person does not fit at %.2f,%.2f,%.2f, or there is no floor under it", from.x, from.y, from.z); mo_world_free(&s.w); free(s.pts); return sw_die(t, "give --from with a free place on the floor");
    }
    from.y += up - tr.t * (up + (hf || s.has_spawn ? 3 : s.hi[1] - s.lo[1] + 1)) + c0.gap;
    const double g = si_max(0.35, si_max(rad * 1.2, sqrt(si_max(1, (s.hi[0] - s.lo[0]) * (s.hi[2] - s.lo[2])) / 90000))); SwMap m; memset(&m, 0, sizeof m); m.g = g; m.v = xalloc(SW_NODES, sizeof *m.v); m.hash = xalloc(0x80000, sizeof *m.hash); for (int i = 0; i < 0x80000; i++) m.hash[i] = -1;
    sw_push(&m, from, -1, 0, tr.id >= 0 ? s.w.b[tr.id].surf : 0);
    for (int h = 0; h < m.n; h++) for (int d = 0; d < 8; d++) {      /* cada passo e um andar de verdade, com parede, degrau e rampa */
        static const int D[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}}; const MoV a = m.v[h].p; const MoV b = mo_v((llround(a.x / g) + D[d][0]) * g, a.y, (llround(a.z / g) + D[d][1]) * g); if (b.x < s.lo[0] || b.x > s.hi[0] || b.z < s.lo[2] || b.z > s.hi[2]) continue;
        int sl; if (sw_find(&m, b, &sl) >= 0) continue; const MoV w = mo_v(b.x - a.x, 0, b.z - a.z); const double L = mo_len(w); if (L < 1e-6) continue;
        MoChar c = c0; c.pos = a; c.ground = 1; c.gid = -1; c.vel = mo_mul(w, c.speed / L); MoTrace t; const double dn = step + 0.1; if (mo_world_sweep(&s.w, &cs, mo_char_x(&c, mo_add(a, mo_v(0, 0.02, 0))), mo_v(0, -dn, 0), &t) && !t.start) { c.gid = t.id; c.gn = t.n; }
        {   /* atalho: caminho livre e piso no mesmo nivel nao precisam do passo a passo */
            MoTrace f, q; const MoV u = mo_add(a, mo_v(0, 0.02, 0)), v = mo_add(u, w);
            if (c.gid >= 0 && !mo_world_sweep(&s.w, &cs, mo_char_x(&c, u), w, &f) && mo_world_sweep(&s.w, &cs, mo_char_x(&c, v), mo_v(0, -0.06, 0), &q) && !q.start && q.n.y > 0.9) { MoV e = v; e.y -= q.t * 0.06 - c.gap; sw_push(&m, e, h, m.v[h].d + mo_len(mo_sub(e, a)), s.w.b[q.id].surf); continue; }
        }
        double left = L; const double y0 = a.y; for (int k = 0; k < 240 && left > 0.01; k++) { MoV r = mo_v(b.x - c.pos.x, 0, b.z - c.pos.z); left = mo_len(r); const double v = si_min(1, left / (c.speed / 60)); mo_char_move(&c, &s.w, mo_mul(r, v / si_max(left, 1e-9)), 0, 1 / 60.0); if (c.pos.y < y0 - drop - 0.5) break; if (k > 30 && left > L * 1.5) break; if (k > 60 && c.ground && mo_len(mo_v(c.vel.x, 0, c.vel.z)) < 0.05) break; }
        for (int k = 0; k < 90 && !c.ground && c.pos.y > y0 - drop - 0.5; k++) mo_char_move(&c, &s.w, mo_v(0, 0, 0), 0, 1 / 60.0);
        left = hypot(b.x - c.pos.x, b.z - c.pos.z); if (!c.ground || c.pos.y < y0 - drop) { m.drops++; continue; } if (left > 0.08) { m.blocked++; continue; }
        sw_push(&m, c.pos, h, m.v[h].d + mo_len(mo_sub(c.pos, a)), c.gid >= 0 ? s.w.b[c.gid].surf : 0);
    }
    if (flat) printf("the file has no ground around the building: a flat one was added at y = 0, only for this check\n");
    double lo = 1e30, hi = -1e30; int by[MO_NSURF] = {0}; for (int i = 0; i < m.n; i++) { lo = si_min(lo, m.v[i].p.y); hi = si_max(hi, m.v[i].p.y); by[m.v[i].surf]++; }
    printf("walked with a capsule %.2f m wide and %.2f m tall, steps up to %.2f m, on %d collision shapes and %d triangles\nstart %.2f,%.2f,%.2f; %.0f m2 of floor reached, heights from %.2f to %.2f m\n", 2 * rad, hei, step, s.shapes, s.tris, from.x, from.y, from.z, m.n * g * g, lo, hi);
    printf("floor:"); for (int i = 0; i < MO_NSURF; i++) if (by[i]) printf(" %s %.0f%%", g_mo_surf[i].name, 100.0 * by[i] / m.n); printf("\n"); if (m.drops) printf("%d edges with a fall of more than %.1f m\n", m.drops, drop); if (m.full) printf("the place is larger than this check covers; the part near the start was walked\n");
    int bad = 0; int hit[32]; for (int i = 0; i < nt; i++) {
        int b = -1; double bd = 1e30; for (int k = 0; k < m.n; k++) { const MoV q = m.v[k].p; const double d = hypot(q.x - to[i].x, q.z - to[i].z) + (fabs(q.y - to[i].y) < 1.2 ? 0 : 1e6); if (d < bd) { bd = d; b = k; } } hit[i] = b;
        if (bd <= g * 0.75 + rad) printf("%.2f,%.2f,%.2f: reached, %.1f m of walking\n", to[i].x, to[i].y, to[i].z, m.v[b].d + bd); else { bad++; hit[i] = -1; if (bd < 1e5) printf("%.2f,%.2f,%.2f: NOT reached; the nearest place on that floor is %.2f,%.2f,%.2f, %.1f m away\n", to[i].x, to[i].y, to[i].z, m.v[b].p.x, m.v[b].p.y, m.v[b].p.z, bd); else printf("%.2f,%.2f,%.2f: NOT reached; nothing at that height was reached\n", to[i].x, to[i].y, to[i].z); }
    }
    if (png) {      /* mapa visto de cima: claro = piso alcancado (mais alto, mais claro), linha = caminho */
        const double sx = s.hi[0] - s.lo[0], sz = s.hi[2] - s.lo[2], k = 900 / si_max(si_max(sx, sz), 1); SiPic o = si_pic((int)si_max(64, sx * k + 1), (int)si_max(64, sz * k + 1)); for (size_t i = 0; i < (size_t)o.w * o.h * 3; i++) o.px[i] = 38;
        float *top = xalloc((size_t)o.w * o.h, sizeof *top); for (size_t i = 0; i < (size_t)o.w * o.h; i++) top[i] = -1e30f;
        for (int i = 0; i < m.n; i++) { const MoV q = m.v[i].p; const double f = hi > lo ? (q.y - lo) / (hi - lo) : 0.4; const int x0 = (int)((q.x - s.lo[0] - g / 2) * k), x1 = (int)((q.x - s.lo[0] + g / 2) * k), y0 = (int)((q.z - s.lo[2] - g / 2) * k), y1 = (int)((q.z - s.lo[2] + g / 2) * k); for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) if (x >= 0 && y >= 0 && x < o.w && y < o.h && q.y >= top[(size_t)y * o.w + x]) { top[(size_t)y * o.w + x] = (float)q.y; uint8_t *p = o.px + 3 * ((size_t)y * o.w + x); p[0] = (uint8_t)(60 + 170 * f); p[1] = (uint8_t)(130 + 100 * f); p[2] = (uint8_t)(110 + 60 * f); } }
        for (int i = 0; i < nt; i++) for (int q = hit[i]; q >= 0 && m.v[q].from >= 0; q = m.v[q].from) { const MoV a = m.v[q].p, b = m.v[m.v[q].from].p; si_line(&o, (a.x - s.lo[0]) * k, (a.z - s.lo[2]) * k, (b.x - s.lo[0]) * k, (b.z - s.lo[2]) * k, 230, 60, 40); }
        if (si_png(png, o.px, o.w, o.h, 3)) printf("map: %s (seen from above, +X to the right, +Z down; light = reached, red = the way)\n", png); else { printf("error: could not write %s\n", png); bad = 1; } free(o.px); free(top);
    }
    free(m.v); free(m.hash); mo_world_free(&s.w); free(s.pts); return bad ? 1 : 0;
}
