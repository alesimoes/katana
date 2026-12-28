/* ---------- body/motion_glb.c: glTF 2.0 binario ----------
 * Um arquivo: esqueleto no formato de docs/body/rig.md, malha simples (um tronco arredondado por osso, peso 1) e as
 * animacoes, no lugar. A velocidade, a passada e os toques dos pes vao em extras de cada animacao. */
typedef struct { char *p; size_t n; int cap; } MoBuf;
static void mo_put(MoBuf *b, const void *d, size_t n) { b->p = mo_grow(b->p, &b->cap, (int)(b->n + n + 1), 1); if (n) memcpy(b->p + b->n, d, n); b->n += n; b->p[b->n] = 0; }
static void mo_f(MoBuf *b, double x) { const float f = (float)x; mo_put(b, &f, 4); }
static void mo_js(MoBuf *b, const char *fmt, ...) {
    char t[1024]; va_list ap; va_start(ap, fmt); const int n = vsnprintf(t, sizeof t, fmt, ap); va_end(ap);
    if (n > 0) mo_put(b, t, (size_t)(n < (int)sizeof t ? n : (int)sizeof t - 1));
}
typedef struct { MoBuf bin, views, acc; int nv, na; } MoGlb;
static size_t mo_view(MoGlb *g) { while (g->bin.n & 3) mo_put(&g->bin, "", 1); return g->bin.n; }
/* fecha a vista comecada em off e cria o acessor; extra: min e max, quando exigidos */
static int mo_acc(MoGlb *g, size_t off, int target, int comp, int count, const char *type, const char *extra) {
    mo_js(&g->views, "%s{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu", g->nv ? "," : "", off, g->bin.n - off);
    if (target) mo_js(&g->views, ",\"target\":%d", target);
    mo_js(&g->views, "}");
    mo_js(&g->acc, "%s{\"bufferView\":%d,\"componentType\":%d,\"count\":%d,\"type\":\"%s\"%s}", g->na ? "," : "", g->nv++, comp, count, type, extra ? extra : "");
    return g->na++;
}
typedef struct { MoBuf pos, nor, jnt, wgt, idx; int nv, ni; float lo[3], hi[3]; } MoMesh;
static int mo_vert(MoMesh *m, MoV p, MoV n, int bone) {
    const float f[3] = {(float)p.x, (float)p.y, (float)p.z}, w[4] = {1, 0, 0, 0}; const uint16_t j[4] = {(uint16_t)bone, 0, 0, 0};
    for (int i = 0; i < 3; i++) { if (!m->nv || f[i] < m->lo[i]) m->lo[i] = f[i]; if (!m->nv || f[i] > m->hi[i]) m->hi[i] = f[i]; }
    n = mo_norm(n); mo_put(&m->pos, f, 12); mo_f(&m->nor, n.x); mo_f(&m->nor, n.y); mo_f(&m->nor, n.z); mo_put(&m->jnt, j, 8); mo_put(&m->wgt, w, 16);
    return m->nv++;
}
static void mo_tri_ix(MoMesh *m, int a, int b, int c) { const uint16_t t[3] = {(uint16_t)a, (uint16_t)b, (uint16_t)c}; mo_put(&m->idx, t, 6); m->ni += 3; }
/* tronco de elipse com pontas arredondadas: 4 aneis e 2 polos, 8 * lados triangulos */
static void mo_limb(MoMesh *m, const MoBone *b, int bone, int sides) {
    MoV ax = mo_sub(b->tail, b->p); const double L = mo_len(ax); if (b->r0 <= 0 || L <= 0) return;
    ax = mo_mul(ax, 1 / L);
    const int flat = b->chord > 0, wing = fabs(ax.x) > 0.7;
    MoV u = flat ? (wing ? mo_v(0, 0, 1) : mo_v(1, 0, 0)) : mo_perp(ax); u = mo_norm(mo_mad(u, ax, -mo_dot(u, ax)));
    const MoV v = mo_cross(ax, u), sh = wing && flat ? mo_mul(u, -0.38 * b->chord) : mo_v(0, 0, 0);      /* a corda vai para tras do osso */
    const double z[4] = {-0.55 * b->r0, 0, L, L + 0.55 * b->r1}, r[4] = {0.6 * b->r0, b->r0, b->r1, 0.6 * b->r1}, sl[4] = {-1.0, -0.25, 0.25, 1.0}; int ring[4];
    for (int k = 0; k < 4; k++) {
        const double a = flat ? 0.5 * b->chord * (k == 0 || k == 3 ? 0.8 : k == 2 && b->r1 < 0.4 * b->r0 ? 0.6 : 1) : r[k], c = r[k];
        for (int i = 0; i < sides; i++) {
            const double t = 2 * MO_PI * i / sides, cu = cos(t), su = sin(t);
            const MoV n = mo_mad(mo_norm(mo_add(mo_mul(u, cu / a), mo_mul(v, su / c))), ax, sl[k]);
            const int id = mo_vert(m, mo_add(mo_add(mo_mad(b->p, ax, z[k]), sh), mo_add(mo_mul(u, a * cu), mo_mul(v, c * su))), n, bone);
            if (!i) ring[k] = id;
        }
    }
    for (int k = 0; k < 3; k++) for (int i = 0; i < sides; i++) {
        const int a = ring[k] + i, c = ring[k] + (i + 1) % sides, d = ring[k + 1] + i, e = ring[k + 1] + (i + 1) % sides;
        mo_tri_ix(m, a, c, e); mo_tri_ix(m, a, e, d);
    }
    const int p0 = mo_vert(m, mo_add(mo_mad(b->p, ax, -0.8 * b->r0), sh), mo_neg(ax), bone), p1 = mo_vert(m, mo_add(mo_mad(b->p, ax, L + 0.8 * b->r1), sh), ax, bone);
    for (int i = 0; i < sides; i++) { mo_tri_ix(m, p0, ring[0] + (i + 1) % sides, ring[0] + i); mo_tri_ix(m, p1, ring[3] + i, ring[3] + (i + 1) % sides); }
}
static double mo_linear(double c) { return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4); }
/* rgb: cor em sRGB, 0 a 1; devolve triangulos, 0 = nao gravou */
static int mo_glb_write(const char *path, const MoSkel *s, const MoClip *c, int nc, const double rgb[3], int sides) {
    MoMesh m; memset(&m, 0, sizeof m); MoGlb g; memset(&g, 0, sizeof g); MoBuf j; memset(&j, 0, sizeof j); char ex[256];
    for (int i = 0; i < s->n; i++) mo_limb(&m, &s->b[i], i, sides);
    if (!m.nv || m.nv > 65535) return 0;
    size_t o = mo_view(&g); mo_put(&g.bin, m.pos.p, m.pos.n);
    snprintf(ex, sizeof ex, ",\"min\":[%.9g,%.9g,%.9g],\"max\":[%.9g,%.9g,%.9g]", m.lo[0], m.lo[1], m.lo[2], m.hi[0], m.hi[1], m.hi[2]);
    mo_acc(&g, o, 34962, 5126, m.nv, "VEC3", ex);
    o = mo_view(&g); mo_put(&g.bin, m.nor.p, m.nor.n); mo_acc(&g, o, 34962, 5126, m.nv, "VEC3", NULL);
    o = mo_view(&g); mo_put(&g.bin, m.jnt.p, m.jnt.n); mo_acc(&g, o, 34962, 5123, m.nv, "VEC4", NULL);
    o = mo_view(&g); mo_put(&g.bin, m.wgt.p, m.wgt.n); mo_acc(&g, o, 34962, 5126, m.nv, "VEC4", NULL);
    o = mo_view(&g); mo_put(&g.bin, m.idx.p, m.idx.n); mo_acc(&g, o, 34963, 5123, m.ni, "SCALAR", NULL);
    o = mo_view(&g);                                          /* inversas do repouso, por colunas: R^T e -R^T p */
    for (int i = 0; i < s->n; i++) {
        const MoQ r = mo_qconj(s->b[i].rest); const MoV col[4] = {mo_rot(r, mo_v(1, 0, 0)), mo_rot(r, mo_v(0, 1, 0)), mo_rot(r, mo_v(0, 0, 1)), mo_neg(mo_rot(r, s->b[i].p))};
        for (int k = 0; k < 4; k++) { mo_f(&g.bin, col[k].x); mo_f(&g.bin, col[k].y); mo_f(&g.bin, col[k].z); mo_f(&g.bin, k == 3); }
    }
    mo_acc(&g, o, 0, 5126, s->n, "MAT4", NULL);
    const double H = m.hi[1], rad = 0.17 * H;
    mo_js(&j, "{\"asset\":{\"version\":\"2.0\",\"generator\":\"katana body\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"name\":\"%s\",\"children\":[1,2],\"extras\":{\"collision\":", g_mo_cre[s->cre].name);
    if (s->nl == 4) mo_js(&j, "{\"shape\":\"box\",\"size\":[%.4g,%.4g,%.4g],\"mass\":%.4g}}}", m.hi[0] - m.lo[0], H, m.hi[2] - m.lo[2], s->mass);
    else mo_js(&j, "{\"shape\":\"capsule\",\"size\":[%.4g,%.4g,%.4g],\"mass\":%.4g}}}", 2 * rad, H, 2 * rad, s->mass);
    mo_js(&j, ",{\"name\":\"body\",\"mesh\":0,\"skin\":0}");      /* no 0: raiz da cena; 1: malha; 2 + i: osso i */
    MoPose rest; mo_pose_rest(s, &rest);
    for (int i = 0; i < s->n; i++) {
        const int a = s->b[i].parent; const MoV t = a < 0 ? s->b[i].p : mo_unrot(s->b[a].rest, mo_sub(s->b[i].p, s->b[a].p)); const MoQ q = mo_pose_local(s, &rest, i); int k = 0;
        mo_js(&j, ",{\"name\":\"%s\",\"translation\":[%.9g,%.9g,%.9g],\"rotation\":[%.9g,%.9g,%.9g,%.9g],\"extras\":{\"role\":\"%s\",\"radius_m\":%.4g}", s->b[i].name, t.x, t.y, t.z, q.x, q.y, q.z, q.w, s->b[i].role, (s->b[i].r0 + s->b[i].r1) / 2);
        for (int b = 0; b < s->n; b++) if (s->b[b].parent == i) mo_js(&j, "%s%d", k++ ? "," : ",\"children\":[", b + 2);
        mo_js(&j, k ? "]}" : "}");
    }
    mo_js(&j, "],\"materials\":[{\"name\":\"body\",\"pbrMetallicRoughness\":{\"baseColorFactor\":[%.5g,%.5g,%.5g,1],\"metallicFactor\":0,\"roughnessFactor\":0.8}}]", mo_linear(rgb[0]), mo_linear(rgb[1]), mo_linear(rgb[2]));
    mo_js(&j, ",\"meshes\":[{\"name\":\"body\",\"primitives\":[{\"attributes\":{\"POSITION\":0,\"NORMAL\":1,\"JOINTS_0\":2,\"WEIGHTS_0\":3},\"indices\":4,\"material\":0}]}],\"skins\":[{\"inverseBindMatrices\":5,\"skeleton\":2,\"joints\":[");
    for (int i = 0; i < s->n; i++) mo_js(&j, "%s%d", i ? "," : "", i + 2);
    mo_js(&j, "]}]");
    for (int a = 0; a < nc; a++) {
        o = mo_view(&g); for (int i = 0; i < c[a].n; i++) mo_f(&g.bin, c[a].T * i / (c[a].n - 1));
        snprintf(ex, sizeof ex, ",\"min\":[0],\"max\":[%.9g]", (float)c[a].T); const int ta = mo_acc(&g, o, 0, 5126, c[a].n, "SCALAR", ex), first = g.na;
        o = mo_view(&g); for (int i = 0; i < c[a].n; i++) { mo_f(&g.bin, c[a].f[i].pelp.x); mo_f(&g.bin, c[a].f[i].pelp.y); mo_f(&g.bin, c[a].f[i].pelp.z); }
        mo_acc(&g, o, 0, 5126, c[a].n, "VEC3", NULL);
        for (int b = 1; b < s->n; b++) {
            MoQ last = mo_qid; o = mo_view(&g);
            for (int i = 0; i < c[a].n; i++) {                /* sinal continuo: a interpolacao vai pelo caminho curto */
                MoQ q = mo_pose_local(s, &c[a].f[i], b); if (i && mo_qdot(q, last) < 0) { q.x = -q.x; q.y = -q.y; q.z = -q.z; q.w = -q.w; }
                last = q; mo_f(&g.bin, q.x); mo_f(&g.bin, q.y); mo_f(&g.bin, q.z); mo_f(&g.bin, q.w);
            }
            mo_acc(&g, o, 0, 5126, c[a].n, "VEC4", NULL);
        }
        mo_js(&j, "%s{\"name\":\"%s\",\"extras\":{\"loop\":%s,\"speed\":%.5g,\"stride\":%.5g,\"contacts\":[", a ? "," : ",\"animations\":[", c[a].name, c[a].loop ? "true" : "false", c[a].speed, c[a].stride);
        for (int i = 0; i < c[a].ncontact; i++) mo_js(&j, "%s{\"bone\":\"%s\",\"time\":%.5g}", i ? "," : "", s->b[s->leg[i].toe].name, c[a].contact[i] * c[a].T);
        mo_js(&j, "]},\"samplers\":[");
        for (int b = 0; b < s->n; b++) mo_js(&j, "%s{\"input\":%d,\"output\":%d}", b ? "," : "", ta, first + b);      /* 0: posicao do quadril; b: giro do osso b */
        mo_js(&j, "],\"channels\":[");
        for (int b = 0; b < s->n; b++) mo_js(&j, "%s{\"sampler\":%d,\"target\":{\"node\":%d,\"path\":\"%s\"}}", b ? "," : "", b, b ? b + 2 : s->pelvis + 2, b ? "rotation" : "translation");
        mo_js(&j, "]}");
    }
    if (nc) mo_js(&j, "]");
    mo_view(&g);
    mo_js(&j, ",\"accessors\":["); mo_put(&j, g.acc.p, g.acc.n); mo_js(&j, "],\"bufferViews\":["); mo_put(&j, g.views.p, g.views.n); mo_js(&j, "],\"buffers\":[{\"byteLength\":%zu}]}", g.bin.n);
    while (j.n & 3) mo_put(&j, " ", 1);
    int ok = 0; FILE *f = fopen(path, "wb");
    if (f) {
        const uint32_t h[5] = {0x46546C67u, 2, (uint32_t)(28 + j.n + g.bin.n), (uint32_t)j.n, 0x4E4F534Au}, b[2] = {(uint32_t)g.bin.n, 0x004E4942u};
        ok = fwrite(h, 4, 5, f) == 5 && fwrite(j.p, 1, j.n, f) == j.n && fwrite(b, 4, 2, f) == 2 && fwrite(g.bin.p, 1, g.bin.n, f) == g.bin.n;
        if (fclose(f)) ok = 0;
    }
    const int tris = m.ni / 3;
    free(m.pos.p); free(m.nor.p); free(m.jnt.p); free(m.wgt.p); free(m.idx.p); free(g.bin.p); free(g.views.p); free(g.acc.p); free(j.p);
    return ok ? tris : 0;
}
