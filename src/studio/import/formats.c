/* ---------- studio/import/formats.c: OBJ com MTL, FBX binario e a porta unica si_load ----------
 * FBX: so a malha, os materiais, as texturas e as transformacoes dos nos (versoes 7.x binarias). Esqueleto e animacao de FBX nao sao lidos. */
static int si_img_file(SiModel *m, const char *dir, const char *rel) {      /* textura ao lado do modelo; -1 se nao ha */
    char p[1800]; const char *b = rel; while (*b == ' ' || *b == '\t') b++; for (const char *s = b; *s; s++) if (*s == '\\' || *s == '/') b = s + 1;
    for (int i = 0; i < m->ni; i++) if (!strcmp(m->I[i].name, b)) return i;
    static const char *D[] = {"", "textures/", "texture/", "Textures/", "tex/", "../textures/"}; for (int i = 0; i < 6; i++) { snprintf(p, sizeof p, "%s/%s%s", dir, D[i], b); if (si_isfile(p)) { size_t n; uint8_t *f = si_read(p, &n, (size_t)256 << 20); if (f) return si_iadd(m, f, n, b); } }
    si_note(m, "texture %s was not found beside the model", b); return -1;
}
static void si_mtl(SiModel *m, const char *dir, const char *rel) {
    char p[1800]; snprintf(p, sizeof p, "%s/%s", dir, rel); if (strstr(rel, "..") || rel[0] == '/' || !si_isfile(p)) { si_note(m, "material file %s was not found", rel); return; } size_t n; char *f = (char *)si_read(p, &n, (size_t)64 << 20), *sv = NULL; if (!f) return; SiMat *c = NULL;
    for (char *l = strtok_r(f, "\r\n", &sv); l; l = strtok_r(NULL, "\r\n", &sv)) {
        while (*l == ' ' || *l == '\t') l++; float a, b, d; char *e = l; while (*e && *e != ' ' && *e != '\t') e++; char *v = *e ? e + 1 : e; *e = 0; while (*v == ' ' || *v == '\t') v++;
        if (!strcmp(l, "newmtl")) { SiMat x = si_mat0(v); x.rough = 0.7f; const int q = si_madd(m, x); c = m->M + q; continue; } if (!c) continue; const char *file = v; for (;;) { if (*file == '-') { while (*file && *file != ' ') file++; while (*file == ' ' || *file == '-' || *file == '.' || isdigit((unsigned char)*file)) file++; } else break; }
        if (!strcmp(l, "Kd") && sscanf(v, "%f %f %f", &a, &b, &d) == 3) { c->base[0] = a; c->base[1] = b; c->base[2] = d; } else if (!strcmp(l, "d")) c->base[3] = (float)atof(v); else if (!strcmp(l, "Tr")) c->base[3] = 1 - (float)atof(v); else if (!strcmp(l, "Ns")) c->rough = (float)si_clamp(sqrt(2 / (2 + atof(v))), 0.05, 1); else if (!strcmp(l, "Pr")) c->rough = (float)atof(v); else if (!strcmp(l, "Pm")) c->metal = (float)atof(v);
        else if (!strcmp(l, "map_Kd")) { c->tb = si_img_file(m, dir, file); if (c->tb >= 0) c->base[0] = c->base[1] = c->base[2] = 1; } else if (!strcmp(l, "norm") || !strcmp(l, "map_Bump") || !strcmp(l, "bump")) c->tn = si_img_file(m, dir, file);
        if (c->base[3] < 0.99f) c->alpha = 2;
    }
    free(f);
}
static int si_obj_read(const uint8_t *f, size_t n, const char *dir, SiModel *m) {
    float *P = NULL, *N = NULL, *U = NULL, *C = NULL; int np = 0, nn = 0, nu = 0, cp = 0, cn = 0, cu = 0, mat = -1, obj = -1, bad = 0; char *t = (char *)f, *end = t + n; m->has_n = m->has_uv = 1;
#define SI_GROW(a, k, c, w) if ((k) == (c)) { (c) = (c) ? (c) * 2 : 4096; (a) = realloc((a), (size_t)(c) * (w) * 4); if (!(a)) die("out of memory"); }
    while (t < end) {
        char *l = t; while (t < end && *t != '\n') t++; if (t < end) *t++ = 0; char *cr = strchr(l, '\r'); if (cr) *cr = 0; while (*l == ' ' || *l == '\t') l++;
        if (l[0] == 'v' && (l[1] == ' ' || l[1] == '\t')) { if (np == cp) { SI_GROW(P, np, cp, 3) C = realloc(C, (size_t)cp * 12); } float *p = P + 3 * np, *c = C + 3 * np; p[0] = p[1] = p[2] = 0; c[0] = c[1] = c[2] = -1; const int k = sscanf(l + 2, "%f %f %f %f %f %f", p, p + 1, p + 2, c, c + 1, c + 2); if (k == 6) m->has_c = 1; else c[0] = -1; np++; }
        else if (l[0] == 'v' && l[1] == 'n') { SI_GROW(N, nn, cn, 3) float *p = N + 3 * nn++; p[0] = p[1] = p[2] = 0; sscanf(l + 2, "%f %f %f", p, p + 1, p + 2); } else if (l[0] == 'v' && l[1] == 't') { SI_GROW(U, nu, cu, 2) float *p = U + 2 * nu++; p[0] = p[1] = 0; sscanf(l + 2, "%f %f", p, p + 1); }
        else if ((l[0] == 'o' || l[0] == 'g') && l[1] == ' ') obj = si_oadd(m, l + 2);
        else if (!strncmp(l, "mtllib ", 7)) si_mtl(m, dir, l + 7); else if (!strncmp(l, "usemtl ", 7)) { mat = -1; for (int i = 0; i < m->nm; i++) if (!strncmp(m->M[i].name, l + 7, 63)) mat = i; if (mat < 0) { SiMat x = si_mat0(l + 7); x.rough = 0.7f; mat = si_madd(m, x); } }
        else if (l[0] == 'f' && l[1] == ' ') {
            int first = -1, prev = -1; char *s = l + 1; if (obj < 0) obj = si_oadd(m, "model"); if (mat < 0) { SiMat x = si_mat0("default"); x.rough = 0.7f; mat = si_madd(m, x); }
            for (;;) { while (*s == ' ' || *s == '\t') s++; if (!*s) break; long a = strtol(s, &s, 10), b = 0, c = 0; if (*s == '/') { s++; if (*s != '/') b = strtol(s, &s, 10); if (*s == '/') { s++; c = strtol(s, &s, 10); } } while (*s && *s != ' ' && *s != '\t') s++;
                a = a < 0 ? np + a : a - 1; b = b < 0 ? nu + b : b - 1; c = c < 0 ? nn + c : c - 1; if (a < 0 || a >= np) { bad++; first = -1; break; } SiVx x = si_vx0(); memcpy(x.p, P + 3 * a, 12); if (C[3 * a] >= 0) for (int k = 0; k < 3; k++) x.c[k] = (uint16_t)(si_clamp(C[3 * a + k], 0, 1) * 65535 + 0.5); if (b >= 0 && b < nu) { x.t[0] = U[2 * b]; x.t[1] = 1 - U[2 * b + 1]; } else m->has_uv = 0; if (c >= 0 && c < nn) memcpy(x.n, N + 3 * c, 12); else m->has_n = 0;
                const int v = si_vadd(m, &x); if (first < 0) first = v; else if (prev != first) si_tadd(m, first, prev, v, mat, obj); prev = v; }
        }
    }
#undef SI_GROW
    free(P); free(N); free(U); free(C); if (bad) si_note(m, "%d faces pointed to vertices that do not exist and were dropped", bad); return m->nt ? 1 : si_fail("check the file", "the OBJ has no faces");
}

/* ---- FBX binario: registros aninhados com propriedades ---- */
typedef struct { const uint8_t *f; size_t n; int wide; } SiF;
typedef struct { size_t kids, end, props; int np; char name[40]; } SiFn;
static uint64_t si_fu(const SiF *x, size_t o) { return x->wide ? cy_r64le(x->f + o) : im_le32(x->f + o); }
static int si_fnode(const SiF *x, size_t o, size_t lim, SiFn *r) {
    const size_t h = x->wide ? 25 : 13; if (lim > x->n || o + h > lim) return 0; const uint64_t e = si_fu(x, o), np = si_fu(x, o + (x->wide ? 8 : 4)), pl = si_fu(x, o + (x->wide ? 16 : 8)); const unsigned nl = x->f[o + h - 1]; if (!e || e <= o || e > lim || pl > e || o + h + nl + pl > e) return 0;
    snprintf(r->name, sizeof r->name, "%.*s", (int)(nl < 39 ? nl : 39), (const char *)x->f + o + h); r->props = o + h + nl; r->np = np > 1000 ? 1000 : (int)np; r->kids = r->props + pl; r->end = e; return 1;
}
static int si_ffind(const SiF *x, const SiFn *p, const char *name, SiFn *r) { for (size_t o = p ? p->kids : 27; si_fnode(x, o, p ? p->end : x->n, r); o = r->end) if (!strcmp(r->name, name)) return 1; return 0; }
/* propriedade k: numero em *d, texto em s, vetor de numeros em *arr (alocado) */
static int si_fprop(const SiF *x, const SiFn *r, int k, double *d, char *s, size_t sn, double **arr, int *an) {
    size_t o = r->props; for (int i = 0; i < r->np && o < r->kids; i++) {
        const char t = (char)x->f[o++]; const size_t left = r->kids - o; const int sz = t == 'C' ? 1 : t == 'Y' ? 2 : t == 'I' || t == 'F' ? 4 : t == 'D' || t == 'L' ? 8 : 0;
        if (sz) { if (left < (size_t)sz) return 0; if (i == k) { if (d) { float f; double q; int64_t l = 0; if (t == 'F') { memcpy(&f, x->f + o, 4); *d = f; } else if (t == 'D') { memcpy(&q, x->f + o, 8); *d = q; } else if (t == 'L') { memcpy(&l, x->f + o, 8); *d = (double)l; } else if (t == 'I') *d = (int32_t)im_le32(x->f + o); else if (t == 'Y') *d = (int16_t)im_le16(x->f + o); else *d = x->f[o]; } return 1; } o += (size_t)sz; continue; }
        if (left < 4) return 0; const uint32_t n = im_le32(x->f + o);
        if (t == 'S' || t == 'R') { if (n > left - 4) return 0; if (i == k) { if (s) snprintf(s, sn, "%.*s", (int)(n < sn ? n : sn - 1), (const char *)x->f + o + 4); if (d) *d = (double)n; return 1; } o += 4 + n; continue; }
        if (!strchr("fdlib", t) || left < 12) return 0; const uint32_t enc = im_le32(x->f + o + 4), cl = im_le32(x->f + o + 8); if (cl > left - 12) return 0; const int e = t == 'f' || t == 'i' ? 4 : t == 'b' ? 1 : 8;
        if (i == k) { if (!arr || n > 60000000) return 0; const uint8_t *p = x->f + o + 12; uint8_t *z = NULL; size_t zn = cl; if (enc) { z = inflate_dyn(p, cl, 1, (size_t)n * (size_t)e, 0, &zn); p = z; } if (!p || zn < (size_t)n * (size_t)e) { free(z); return 0; } double *v = xalloc((size_t)n + 1, 8); for (uint32_t q = 0; q < n; q++) { const uint8_t *w = p + (size_t)q * e; if (t == 'f') { float a; memcpy(&a, w, 4); v[q] = si_fin(a) ? a : 0; } else if (t == 'd') { memcpy(&v[q], w, 8); if (!si_fin((float)v[q])) v[q] = 0; } else if (t == 'l') { int64_t a; memcpy(&a, w, 8); v[q] = (double)a; } else if (t == 'i') v[q] = (int32_t)im_le32(w); else v[q] = *w; } free(z); *arr = v; *an = (int)n; return 1; }
        o += 12 + cl;
    }
    return 0;
}
static double *si_farr(const SiF *x, const SiFn *p, const char *name, int *n) { SiFn r; double *a = NULL; *n = 0; return si_ffind(x, p, name, &r) && si_fprop(x, &r, 0, NULL, NULL, 0, &a, n) ? a : NULL; }
static int si_fp70(const SiF *x, const SiFn *p, const char *key, double *v, int nv) {      /* Properties70: P: nome, tipo, rotulo, flags, valores */
    SiFn ps, r; char s[64]; if (!si_ffind(x, p, "Properties70", &ps)) return 0; for (size_t o = ps.kids; si_fnode(x, o, ps.end, &r); o = r.end) if (si_fprop(x, &r, 0, NULL, s, sizeof s, NULL, NULL) && !strcmp(s, key)) { for (int i = 0; i < nv; i++) if (!si_fprop(x, &r, 4 + i, &v[i], NULL, 0, NULL, NULL)) return 0; return 1; } return 0;
}
typedef struct { int64_t id; char kind, name[64]; SiFn n; int64_t par; } SiFo;
typedef struct { int64_t a, b; char p[32]; } SiFc;
static SiM si_euler(const double *e) { const SiQ q = si_qmul(si_qaxis(si_v(0, 0, 1), e[2] * SI_PI / 180), si_qmul(si_qaxis(si_v(0, 1, 0), e[1] * SI_PI / 180), si_qaxis(si_v(1, 0, 0), e[0] * SI_PI / 180))); const float t[3] = {0}, s[3] = {1, 1, 1}, f[4] = {(float)q.x, (float)q.y, (float)q.z, (float)q.w}; return si_trs(t, f, s); }
static SiM si_ftr(const double *t) { SiM r = si_mid(); r.m[12] = t[0]; r.m[13] = t[1]; r.m[14] = t[2]; return r; }
static SiM si_fscale(const double *s) { SiM r = si_mid(); r.m[0] = s[0]; r.m[5] = s[1]; r.m[10] = s[2]; return r; }
static SiM si_flocal(const SiF *x, const SiFn *n, int geo) {
    double T[3] = {0}, R[3] = {0}, S[3] = {1, 1, 1}, a[3] = {0}, b[3] = {0}, c[3] = {0}, d[3] = {0}, e[3] = {0}, f[3] = {0}; if (geo) { si_fp70(x, n, "GeometricTranslation", T, 3); si_fp70(x, n, "GeometricRotation", R, 3); si_fp70(x, n, "GeometricScaling", S, 3); return si_mm(si_ftr(T), si_mm(si_euler(R), si_fscale(S))); }
    si_fp70(x, n, "Lcl Translation", T, 3); si_fp70(x, n, "Lcl Rotation", R, 3); si_fp70(x, n, "Lcl Scaling", S, 3); si_fp70(x, n, "RotationOffset", a, 3); si_fp70(x, n, "RotationPivot", b, 3); si_fp70(x, n, "PreRotation", c, 3); si_fp70(x, n, "PostRotation", d, 3); si_fp70(x, n, "ScalingOffset", e, 3); si_fp70(x, n, "ScalingPivot", f, 3);
    return si_mm(si_ftr(T), si_mm(si_ftr(a), si_mm(si_ftr(b), si_mm(si_euler(c), si_mm(si_euler(R), si_mm(si_minv(si_euler(d)), si_mm(si_minv(si_ftr(b)), si_mm(si_ftr(e), si_mm(si_ftr(f), si_mm(si_fscale(S), si_minv(si_ftr(f))))))))))));
}
static int si_fidx(const char *map, const char *ref, const double *ix, int nix, int corner, int poly, int vert) { int i = !strcmp(map, "ByPolygonVertex") ? corner : !strncmp(map, "ByVert", 6) ? vert : !strcmp(map, "ByPolygon") ? poly : !strcmp(map, "AllSame") ? 0 : -1; if (i >= 0 && strcmp(ref, "Direct") && ix) i = i < nix ? (int)ix[i] : -1; return i; }
static int si_fbx_read(const uint8_t *f, size_t n, const char *dir, SiModel *m) {
    if (n < 27 || memcmp(f, "Kaydara FBX Binary  ", 20)) return si_fail("export it as FBX binary, or better as GLB", "this FBX is in the text form, which this reader does not open");
    SiF x = {f, n, im_le32(f + 23) >= 7500}; SiFn ob, cn, gs, r; if (!si_ffind(&x, NULL, "Objects", &ob)) return si_fail("export the model as GLB", "the FBX has no objects");
    if (si_ffind(&x, NULL, "GlobalSettings", &gs)) { double u = 1, up = 1; si_fp70(&x, &gs, "UnitScaleFactor", &u, 1); si_fp70(&x, &gs, "UpAxis", &up, 1); m->unit = u * 0.01; m->up = up == 2 ? 'z' : 'y'; }
    SiFo *O = NULL; SiFc *C = NULL; int no = 0, nc = 0, limb = 0; m->has_n = m->has_uv = 1;
    for (size_t o = ob.kids; si_fnode(&x, o, ob.end, &r); o = r.end) { const char k = !strcmp(r.name, "Geometry") ? 'g' : !strcmp(r.name, "Model") ? 'm' : !strcmp(r.name, "Material") ? 'a' : !strcmp(r.name, "Texture") ? 't' : !strcmp(r.name, "Video") ? 'v' : 0; double id; char s[64] = "", ty[24] = ""; if (!k || !si_fprop(&x, &r, 0, &id, NULL, 0, NULL, NULL)) continue; si_fprop(&x, &r, 1, NULL, s, sizeof s, NULL, NULL); si_fprop(&x, &r, 2, NULL, ty, sizeof ty, NULL, NULL); if (!strcmp(ty, "LimbNode")) limb = 1; if (k == 'g' && strcmp(ty, "Mesh")) continue; O = realloc(O, (size_t)(no + 1) * sizeof *O); SiFo *q = &O[no++]; q->id = (int64_t)id; q->kind = k; snprintf(q->name, sizeof q->name, "%s", s); q->n = r; q->par = -1; }
    if (si_ffind(&x, NULL, "Connections", &cn)) for (size_t o = cn.kids; si_fnode(&x, o, cn.end, &r); o = r.end) { double a, b; SiFc c; memset(&c, 0, sizeof c); if (!si_fprop(&x, &r, 1, &a, NULL, 0, NULL, NULL) || !si_fprop(&x, &r, 2, &b, NULL, 0, NULL, NULL)) continue; si_fprop(&x, &r, 3, NULL, c.p, sizeof c.p, NULL, NULL); c.a = (int64_t)a; c.b = (int64_t)b; C = realloc(C, (size_t)(nc + 1) * sizeof c); C[nc++] = c; }
#define SI_FID(i, k) ({ int z_ = -1; for (int e_ = 0; e_ < no; e_++) if (O[e_].id == (i) && O[e_].kind == (k)) { z_ = e_; break; } z_; })
    for (int c = 0; c < nc; c++) { const int a = SI_FID(C[c].a, 'm'); if (a >= 0 && SI_FID(C[c].b, 'm') >= 0) O[a].par = C[c].b; }
    int *mi = xalloc((size_t)no + 1, sizeof *mi);
    for (int i = 0; i < no; i++) if (O[i].kind == 'a') {
        SiMat a = si_mat0(O[i].name); a.rough = 0.7f; double d[3] = {0.8, 0.8, 0.8}, op = 1, sh = 0; si_fp70(&x, &O[i].n, "DiffuseColor", d, 3); if (si_fp70(&x, &O[i].n, "Opacity", &op, 1) && op < 0.99) { a.base[3] = (float)op; a.alpha = 2; } if (si_fp70(&x, &O[i].n, "ShininessExponent", &sh, 1) && sh > 0) a.rough = (float)si_clamp(sqrt(2 / (2 + sh)), 0.05, 1); for (int k = 0; k < 3; k++) a.base[k] = (float)d[k];
        for (int c = 0; c < nc; c++) if (C[c].b == O[i].id) { const int t = SI_FID(C[c].a, 't'); if (t < 0) continue; int im = -1; char fn[400] = "";
            for (int e = 0; e < nc && im < 0; e++) if (C[e].b == O[t].id) { const int v = SI_FID(C[e].a, 'v'); SiFn ct; double ln = 0; if (v >= 0 && si_ffind(&x, &O[v].n, "Content", &ct) && si_fprop(&x, &ct, 0, &ln, NULL, 0, NULL, NULL) && ln > 16) { for (int z = 0; z < m->ni; z++) if (!strcmp(m->I[z].name, O[v].name)) im = z; if (im < 0) { uint8_t *b = xalloc((size_t)ln + 1, 1); memcpy(b, x.f + ct.props + 5, (size_t)ln); im = si_iadd(m, b, (size_t)ln, O[v].name); } } }
            SiFn fr; if (im < 0 && (si_ffind(&x, &O[t].n, "RelativeFilename", &fr) || si_ffind(&x, &O[t].n, "FileName", &fr)) && si_fprop(&x, &fr, 0, NULL, fn, sizeof fn, NULL, NULL) && fn[0]) im = si_img_file(m, dir, fn);
            if (im < 0) continue; if (!strcmp(C[c].p, "NormalMap") || !strcmp(C[c].p, "Bump")) a.tn = im; else if (!strcmp(C[c].p, "DiffuseColor") || strstr(C[c].p, "aseColor") || strstr(C[c].p, "base_color")) { a.tb = im; a.base[0] = a.base[1] = a.base[2] = 1; } }
        mi[i] = si_madd(m, a);
    }
    int mat0 = -1; for (int i = 0; i < no; i++) if (O[i].kind == 'g') for (int c = 0; c < nc; c++) {
        const int md = C[c].a == O[i].id ? SI_FID(C[c].b, 'm') : -1; if (md < 0) continue; SiM G = si_mm(si_flocal(&x, &O[md].n, 0), si_flocal(&x, &O[md].n, 1)); int d = 0; for (int64_t p = O[md].par; p >= 0 && d < 200; d++) { const int q = SI_FID(p, 'm'); if (q < 0) break; G = si_mm(si_flocal(&x, &O[q].n, 0), G); p = O[q].par; }
        int slot[256], ns = 0; for (int e = 0; e < nc && ns < 256; e++) if (C[e].b == O[md].id) { const int a = SI_FID(C[e].a, 'a'); if (a >= 0) slot[ns++] = mi[a]; } if (!ns) { if (mat0 < 0) { SiMat q = si_mat0("default"); q.rough = 0.7f; mat0 = si_madd(m, q); } slot[ns++] = mat0; }
        int nv, ni, nn = 0, nni = 0, nu = 0, nui = 0, nm = 0; double *V = si_farr(&x, &O[i].n, "Vertices", &nv), *I = si_farr(&x, &O[i].n, "PolygonVertexIndex", &ni), *N = NULL, *Ni = NULL, *U = NULL, *Ui = NULL, *M = NULL; SiFn l, z; char mp[4][32] = {"", "", "", ""}, rf[2][32] = {"Direct", "Direct"};
        if (si_ffind(&x, &O[i].n, "LayerElementNormal", &l)) { N = si_farr(&x, &l, "Normals", &nn); Ni = si_farr(&x, &l, "NormalsIndex", &nni); if (si_ffind(&x, &l, "MappingInformationType", &z)) si_fprop(&x, &z, 0, NULL, mp[0], 32, NULL, NULL); if (si_ffind(&x, &l, "ReferenceInformationType", &z)) si_fprop(&x, &z, 0, NULL, rf[0], 32, NULL, NULL); } else m->has_n = 0;
        if (si_ffind(&x, &O[i].n, "LayerElementUV", &l)) { U = si_farr(&x, &l, "UV", &nu); Ui = si_farr(&x, &l, "UVIndex", &nui); if (si_ffind(&x, &l, "MappingInformationType", &z)) si_fprop(&x, &z, 0, NULL, mp[1], 32, NULL, NULL); if (si_ffind(&x, &l, "ReferenceInformationType", &z)) si_fprop(&x, &z, 0, NULL, rf[1], 32, NULL, NULL); } else m->has_uv = 0;
        if (si_ffind(&x, &O[i].n, "LayerElementMaterial", &l)) { M = si_farr(&x, &l, "Materials", &nm); if (si_ffind(&x, &l, "MappingInformationType", &z)) si_fprop(&x, &z, 0, NULL, mp[2], 32, NULL, NULL); }
        const int obj = si_oadd(m, O[md].name[0] ? O[md].name : "part"), flip = si_det(&G) < 0; si_put3(m->O[obj].piv, si_col(&G, 3)); int a = -1, b = -1, poly = 0;
        for (int k = 0; V && I && k < ni; k++) {
            const int last = I[k] < 0, v = last ? -(int)I[k] - 1 : (int)I[k]; if (v < 0 || 3 * v + 2 >= nv) { a = b = -1; if (last) poly++; continue; } SiVx q = si_vx0(); si_put3(q.p, si_mp(&G, si_v(V[3 * v], V[3 * v + 1], V[3 * v + 2])));
            int e = N ? si_fidx(mp[0], rf[0], Ni, nni, k, poly, v) : -1; if (e >= 0 && 3 * e + 2 < nn) si_put3(q.n, si_mnorm(&G, si_v(N[3 * e], N[3 * e + 1], N[3 * e + 2]))); else m->has_n = 0; e = U ? si_fidx(mp[1], rf[1], Ui, nui, k, poly, v) : -1; if (e >= 0 && 2 * e + 1 < nu) { q.t[0] = (float)U[2 * e]; q.t[1] = (float)(1 - U[2 * e + 1]); }
            const int id = si_vadd(m, &q); int s = M ? (!strcmp(mp[2], "ByPolygon") && poly < nm ? (int)M[poly] : nm ? (int)M[0] : 0) : 0; if (s < 0 || s >= ns) s = 0; if (a < 0) a = id; else if (b < 0) b = id; else { if (flip) si_tadd(m, a, id, b, slot[s], obj); else si_tadd(m, a, b, id, slot[s], obj); b = id; } if (last) { a = b = -1; poly++; }
        }
        free(V); free(I); free(N); free(Ni); free(U); free(Ui); free(M);
    }
#undef SI_FID
    free(mi); free(O); free(C); if (limb) si_note(m, "the FBX has a skeleton, which this reader does not keep: export it as GLB to keep it, or let the import make a new one"); return m->nt ? 1 : si_fail("export the model as GLB", "no mesh was read from the FBX");
}
static int si_load(const char *path, SiModel *m) {
    memset(m, 0, sizeof *m); g_si_err[0] = 0; size_t n; uint8_t *f = si_read(path, &n, (size_t)1 << 30); if (!f) return 0; char dir[1200]; si_dirof(path, dir, sizeof dir); const char *e = si_ext(path); int ok;
    if ((n > 4 && !memcmp(f, "glTF", 4)) || !strcasecmp(e, "gltf") || !strcasecmp(e, "glb")) ok = si_gltf_read(f, n, dir, m); else if (!strcasecmp(e, "obj")) ok = si_obj_read(f, n, dir, m); else if (!strcasecmp(e, "fbx")) ok = si_fbx_read(f, n, dir, m); else ok = si_fail("give a .glb, .gltf, .obj or .fbx", "%s is not a 3D model this reader knows", path);
    free(f); if (!ok) si_free(m); return ok;
}
