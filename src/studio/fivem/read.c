/* ---------- studio/fivem/read.c: le .yft, .ydr, .ytd e .ybn de volta e confere ----------
 * Nao confia no que o gravador sabe: parte so do arquivo, segue cada ponteiro com limite e refaz as contas. Serve para arquivos daqui e de fora.
 * Tambem devolve a malha com texturas num .glb, para olhar o que o jogo vai ler. */
typedef struct { float (*p)[3], (*n)[3], (*uv)[2]; uint32_t *ix; uint32_t nv, ni; int wheel; char tex[64], over[64], sh[40], bump[64], spec[64]; } FiMesh;
typedef struct { FiMesh *m; int nm, cm; float wh[10][3]; int nwh; long tris[4], verts; int geos, shaders, bones, childs, polys; double mass; char need[256][64]; int nneed; float lo[3], hi[3]; int inside, skel, lights, tag[128]; float rl[32][3], rh[32][3]; } FiGot;      /* inside: peca de interior, a colisao fica fora dela; rl, rh: caixa do piso de cada sala */
static void fi_drop(FiGot *g) { for (int i = 0; i < g->nm; i++) { free(g->m[i].p); free(g->m[i].n); free(g->m[i].uv); free(g->m[i].ix); } free(g->m); memset(g, 0, sizeof *g); }
static float fi_f(const uint8_t *p) { return sg_f(p); }
static int fi_shader(FrIn *r, const uint8_t *s, char *tex, char *over, char *bump, char *spec, char *name, FiGot *g, const char *what, FvSay *say) {
    const int n = s[0x10], ps = (int)fi_u16(s + 0x14); const uint8_t *p = fi_at(r, fi_u64(s), (size_t)ps + 4 * (size_t)n); const uint32_t h = sg_u32(s + 8), hf = sg_u32(s + 0x18); tex[0] = over[0] = 0; snprintf(name, 40, "%08x", h);
    for (size_t i = 0; i < sizeof FV_SHADES / sizeof *FV_SHADES; i++) if (fr_hash(FV_SHADES[i].name) == h) { snprintf(name, 40, "%s", FV_SHADES[i].name); if (fh_file(&FV_SHADES[i]) == hf && FV_SHADES[i].bucket != s[0x11]) fv_say(say, 1, "%s: the shader %s is in the drawing order %d, expected %d", what, name, s[0x11], FV_SHADES[i].bucket); }
    if (!p) return 0;
    for (int i = 0; i < n; i++) {
        const uint32_t k = sg_u32(p + ps + 4 * i); if (p[16 * i]) { if (!fi_at(r, fi_u64(p + 16 * i + 8), 16 * (size_t)p[16 * i])) return 0; continue; } const uint64_t a = fi_u64(p + 16 * i + 8); if (!a) continue;
        const uint8_t *t = fi_at(r, a, 0x50); if (!t) return 0; char nm[64]; fi_name(r, fi_u64(t + 0x28), nm, sizeof nm); if (k == fr_hash("DiffuseSampler")) snprintf(tex, 64, "%s", nm); if (k == fr_hash("DiffuseSampler2")) snprintf(over, 64, "%s", nm); if (k == fr_hash("BumpSampler")) snprintf(bump, 64, "%s", nm); if (k == fr_hash("SpecSampler")) snprintf(spec, 64, "%s", nm);
        int seen = 0; for (int j = 0; j < g->nneed; j++) seen |= !strcmp(g->need[j], nm); if (!seen && nm[0] && g->nneed < 256) snprintf(g->need[g->nneed++], 64, "%s", nm);
    }
    return 1;
}
/* uma malha desenhavel; sh = grupo de materiais (o da raiz vale para os filhos). keep: guarda a malha do nivel fi_level */
static int fi_level = 0;
static void fi_draw(FrIn *r, uint64_t a, uint64_t sg, int nbone, int wheel, int keep, FiGot *g, const char *what, FvSay *s) {
    const uint8_t *d = fi_at(r, a, 0xA8); if (!d) return; if (!sg) sg = fi_u64(d + 0x10); const uint8_t *sp = sg ? fi_at(r, sg, 0x40) : NULL; const int ns = sp ? (int)fi_u16(sp + 0x18) : 0; const uint8_t *sl = sp ? fi_at(r, fi_u64(sp + 0x10), 8 * (size_t)ns) : NULL; if (!wheel) g->shaders = ns;
    float bb[6]; for (int k = 0; k < 3; k++) { bb[k] = fi_f(d + 0x30 + 4 * k); bb[3 + k] = fi_f(d + 0x40 + 4 * k); }
    if (wheel) { int off = 0; for (int k = 0; k < 3; k++) off |= bb[k] > 0 || bb[3 + k] < 0; if (off) for (int k = 0; k < 3; k++) { const float c = (bb[k] + bb[3 + k]) / 2; bb[k] -= c; bb[3 + k] -= c; } }      /* ha arquivos com a caixa da roda no lugar dela no carro e os pontos em volta do cubo */
    for (int L = 0; L < 4; L++) {
        const uint64_t la = fi_u64(d + 0x50 + 8 * L); if (!la) continue; const uint8_t *l = fi_at(r, la, 16); if (!l) continue; unsigned bk = 0; const int nm = (int)fi_u16(l + 8); const uint8_t *mp = fi_at(r, fi_u64(l), 8 * (size_t)nm);
        for (int i = 0; mp && i < nm; i++) {
            const uint8_t *m = fi_at(r, fi_u64(mp + 8 * i), 0x30); if (!m) continue; const int ng = (int)fi_u16(m + 0x10), skin = m[0x29]; const uint8_t *gp = fi_at(r, fi_u64(m + 8), 8 * (size_t)ng), *sm = fi_at(r, fi_u64(m + 0x20), 2 * (size_t)ng); if (!gp || !sm) continue;
            for (int j = 0; j < ng; j++) {
                const uint8_t *q = fi_at(r, fi_u64(gp + 8 * j), 0x98); if (!q) continue; const uint32_t ni = sg_u32(q + 0x58), nv = fi_u16(q + 0x60), st = fi_u16(q + 0x70); const uint8_t *vb = fi_at(r, fi_u64(q + 0x18), 0x40), *ib = fi_at(r, fi_u64(q + 0x38), 0x20); if (!vb || !ib) continue;
                const uint8_t *vd = fi_at(r, fi_u64(vb + 0x10), (size_t)nv * st), *id = fi_at(r, fi_u64(ib + 0x10), (size_t)ni * 2), *df = fi_at(r, fi_u64(vb + 0x30), 16); if (!vd || !id || !df) continue; g->geos++; g->tris[L] += ni / 3; g->verts += nv; const uint32_t fl = sg_u32(df); const int nb = (int)fi_u16(q + 0x72); const uint8_t *bi = nb ? fi_at(r, fi_u64(q + 0x68), 2 * (size_t)nb) : NULL;
                static const int SZ[16] = {12, 4, 4, 12, 4, 4, 8, 8, 8, 8, 8, 8, 8, 8, 16, 16}; int of[16], at = 0; for (int k = 0; k < 16; k++) { of[k] = at; if (fl >> k & 1) at += SZ[k]; } const int plain = sg_u32(df + 8) == 0x55996996u && sg_u32(df + 12) == 0x77555555u;
                if (plain && (at != (int)st || sg_u32(vb + 0x18) != nv || sg_u32(ib + 8) != ni || ni % 3)) { fv_say(s, 2, "%s: level %d, geometry %d: vertex size or counts do not agree", what, L, j); continue; }
                const int sx = (int)fi_u16(sm + 2 * j); if (sx >= ns) { fv_say(s, 2, "%s: level %d, geometry %d uses material %d of %d", what, L, j, sx, ns); continue; }
                long bi_bad = 0, ix_bad = 0, pos_bad = 0, nr_bad = 0; for (uint32_t k = 0; k < ni; k++) ix_bad += fi_u16(id + 2 * k) >= nv;
                if (plain) for (uint32_t v = 0; v < nv; v++) {
                    const uint8_t *e = vd + (size_t)v * st; for (int k = 0; k < 3; k++) { const float x = fi_f(e + 4 * k); if (sg_fbad(e + 4 * k) || x < bb[k] - .01f || x > bb[3 + k] + .01f) { pos_bad++; break; } if (!wheel) { g->lo[k] = fminf(g->lo[k], x); g->hi[k] = fmaxf(g->hi[k], x); } }
                    if (skin && fl & 6) { int w = 0; for (int k = 0; k < 4; k++) { w += e[of[1] + k]; if (e[of[1] + k] && (e[of[2] + k] >= nb || !bi || (int)fi_u16(bi + 2 * e[of[2] + k]) >= nbone)) bi_bad++; } bi_bad += w < 250; }
                    if (fl & 8) { float n[3]; for (int k = 0; k < 3; k++) n[k] = fi_f(e + of[3] + 4 * k); const float x = f3_dot(n, n); nr_bad += x < .8f || x > 1.25f; }
                }
                if (ix_bad) fv_say(s, 2, "%s: level %d, geometry %d: %ld indices past the last point", what, L, j, ix_bad); if (pos_bad) fv_say(s, 2, "%s: level %d, geometry %d: %ld points outside the box of the model", what, L, j, pos_bad);
                if (bi_bad) fv_say(s, 2, "%s: level %d, geometry %d: %ld points tied to no bone", what, L, j, bi_bad); if (nr_bad) fv_say(s, 1, "%s: level %d, geometry %d: %ld normals are not unit length", what, L, j, nr_bad);
                const uint8_t *sa = sl ? fi_at(r, fi_u64(sl + 8 * sx), 0x30) : NULL; char tex[64] = "", ov[64] = "", nm2[40] = "", bu[64] = "", sp[64] = ""; if (sa) { bk |= 1u << (sa[0x11] & 31); fi_shader(r, sa, tex, ov, bu, sp, nm2, g, what, s); }
                if (keep && L == fi_level && plain && !ix_bad) {
                    if (g->nm == g->cm) { g->cm = g->cm * 2 + 32; g->m = realloc(g->m, (size_t)g->cm * sizeof *g->m); if (!g->m) abort(); } FiMesh *o = &g->m[g->nm++]; memset(o, 0, sizeof *o); o->nv = nv; o->ni = ni; o->wheel = wheel; snprintf(o->tex, 64, "%s", tex); snprintf(o->over, 64, "%s", ov); snprintf(o->sh, 40, "%s", nm2); snprintf(o->bump, 64, "%s", bu); snprintf(o->spec, 64, "%s", sp);
                    o->p = calloc((size_t)nv + 1, 12); o->n = calloc((size_t)nv + 1, 12); o->uv = calloc((size_t)nv + 1, 8); o->ix = malloc(((size_t)ni + 1) * 4); if (!o->p || !o->n || !o->uv || !o->ix) abort(); for (uint32_t k = 0; k < ni; k++) o->ix[k] = fi_u16(id + 2 * k);
                    for (uint32_t v = 0; v < nv; v++) { const uint8_t *e = vd + (size_t)v * st; for (int k = 0; k < 3; k++) { o->p[v][k] = fi_f(e + 4 * k); if (fl & 8) o->n[v][k] = fi_f(e + of[3] + 4 * k); } if (fl & 64) for (int k = 0; k < 2; k++) o->uv[v][k] = fi_f(e + of[6] + 4 * k); }
                }
            }
        }
        if (bk & ~(unsigned)d[0x80 + 4 * L]) fv_say(s, 2, "%s: level %d does not list all of its drawing orders (has %02x, needs %02x): part of it, such as the glass, does not show", what, L, d[0x80 + 4 * L], bk);
    }
}
static int fi_bones(FrIn *r, uint64_t a, int vehicle, int *tags, FiGot *g, const char *what, FvSay *s) {
    const uint8_t *k = a ? fi_at(r, a, 0x70) : NULL; if (!k) { if (vehicle) fv_say(s, 2, "%s has no skeleton", what); return 0; } const int n = (int)fi_u16(k + 0x5E); const uint8_t *b = fi_at(r, fi_u64(k + 0x20), 0x50 * (size_t)n), *iv = fi_at(r, fi_u64(k + 0x28), 64 * (size_t)n); if (!b || !iv || n > 512) { fv_say(s, 2, "%s: the skeleton is damaged", what); return 0; }
    char (*nm)[64] = calloc((size_t)n + 1, 64); FvXf *w = calloc((size_t)n + 1, sizeof *w); if (!nm || !w) abort(); int odd = 0, inv = 0;
    for (int i = 0; i < n; i++) {
        const uint8_t *q = b + 0x50 * i; fi_name(r, fi_u64(q + 0x38), nm[i], 64); const int p = (int16_t)fi_u16(q + 0x32); tags[i] = (int)fi_u16(q + 0x44); if (p >= i) fv_say(s, 2, "%s: the bone %s comes before its parent", what, nm[i]);
        const int want = i ? fk_tag(nm[i]) : 0; if (want != tags[i] && odd++ < 3) fv_say(s, 1, "%s: the bone %s has the number %d; the game looks for %d", what, nm[i], tags[i], want); for (int j = 0; j < i; j++) if (tags[j] == tags[i]) fv_say(s, 2, "%s: the bones %s and %s have the same number", what, nm[j], nm[i]);
        float x[4], t[3]; for (int c = 0; c < 4; c++) x[c] = fi_f(q + 4 * c); for (int c = 0; c < 3; c++) t[c] = fi_f(q + 0x10 + 4 * c); FvXf l; const float X = x[0], Y = x[1], Z = x[2], W = x[3];
        l.r[0][0] = 1 - 2 * (Y * Y + Z * Z); l.r[0][1] = 2 * (X * Y + Z * W); l.r[0][2] = 2 * (X * Z - Y * W); l.r[1][0] = 2 * (X * Y - Z * W); l.r[1][1] = 1 - 2 * (X * X + Z * Z); l.r[1][2] = 2 * (Y * Z + X * W); l.r[2][0] = 2 * (X * Z + Y * W); l.r[2][1] = 2 * (Y * Z - X * W); l.r[2][2] = 1 - 2 * (X * X + Y * Y); memcpy(l.t, t, 12);
        if (p < 0 || p >= i) w[i] = l; else { fx_ap(&w[p], l.t, w[i].t); for (int c = 0; c < 3; c++) for (int d = 0; d < 3; d++) w[i].r[c][d] = l.r[c][0] * w[p].r[0][d] + l.r[c][1] * w[p].r[1][d] + l.r[c][2] * w[p].r[2][d]; }
        const uint8_t *m = iv + 64 * i; float e = 0; for (int d = 0; d < 3; d++) { float v = fi_f(m + 48 + 4 * d); for (int c = 0; c < 3; c++) v += w[i].t[c] * fi_f(m + 16 * c + 4 * d); e = fmaxf(e, fabsf(v)); } inv += e > .005f;
        if (!strncmp(nm[i], "wheel_", 6) && g->nwh < 10) { memcpy(g->wh[g->nwh++], w[i].t, 12); }
    }
    if (inv) fv_say(s, 2, "%s: %d bones whose rest position and inverse do not agree", what, inv);
    if (vehicle) for (size_t i = 0; i < sizeof FV_NEED / sizeof *FV_NEED; i++) { int has = 0; for (int j = 0; j < n; j++) has |= !strcmp(nm[j], FV_NEED[i]); if (!has) fv_say(s, 2, "%s: the bone %s is missing", what, FV_NEED[i]); }
    if (vehicle && n > 128) fv_say(s, 2, "%s: %d bones, more than 128", what, n);
    free(nm); free(w); g->bones = n; return n;
}
static void fi_bound(FrIn *r, uint64_t a, int depth, FiGot *g, const char *what, FvSay *s) {
    const uint8_t *b = a ? fi_at(r, a, 0x70) : NULL; if (!b || depth > 3) { fv_say(s, 2, "%s: the collision is damaged", what); return; } const int ty = b[0x10]; for (int k = 0; k < 3; k++) if (sg_fbad(b + 0x20 + 4 * k) || fi_f(b + 0x20 + 4 * k) < fi_f(b + 0x30 + 4 * k)) { fv_say(s, 2, "%s: a solid has a box turned inside out", what); break; }
    if (ty == 10) { const uint8_t *c = fi_at(r, a, 0xB0); if (!c) return; const int n = (int)fi_u16(c + 0xA0); const uint8_t *l = fi_at(r, fi_u64(c + 0x70), 8 * (size_t)n); if (!l || !fi_at(r, fi_u64(c + 0x78), 64 * (size_t)n)) return; g->childs += depth ? 0 : n; for (int i = 0; i < n; i++) if (fi_u64(l + 8 * i)) fi_bound(r, fi_u64(l + 8 * i), depth + 1, g, what, s); return; }
    if (ty != 4 && ty != 8) return;
    const uint8_t *q = fi_at(r, a, ty == 8 ? 0x150 : 0x130); if (!q) return; const uint32_t nv = sg_u32(q + 0xD0), np = sg_u32(q + 0xD4); if (nv > 32767 || np > 65535) { fv_say(s, 2, "%s: a solid with %u points and %u faces does not fit the format", what, nv, np); return; } const uint8_t *v = fi_at(r, fi_u64(q + 0xB0), 6 * (size_t)nv), *p = fi_at(r, fi_u64(q + 0x88), 16 * (size_t)np); if (!v || !p) return; long bad = 0;
    for (uint32_t i = 0; i < np; i++) if (!(p[16 * i] & 7)) for (int k = 0; k < 3; k++) { bad += (fi_u16(p + 16 * i + 4 + 2 * k) & 0x7FFF) >= nv; const unsigned nb = fi_u16(p + 16 * i + 10 + 2 * k); bad += nb != 0xFFFF && nb >= np; } if (bad) fv_say(s, 2, "%s: %ld faces of the collision point outside it", what, bad); g->polys += (int)np;
    const int nmt = q[0x120]; const uint8_t *mt = fi_at(r, fi_u64(q + 0xF0), 8 * (size_t)nmt), *mi = fi_at(r, fi_u64(q + 0x118), np); long lost = 0; if (!mt || !mi) return;
    for (uint32_t i = 0; i < np; i++) { if (mi[i] >= nmt) { lost++; continue; } const int rm = (int)(sg_u32(mt + 8 * mi[i]) >> 16 & 31); for (int k = 0; rm && k < 3 && !bad; k++) { const uint8_t *e = v + 6 * (fi_u16(p + 16 * i + 4 + 2 * k) & 0x7FFF); for (int a2 = 0; a2 < 3; a2++) { const float x = (float)(int16_t)fi_u16(e + 2 * a2) * fi_f(q + 0x90 + 4 * a2) + fi_f(q + 0xA0 + 4 * a2); g->rl[rm][a2] = fminf(g->rl[rm][a2], x); g->rh[rm][a2] = fmaxf(g->rh[rm][a2], x); } } }
    if (lost) fv_say(s, 2, "%s: %ld faces of the collision have no material", what, lost);
    if (ty == 8) { const uint8_t *t = fi_at(r, fi_u64(q + 0x130), 0x80); if (!t) return; const uint32_t nn = sg_u32(t + 8); const uint8_t *no = fi_at(r, fi_u64(t), 16 * (size_t)nn); uint32_t seen = 0; for (uint32_t i = 0; no && i < nn; i++) { const unsigned c = fi_u16(no + 16 * i + 14); seen += c; if (c && fi_u16(no + 16 * i + 12) + c > np) { fv_say(s, 2, "%s: the collision tree points outside the faces", what); break; } } if (seen != np) fv_say(s, 2, "%s: the collision tree reaches %u of %u faces", what, seen, np); }
}
static int pd_person(FrIn *r);
static void pd_read(FrIn *r, const char *what, int yft, int keep, FiGot *g, FvSay *s);      /* pessoa e roupa: ped.c */
/* confere um arquivo inteiro; g acumula. Devolve 1 se deu para abrir */
static int fi_check(const char *path, const char *what, int keep, FiGot *g, FvSay *s) {
    FrIn r; char er[200]; const char *e = strrchr(path, '.'); if (!fv_binary(path, what, s)) return 0; if (!fi_open(path, &r, er, sizeof er)) { fv_say(s, 2, "%s %s", what, er); return 0; }
    for (int k = 0; k < 3; k++) { g->lo[k] = 1e9f; g->hi[k] = -1e9f; } int tags[512];
    if (!strcmp(e, ".ybn")) { fi_bound(&r, FR_SYS, 0, g, what, s); fv_say(s, 0, "%s: %d solids, %d faces", what, g->childs, g->polys); }
    else if (!strcmp(e, ".ydr")) { fi_draw(&r, FR_SYS, 0, 0, 0, keep, g, what, s); const uint8_t *d = fi_at(&r, FR_SYS, 0xD0); if (d && fi_u64(d + 0xC8)) fi_bound(&r, fi_u64(d + 0xC8), 0, g, what, s); else if (!g->inside) fv_say(s, 1, "%s has no collision inside: the player walks through it", what);
        if (d) { g->skel = fi_u64(d + 0x18) && fi_at(&r, fi_u64(d + 0x18), 0x70); g->lights = (int)fi_u16(d + 0xB8); const uint8_t *li = g->lights ? fi_at(&r, fi_u64(d + 0xB0), 0xA8 * (size_t)g->lights) : NULL; for (int i = 0; li && i < g->lights; i++) if (sg_fbad(li + 0xA8 * i + 8) || !(fi_f(li + 0xA8 * i + 0x2C) > 0)) fv_say(s, 2, "%s: the light %d has no place or no reach", what, i); }
        fv_say(s, 0, "%s read back: %ld triangles, %d geometries, %d materials, collision of %d solids and %d faces", what, g->tris[0], g->geos, g->shaders, g->childs, g->polys); }
    else if (!strcmp(e, ".ydd") || (!strcmp(e, ".yft") && pd_person(&r))) pd_read(&r, what, e[2] == 'f', keep, g, s);
    else if (!strcmp(e, ".yft")) {
        const uint8_t *f = fi_at(&r, FR_SYS, 0x130); const uint64_t da = f ? fi_u64(f + 0x30) : 0; const uint8_t *d = da ? fi_at(&r, da, 0x150) : NULL; if (!d) fv_say(s, 2, "%s has no model", what);
        else {
            const int nb = fi_bones(&r, fi_u64(d + 0x18), 1, tags, g, what, s); fi_draw(&r, da, 0, nb, 0, keep, g, what, s); const uint8_t *lg = fi_u64(f + 0xF0) ? fi_at(&r, fi_u64(f + 0xF0), 0x30) : NULL, *p = lg && fi_u64(lg + 0x10) ? fi_at(&r, fi_u64(lg + 0x10), 0x130) : NULL;
            if (!p) fv_say(s, 2, "%s has no physics", what);
            else {
                const int nc = p[0x11E], ng = p[0x11A]; const uint8_t *cl = fi_at(&r, fi_u64(p + 0xD0), 8 * (size_t)nc), *gl = fi_at(&r, fi_u64(p + 0xC8), 8 * (size_t)ng); fi_bound(&r, fi_u64(p + 0xE8), 0, g, what, s); if (g->childs != nc) fv_say(s, 2, "%s: %d physical parts and %d solids", what, nc, g->childs); int wm = 0;
                for (int i = 0; cl && i < nc; i++) { const uint8_t *c = fi_at(&r, fi_u64(cl + 8 * i), 0x100); if (!c) continue; const int tg = (int)fi_u16(c + 0x12); int has = 0; for (int j = 0; j < nb; j++) has |= tags[j] == tg; if (!has) fv_say(s, 2, "%s: the physical part %d is tied to the bone number %d, which does not exist", what, i, tg); if (fi_u16(c + 0x10) >= (unsigned)ng) fv_say(s, 2, "%s: the physical part %d is in no group", what, i); g->mass += fi_f(c + 8); const uint8_t *cd = fi_u64(c + 0xA0) ? fi_at(&r, fi_u64(c + 0xA0), 0xA8) : NULL; if (cd && fi_u64(cd + 0x50)) { wm += tg == fv_tag("wheel_lf"); fi_draw(&r, fi_u64(c + 0xA0), fi_u64(d + 0x10), 0, 1, keep, g, what, s); } }
                for (int i = 0; gl && i < ng; i++) { const uint8_t *q = fi_at(&r, fi_u64(gl + 8 * i), 0xB0); if (q && ((q[0x4D] != 255 && q[0x4D] >= i) || q[0x4E] + q[0x4F] > nc)) fv_say(s, 2, "%s: the physical group %d has a wrong parent or parts", what, i); }
                if (!wm) fv_say(s, 2, "%s: no wheel mesh: the car would have invisible wheels", what);
                const uint8_t *ar = fi_u64(p + 0xD8) ? fi_at(&r, fi_u64(p + 0xD8), 0xE0) : NULL; if (ar && fabs(fi_f(ar + 0x40) - g->mass) > .01 * g->mass) fv_say(s, 1, "%s: the parts weigh %.0f kg and the body %.0f kg", what, g->mass, fi_f(ar + 0x40));
            }
            fv_say(s, 0, "%s read back: %ld triangles near (%ld, %ld, %ld far), %d geometries, %d materials, %d bones, %d solids with %d faces, %.0f kg", what, g->tris[0], g->tris[1], g->tris[2], g->tris[3], g->geos, g->shaders, g->bones, g->childs, g->polys, g->mass);
        }
    }
    if (r.bad) fv_say(s, 2, "%s: %d pointers lead outside the file", what, r.bad); if (r.cross) fv_say(s, 2, "%s: %d blocks are split between two pages", what, r.cross); if (r.np[0] + r.np[1] > 128) fv_say(s, 2, "%s: %d pages, more than 128", what, r.np[0] + r.np[1]);
    const int ok = !r.bad && !r.cross; fi_free(&r); return ok;
}
/* as texturas do dicionario, abertas (so os formatos daqui) ou so contadas */
static int fi_ytd(const char *path, const char *what, FvTexs *o, char (*names)[64], int cap, FvSay *s) {
    FrIn r; char er[200]; if (!fv_binary(path, what, s)) return -1; if (!fi_open(path, &r, er, sizeof er)) { fv_say(s, 2, "%s %s", what, er); return -1; }
    const uint8_t *d = fi_at(&r, FR_SYS, 0x40); const int n = d ? (int)fi_u16(d + 0x28) : 0; const uint8_t *h = n ? fi_at(&r, fi_u64(d + 0x20), 4 * (size_t)n) : NULL, *l = n ? fi_at(&r, fi_u64(d + 0x30), 8 * (size_t)n) : NULL; int k = 0; if (!h || !l) fv_say(s, 2, "%s holds no textures", what);
    for (int i = 0; h && l && i < n; i++) {
        const uint8_t *t = fi_at(&r, fi_u64(l + 8 * i), 0x90); if (!t) continue; char nm[64]; fi_name(&r, fi_u64(t + 0x28), nm, sizeof nm); const int w = (int)fi_u16(t + 0x50), H = (int)fi_u16(t + 0x52), lv = t[0x5D], st = (int)fi_u16(t + 0x56); const uint32_t f = sg_u32(t + 0x58);
        if (fr_hash(nm) != sg_u32(h + 4 * i)) fv_say(s, 2, "%s: the texture %s is filed under another name", what, nm); if (i && sg_u32(h + 4 * i) <= sg_u32(h + 4 * i - 4)) fv_say(s, 2, "%s: the names are out of order: the game will not find %s", what, nm);
        if (w < 4 || H < 4 || (w & (w - 1)) || (H & (H - 1)) || w > 8192 || H > 8192) fv_say(s, 2, "%s: the texture %s is %d x %d", what, nm, w, H);
        if (lv < 1 || lv > 14) { fv_say(s, 2, "%s: the texture %s says it has %d sizes", what, nm, lv); continue; }
        size_t need = 0; for (int q = 0; q < lv; q++) need += (size_t)st * (size_t)H >> 2 * q; const uint8_t *px = fi_at(&r, fi_u64(t + 0x70), need ? need : 1); if (px && fi_u64(t + 0x70) < FR_GFX) fv_say(s, 1, "%s: the pixels of %s are in main memory", what, nm);
        if (names && k < cap) snprintf(names[k++], 64, "%s", nm); if (o && px && need >= ft_size(w, H, f == FV_DXT5) && w <= 8192 && H <= 8192 && (f == FV_DXT1 || f == FV_DXT5)) { FvTex *x = ft_add(o, nm, w, H, 0); x->alpha = f == FV_DXT5; ft_unpack(px, need, f, w, H, x->px); }
    }
    fv_say(s, 0, "%s read back: %d textures", what, n); if (r.bad) fv_say(s, 2, "%s: %d pointers lead outside the file", what, r.bad); if (r.cross) fv_say(s, 2, "%s: %d blocks are split between two pages", what, r.cross); fi_free(&r); return k;
}
/* cada textura pedida esta no dicionario ou e do proprio jogo */
static void fi_needs(const FiGot *g, char (*names)[64], int n, const char *what, FvSay *s) {
    for (int i = 0; i < g->nneed; i++) { int has = !strncmp(g->need[i], "vehicle_generic", 15) || !strncmp(g->need[i], "plate", 5); for (int j = 0; j < n; j++) has |= !strcasecmp(names[j], g->need[i]); if (!has) fv_say(s, 1, "%s asks for the texture %s, which is not in the .ytd (fine only if it is one of the game)", what, g->need[i]); }
}
/* ---- de volta para .glb ---- */
static int fi_glb(const char *out, const FiGot *g, const FvTexs *t) {
    StB bin = {0}, j = {0}, v = {0}, a = {0}, me = {0}, no = {0}, mt = {0}, im = {0}, tx = {0}, sc = {0}; int nv = 0, na = 0, nn = 0, ni = 0; int *ti = malloc(((size_t)t->n + 1) * sizeof *ti); if (!ti) abort(); for (int i = 0; i < t->n; i++) ti[i] = -1;
#define FG_VIEW(P_, N_) do { sb_f(&v, "%s{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu}", nv++ ? "," : "", bin.n, (size_t)(N_)); sb_add(&bin, P_, N_); while (bin.n & 3) sb_add(&bin, "", 1); } while (0)
    for (int i = 0; i < g->nm; i++) {
        const FiMesh *m = &g->m[i]; float (*p)[3] = malloc(((size_t)m->nv + 1) * 12), (*n)[3] = malloc(((size_t)m->nv + 1) * 12), lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f}; if (!p || !n) abort();
        for (uint32_t k = 0; k < m->nv; k++) { p[k][0] = m->p[k][0]; p[k][1] = m->p[k][2]; p[k][2] = -m->p[k][1]; n[k][0] = m->n[k][0]; n[k][1] = m->n[k][2]; n[k][2] = -m->n[k][1]; for (int c = 0; c < 3; c++) { lo[c] = fminf(lo[c], p[k][c]); hi[c] = fmaxf(hi[c], p[k][c]); } }
        const int v0 = nv; FG_VIEW(p, 12 * (size_t)m->nv); FG_VIEW(n, 12 * (size_t)m->nv); FG_VIEW(m->uv, 8 * (size_t)m->nv); FG_VIEW(m->ix, 4 * (size_t)m->ni); free(p); free(n);
        sb_f(&a, "%s{\"bufferView\":%d,\"componentType\":5126,\"count\":%u,\"type\":\"VEC3\",\"min\":[%.6f,%.6f,%.6f],\"max\":[%.6f,%.6f,%.6f]},{\"bufferView\":%d,\"componentType\":5126,\"count\":%u,\"type\":\"VEC3\"},{\"bufferView\":%d,\"componentType\":5126,\"count\":%u,\"type\":\"VEC2\"},{\"bufferView\":%d,\"componentType\":5125,\"count\":%u,\"type\":\"SCALAR\"}", na ? "," : "", v0, m->nv, lo[0], lo[1], lo[2], hi[0], hi[1], hi[2], v0 + 1, m->nv, v0 + 2, m->nv, v0 + 3, m->ni);
        sb_f(&me, "%s{\"primitives\":[{\"attributes\":{\"POSITION\":%d,\"NORMAL\":%d,\"TEXCOORD_0\":%d},\"indices\":%d,\"material\":%d}]}", i ? "," : "", na, na + 1, na + 2, na + 3, i); na += 4;
        int k = m->over[0] ? ft_find(t, m->over) : -1; if (k >= 0 && t->t[k].w == 16) k = -1; if (k < 0) k = ft_find(t, m->tex); sb_f(&mt, "%s{\"name\":\"%s\",%s\"pbrMetallicRoughness\":{\"metallicFactor\":0", i ? "," : "", m->sh, strstr(m->sh, "glass") || strstr(m->sh, "alpha") ? "\"alphaMode\":\"BLEND\"," : !strcmp(m->sh, "ped_default") || strstr(m->sh, "cutout") ? "\"alphaMode\":\"MASK\"," : "");
        /* cor, brilho e relevo como o jogo os le: o material de la nao tem metal, e a rugosidade e o contrario da concentracao do brilho (verde) */
        int kk[3] = {k, ft_find(t, m->spec), ft_find(t, m->bump)}; if (kk[1] >= 0 && strncmp(m->sh, "ped", 3)) kk[1] = -1; if (kk[2] >= 0 && (t->t[kk[2]].w == 16 || strncmp(m->sh, "ped", 3))) kk[2] = -1;
        for (int c = 0; c < 3; c++) {
            const int z = kk[c]; if (z < 0) { if (c == 1) sb_s(&mt, ",\"roughnessFactor\":0.5"); if (c == 1) sb_s(&mt, "}"); continue; }
            if (ti[z] < 0) { const FvTex *x = &t->t[z]; const size_t N = (size_t)x->w * (size_t)x->h * 4; uint8_t *px = malloc(N); if (!px) abort(); memcpy(px, x->px, N); if (c == 1) for (size_t q = 0; q < N; q += 4) { px[q + 1] = (uint8_t)(255 - px[q + 1]); px[q] = 255; px[q + 2] = 0; px[q + 3] = 255; }
                char tp[4400]; size_t pn; snprintf(tp, sizeof tp, "%s.tex%d.png", out, (int)getpid()); if (rgba_png_write(tp, px, x->w, x->h)) { char *f = stu_slurp(tp, &pn); if (f) { sb_f(&im, "%s{\"name\":\"%s\",\"mimeType\":\"image/png\",\"bufferView\":%d}", ni ? "," : "", x->name, nv); sb_f(&tx, "%s{\"source\":%d}", ni ? "," : "", ni); FG_VIEW(f, pn); free(f); ti[z] = ni++; } remove(tp); } free(px); }
            if (c == 0 && ti[z] >= 0) sb_f(&mt, ",\"baseColorTexture\":{\"index\":%d}", ti[z]); if (c == 1) { if (ti[z] >= 0) sb_f(&mt, ",\"roughnessFactor\":1,\"metallicRoughnessTexture\":{\"index\":%d}", ti[z]); sb_s(&mt, "}"); } if (c == 2 && ti[z] >= 0) sb_f(&mt, ",\"normalTexture\":{\"index\":%d}", ti[z]);
        }
        sb_s(&mt, "}"); for (int w = 0; w < (m->wheel ? g->nwh : 1); w++) { const float *q = g->wh[w]; sb_f(&sc, "%s%d", nn ? "," : "", nn); sb_f(&no, "%s{\"mesh\":%d", nn++ ? "," : "", i); if (m->wheel) sb_f(&no, ",\"translation\":[%.6f,%.6f,%.6f]%s", q[0], q[2], -q[1], q[0] > 0 ? ",\"rotation\":[0,1,0,0]" : ""); sb_s(&no, "}"); }
    }
#undef FG_VIEW
    sb_f(&j, "{\"asset\":{\"version\":\"2.0\",\"generator\":\"katana\"},\"scene\":0,\"scenes\":[{\"nodes\":["); sb_s(&j, sc.p ? sc.p : ""); sb_s(&j, "]}],\"nodes\":["); sb_s(&j, no.p ? no.p : ""); sb_s(&j, "],\"meshes\":["); sb_s(&j, me.p ? me.p : ""); sb_s(&j, "],\"materials\":["); sb_s(&j, mt.p ? mt.p : ""); sb_s(&j, "],\"accessors\":["); sb_s(&j, a.p ? a.p : ""); sb_s(&j, "],\"bufferViews\":["); sb_s(&j, v.p ? v.p : "");
    if (ni) { sb_s(&j, "],\"images\":["); sb_s(&j, im.p); sb_s(&j, "],\"textures\":["); sb_s(&j, tx.p); } sb_f(&j, "],\"buffers\":[{\"byteLength\":%zu}]}", bin.n); while (j.n & 3) sb_s(&j, " ");
    StB o = {0}; const uint32_t h[5] = {0x46546C67, 2, (uint32_t)(28 + j.n + bin.n), (uint32_t)j.n, 0x4E4F534A}, h2[2] = {(uint32_t)bin.n, 0x004E4942}; sb_add(&o, h, 20); sb_add(&o, j.p, j.n); sb_add(&o, h2, 8); sb_add(&o, bin.p, bin.n); const int ok = stu_save(out, o.p, o.n);
    free(o.p); free(bin.p); free(j.p); free(v.p); free(a.p); free(me.p); free(no.p); free(mt.p); free(im.p); free(tx.p); free(sc.p); free(ti); return ok;
}
