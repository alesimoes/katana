/* ---------- studio/fivem/check.c: o modelo e os arquivos do jogo contra os limites ---------- */
#define FV_NODES 512
#define FV_MATS 256
typedef struct { char name[64]; int parent, mesh; double at[3], m[16]; } FvNode;
typedef struct {
    FvNode *n; int nn, bones, nimg, imgw, imgh; long tris, verts; double lo[3], hi[3];
    struct { char name[64]; long v, t; } mat[FV_MATS]; int nmat;
} FvModel;
typedef struct { StB out; int bad, warn; } FvSay;
__attribute__((format(printf, 3, 4))) static void fv_say(FvSay *s, int k, const char *f, ...) {      /* k: 0 = informa, 1 = aviso, 2 = defeito */
    static const char *const P[] = {"", "warning: ", "DEFECT: "}; char t[700]; va_list a; va_start(a, f); vsnprintf(t, sizeof t, f, a); va_end(a);
    sb_f(&s->out, "%s%s\n", P[k], t); s->warn += k == 1; s->bad += k == 2;
}
static const char *const FV_NEED[] = {"chassis", "wheel_lf", "wheel_rf", "wheel_lr", "wheel_rr"};      /* sem estes o jogo nao anda com o carro */
static const char *const FV_WANT[] = {"door_dside_f", "door_pside_f", "bonnet", "boot", "windscreen", "headlight_l", "headlight_r", "taillight_l", "taillight_r", "seat_dside_f", "seat_pside_f", "steeringwheel", "engine", "petroltank"};
/* os nomes que o jogo procura num veiculo; `*` = qualquer fim */
static const char *const FV_KNOWN[] = {"chassis*", "bodyshell", "wheel_*", "wheelmesh_*", "hub_*", "suspension_*", "transmission_*", "door_*", "window_*", "windscreen*", "handle_*", "doorlight_*", "bonnet", "boot", "bumper_*", "headlight_*", "taillight_*",
    "indicator_*", "brakelight_*", "reversinglight_*", "extralight_*", "seat_*", "steeringwheel", "steering", "engine", "petroltank*", "petrolcap", "platelight", "interiorlight", "overheat*", "exhaust*", "misc_*", "extra_*", "wing_*", "neon_*", "siren*", "spoiler", "struts", "attach_*", "numberplate", "rollcage", "mod_*", "dashglow"};
static int fv_known(const char *s) {
    for (size_t i = 0; i < sizeof FV_KNOWN / sizeof *FV_KNOWN; i++) { const size_t n = strlen(FV_KNOWN[i]); if (FV_KNOWN[i][n - 1] == '*' ? !strncmp(s, FV_KNOWN[i], n - 1) : !strcmp(s, FV_KNOWN[i])) return 1; }
    return 0;
}
static const FvNode *fv_node(const FvModel *m, const char *name) { for (int i = 0; i < m->nn; i++) if (!strcmp(m->n[i].name, name)) return &m->n[i]; return NULL; }
static void fv_free(FvModel *m) { free(m->n); m->n = NULL; }
static uint32_t fv_be(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static void fv_mul(const double *a, const double *b, double *o) { for (int c = 0; c < 4; c++) for (int r = 0; r < 4; r++) { double s = 0; for (int k = 0; k < 4; k++) s += a[4 * k + r] * b[4 * c + k]; o[4 * c + r] = s; } }
/* le nomes, hierarquia, contagens por material e tamanho das imagens; a conferencia fina do arquivo e de studio/glb.c */
static int fv_load(const char *path, FvModel *m, FvSay *s) {
    memset(m, 0, sizeof *m); size_t n; char *f = stu_slurp(path, &n); if (!f) { fv_say(s, 2, "%.300s cannot be read", path); return 0; }
    const uint8_t *b = (const uint8_t *)f; if (n < 28 || memcmp(b, "glTF", 4) || sg_u32(b + 4) != 2) { free(f); fv_say(s, 2, "%.300s is not a GLB (glTF 2.0) file", path); return 0; }
    const size_t jn = sg_u32(b + 12); char er[200] = ""; StJ *r = jn <= n - 20 ? sj_parse(f + 20, jn, er, sizeof er) : NULL; if (!r) { free(f); fv_say(s, 2, "%.300s: %s", path, er[0] ? er : "the file is cut"); return 0; }
    const uint8_t *bin = 28 + jn <= n ? b + 28 + jn : NULL; const size_t nbin = bin ? n - 28 - jn : 0;
    const StJ *no = sj_get(r, "nodes"), *me = sj_get(r, "meshes"), *ac = sj_get(r, "accessors"), *mt = sj_get(r, "materials"), *vw = sj_get(r, "bufferViews");
    m->nn = (int)sj_len(no); if (m->nn > FV_NODES) { fv_say(s, 2, "%d nodes: a vehicle has at most a few dozen; join the parts that do not move", m->nn); m->nn = FV_NODES; }
    m->n = calloc((size_t)m->nn + 1, sizeof *m->n); if (!m->n) abort(); for (int i = 0; i < 3; i++) { m->lo[i] = 1e9; m->hi[i] = -1e9; }
    int i = 0; for (const StJ *k = no ? no->kid : NULL; k && i < m->nn; k = k->next, i++) { snprintf(m->n[i].name, sizeof m->n[i].name, "%s", sj_s(k, "name", "")); m->n[i].parent = -1; m->n[i].mesh = (int)sj_d(k, "mesh", -1); }
    i = 0; for (const StJ *k = no ? no->kid : NULL; k && i < m->nn; k = k->next, i++) { const StJ *c = sj_get(k, "children"); for (const StJ *q = c ? c->kid : NULL; q; q = q->next) if (q->n >= 0 && q->n < m->nn && (int)q->n != i) m->n[(int)q->n].parent = i; }
    m->nmat = (int)sj_len(mt); if (m->nmat > FV_MATS) m->nmat = FV_MATS;
    i = 0; for (const StJ *k = mt ? mt->kid : NULL; k && i < m->nmat; k = k->next, i++) snprintf(m->mat[i].name, sizeof m->mat[i].name, "%s", sj_s(k, "name", ""));
    i = 0; for (const StJ *k = no ? no->kid : NULL; k && i < m->nn; k = k->next, i++) {
        sg_m4(k, m->n[i].m); int p = m->n[i].parent, left = FV_NODES; while (p >= 0 && left--) { double o[16], q[16]; sg_m4(sj_at(no, p), q); fv_mul(q, m->n[i].m, o); memcpy(m->n[i].m, o, sizeof o); p = m->n[p].parent; }
        for (int a = 0; a < 3; a++) m->n[i].at[a] = m->n[i].m[12 + a];
        if (m->n[i].mesh < 0) { m->bones++; continue; }
        const StJ *pr = sj_get(sj_at(me, m->n[i].mesh), "primitives");
        for (const StJ *q = pr ? pr->kid : NULL; q; q = q->next) {
            const StJ *pa = sj_at(ac, (long)sj_d(sj_get(q, "attributes"), "POSITION", -1)), *ia = sj_at(ac, (long)sj_d(q, "indices", -1)); const long v = (long)sj_d(pa, "count", 0), t = (ia ? (long)sj_d(ia, "count", 0) : v) / 3; const int mi = (int)sj_d(q, "material", -1);
            m->verts += v; m->tris += t; if (mi >= 0 && mi < m->nmat) { m->mat[mi].v += v; m->mat[mi].t += t; }
            const StJ *lo = sj_get(pa, "min"), *hi = sj_get(pa, "max"); if (sj_len(lo) != 3 || sj_len(hi) != 3) continue;
            for (int c = 0; c < 8; c++) { const double p3[3] = {sj_at(c & 1 ? hi : lo, 0)->n, sj_at(c & 2 ? hi : lo, 1)->n, sj_at(c & 4 ? hi : lo, 2)->n}; for (int a = 0; a < 3; a++) { const double w = m->n[i].m[a] * p3[0] + m->n[i].m[4 + a] * p3[1] + m->n[i].m[8 + a] * p3[2] + m->n[i].m[12 + a]; if (w < m->lo[a]) m->lo[a] = w; if (w > m->hi[a]) m->hi[a] = w; } }
        }
    }
    const StJ *im = sj_get(r, "images"); for (const StJ *k = im ? im->kid : NULL; k; k = k->next) {
        const StJ *v = sj_at(vw, (long)sj_d(k, "bufferView", -1)); const double off = sj_d(v, "byteOffset", 0), len = sj_d(v, "byteLength", 0); m->nimg++;
        if (!v || off < 0 || len < 24 || off + len > (double)nbin || memcmp(bin + (size_t)off, "\x89PNG", 4)) continue;
        const int w = (int)fv_be(bin + (size_t)off + 16), h = (int)fv_be(bin + (size_t)off + 20); if ((long)w * h > (long)m->imgw * m->imgh) { m->imgw = w; m->imgh = h; }
        if (w < 1 || h < 1 || (w & (w - 1)) || (h & (h - 1))) fv_say(s, 1, "texture %.60s is %d x %d: the game needs sides that are powers of two, so it is resized", sj_s(k, "name", "?"), w, h);
        else if (w > 4096 || h > 4096) fv_say(s, 1, "texture %.60s is %d x %d: it is reduced to at most 4096", sj_s(k, "name", "?"), w, h);
    }
    sj_free(r); free(f); return 1;
}
/* os numeros "hard" sao do formato (indice de 16 bits, tabela de matrizes); os outros sao conselho para nao travar o streaming de quem joga */
static void fv_vehicle(const FvModel *m, const char *what, int hi, FvSay *s) {
    fv_say(s, 0, "%s: %ld triangles, %ld vertices, %d bones, %d materials, %d textures (largest %d x %d), %.2f x %.2f x %.2f m (width, height, length)", what, m->tris, m->verts, m->bones, m->nmat, m->nimg, m->imgw, m->imgh, m->hi[0] - m->lo[0], m->hi[1] - m->lo[1], m->hi[2] - m->lo[2]);
    for (int i = 0; i < m->nmat; i++) if (m->mat[i].v > 65535) fv_say(s, 1, "%s: material %s has %ld vertices; one geometry of the game holds 65535 (16-bit index), so it is cut in pieces", what, m->mat[i].name, m->mat[i].v);
    if (hi && m->tris > 250000) fv_say(s, 1, "%s: %ld triangles is heavy for a car on a server (advice: up to 250000 near, 80000 for the main file)", what, m->tris);
    if (!hi && m->tris > 80000) fv_say(s, 1, "%s: %ld triangles in the main file (advice: up to 80000); give a lighter one with _lod1", what, m->tris);
    if (m->bones > 128) fv_say(s, 2, "%s: %d bones, more than the 128 a vehicle can use", what, m->bones);
    for (size_t i = 0; i < sizeof FV_NEED / sizeof *FV_NEED; i++) if (!fv_node(m, FV_NEED[i])) fv_say(s, 2, "%s: the node %s is missing; the game does not work without it", what, FV_NEED[i]);
    StB w = {0}; for (size_t i = 0; i < sizeof FV_WANT / sizeof *FV_WANT; i++) if (!fv_node(m, FV_WANT[i])) sb_f(&w, " %s", FV_WANT[i]);
    if (w.n) fv_say(s, 1, "%s: without these nodes the matching function is dead in the game:%s", what, w.p);
    free(w.p); int odd = 0; for (int i = 0; i < m->nn; i++) if (m->n[i].mesh < 0 && !fv_known(m->n[i].name) && odd++ < 4) fv_say(s, 1, "%s: the game does not know the node %s; what hangs on it will not move", what, m->n[i].name);
    const FvNode *lf = fv_node(m, "wheel_lf"), *rf = fv_node(m, "wheel_rf"), *lr = fv_node(m, "wheel_lr"), *rr = fv_node(m, "wheel_rr");
    if (lf && rf && lr && rr) {      /* glTF: X direita, Y cima, frente em -Z */
        if (lf->at[2] > lr->at[2]) fv_say(s, 2, "%s: the car points backwards: the front must look at -Z in the GLB (+Y in Blender)", what);
        if (lf->at[0] > rf->at[0]) fv_say(s, 2, "%s: left and right are swapped: wheel_lf must have X below zero", what);
        if (fabs(lf->at[0] + rf->at[0]) > .02 || fabs(lr->at[0] + rr->at[0]) > .02) fv_say(s, 1, "%s: the wheels are not symmetric around X = 0", what);
        fv_say(s, 0, "%s: wheelbase %.3f m, track %.3f m, wheel center at %.3f m", what, fabs(lf->at[2] - lr->at[2]), fabs(rf->at[0] - lf->at[0]), lf->at[1]);
    }
    if (m->hi[2] - m->lo[2] > 20 || m->hi[2] - m->lo[2] < .8) fv_say(s, 2, "%s: %.2f m long: the model must be in metres", what, m->hi[2] - m->lo[2]);
}
/* cabecalho RSC7: versao do tipo e memoria que o arquivo ocupa depois de aberto */
static long fv_rsc(uint32_t f) { const uint32_t p = (f >> 27 & 1) + (f >> 26 & 1) * 2 + (f >> 25 & 1) * 4 + (f >> 24 & 1) * 8 + (f >> 17 & 0x7F) * 16 + (f >> 11 & 0x3F) * 32 + (f >> 7 & 0xF) * 64 + (f >> 5 & 3) * 128 + (f >> 4 & 1) * 256; return (long)(0x200u << (f & 15)) * (long)p; }
static int fv_binary(const char *path, const char *what, FvSay *s) {      /* 1 = existe e e do jogo */
    static const struct { const char *ext; int v, g9; } V[] = {{".yft", 162, 171}, {".ytd", 13, 5}, {".ydr", 165, 159}, {".ydd", 165, 159}, {".ybn", 43, 43}, {".ytyp", 2, 2}, {".ymap", 2, 2}, {".ymt", 2, 2}};
    FILE *f = fopen(path, "rb"); if (!f) return 0; uint8_t h[16]; const size_t n = fread(h, 1, 16, f); fclose(f);
    if (n < 16 || memcmp(h, "RSC7", 4)) { fv_say(s, 2, "%s is not a game file (no RSC7 header): %s", what, n > 5 && !memcmp(h, "<?xml", 5) ? "it is still XML and must be converted" : "it is something else with that name"); return 0; }
    const char *e = strrchr(path, '.'); const uint32_t ver = sg_u32(h + 4); const long sys = fv_rsc(sg_u32(h + 8)), gfx = fv_rsc(sg_u32(h + 12)); int known = 0;
    for (size_t i = 0; e && i < sizeof V / sizeof *V; i++) if (!strcmp(e, V[i].ext)) { known = 1; if ((int)ver != V[i].v) fv_say(s, 2, "%s has version %u; FiveM uses %d%s", what, ver, V[i].v, (int)ver == V[i].g9 ? " (this one was exported for the Enhanced edition: export for Legacy, gen8)" : ""); }
    if (!known) return 0;
    fv_say(s, 0, "%s: %.1f MB of main memory, %.1f MB of video memory", what, sys / 1048576.0, gfx / 1048576.0);
    if (sys > 16l << 20 || gfx > 16l << 20) fv_say(s, sys > 48l << 20 || gfx > 48l << 20 ? 2 : 1, "%s: above 16 MB the FiveM server complains of an oversized asset and players see it load late: smaller textures or lighter model", what);
    return 1;
}
