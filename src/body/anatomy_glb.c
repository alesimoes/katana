/* ---------- body/anatomy_glb.c: grava o corpo num GLB (glTF 2.0) com o rig de docs/body/rig.md ---------- */
typedef struct { char *p; size_t n, cap; int bad; } AnBuf;
static void an_put(AnBuf *b, const void *d, size_t n) {
    if (b->bad) return;
    if (b->n + n + 1 > b->cap) { const size_t c = (b->n + n + 1) * 2 + 4096; char *q = realloc(b->p, c); if (!q) { b->bad = 1; return; } b->p = q; b->cap = c; }
    if (n) memcpy(b->p + b->n, d, n);
    b->n += n; b->p[b->n] = 0;
}
__attribute__((format(printf, 2, 3))) static void an_fmt(AnBuf *b, const char *f, ...) {
    char t[1200]; va_list a; va_start(a, f); const int n = vsnprintf(t, sizeof t, f, a); va_end(a);
    if (n < 0 || n >= (int)sizeof t) b->bad = 1; else an_put(b, t, (size_t)n);
}
static void an_pad(AnBuf *b, char c) { while (b->n % 4 && !b->bad) an_put(b, &c, 1); }
/* rotacao (colunas X, Y, Z) -> quaternio x y z w */
static void an_quat(const double m[9], double q[4]) {      /* m[linha*3 + coluna] */
    const double t = m[0] + m[4] + m[8];
    if (t > 0) { const double s = 2 * sqrt(t + 1); q[3] = s / 4; q[0] = (m[7] - m[5]) / s; q[1] = (m[2] - m[6]) / s; q[2] = (m[3] - m[1]) / s; }
    else { const int i = m[0] > m[4] && m[0] > m[8] ? 0 : m[4] > m[8] ? 1 : 2, j = (i + 1) % 3, k = (i + 2) % 3; const double s = 2 * sqrt(fmax(1 + m[4 * i] - m[4 * j] - m[4 * k], 0)); q[i] = s / 4; q[3] = (m[3 * k + j] - m[3 * j + k]) / s; q[j] = (m[3 * j + i] + m[3 * i + j]) / s; q[k] = (m[3 * k + i] + m[3 * i + k]) / s; }
    const double l = sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]); for (int i = 0; i < 4; i++) q[i] /= l;
}
static const char *const AN_NAMES[AN_NSPECIES] = {"human", "dog", "cat", "horse", "bird"};
/* vertebras cervicais, toracicas, lombares, sacrais; aves variam muito entre especies e ficam sem numero */
static const int AN_VERT[AN_NSPECIES][4] = {{7, 12, 5, 5}, {7, 13, 7, 3}, {7, 13, 7, 3}, {7, 18, 6, 5}, {0, 0, 0, 0}};
static const char *const AN_PARTS[4] = {"skin", "eye", "feather", "horn"};
static const double AN_ROUGH[4] = {.62, .12, .78, .45};

typedef struct { AnBuf *j, *b; int nacc, nview; AnBuf acc, view; } AnOut;
/* anexa um vetor ao binario e descreve a vista e o acessor; devolve o numero do acessor */
static int an_accessor(AnOut *o, const void *d, size_t bytes, int count, int comp, const char *type, int norm, int target, const float *lim) {
    an_pad(o->b, 0); an_fmt(&o->view, "%s{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu", o->nview ? "," : "", o->b->n, bytes); if (target) an_fmt(&o->view, ",\"target\":%d", target); an_fmt(&o->view, "}");
    an_fmt(&o->acc, "%s{\"bufferView\":%d,\"componentType\":%d,\"count\":%d,\"type\":\"%s\"", o->nacc ? "," : "", o->nview, comp, count, type); if (norm) an_fmt(&o->acc, ",\"normalized\":true");
    if (lim) an_fmt(&o->acc, ",\"min\":[%.9g,%.9g,%.9g],\"max\":[%.9g,%.9g,%.9g]", lim[0], lim[1], lim[2], lim[3], lim[4], lim[5]);
    an_fmt(&o->acc, "}"); an_put(o->b, d, bytes); o->nview++; return o->nacc++;
}
/* um primitivo por material, cada um so com os vertices que usa */
static int an_glbprim(AnOut *o, const AnMesh *m, int part, int mat, int first) {
    int nt = 0, nv = 0; for (int i = 0; i < m->nt; i++) nt += m->part[i] == part;
    if (!nt) return 0;
    int *map = malloc(sizeof(int) * (size_t)m->nv), *src = malloc(sizeof(int) * (size_t)m->nv); uint32_t *ix = malloc(12 * (size_t)nt); char *t = malloc((size_t)m->nv * 16);
    if (!map || !src || !ix || !t) { o->j->bad = 1; free(map); free(src); free(ix); free(t); return 0; }
    for (int i = 0; i < m->nv; i++) map[i] = -1;
    int q = 0; for (int i = 0; i < m->nt; i++) if (m->part[i] == part) for (int k = 0; k < 3; k++) { const int v = (int)m->idx[3 * i + k]; if (map[v] < 0) { map[v] = nv; src[nv++] = v; } ix[q++] = (uint32_t)map[v]; }
    float lim[6] = {1e9f, 1e9f, 1e9f, -1e9f, -1e9f, -1e9f}; for (int i = 0; i < nv; i++) for (int k = 0; k < 3; k++) { const float x = m->pos[3 * src[i] + k]; if (x < lim[k]) lim[k] = x; if (x > lim[3 + k]) lim[3 + k] = x; }
    static const struct { const char *name, *type; int comp, size, norm; } A[7] = {{"POSITION", "VEC3", 5126, 12, 0}, {"NORMAL", "VEC3", 5126, 12, 0}, {"TEXCOORD_0", "VEC2", 5126, 8, 0}, {"COLOR_0", "VEC4", 5121, 4, 1}, {"JOINTS_0", "VEC4", 5123, 8, 0}, {"WEIGHTS_0", "VEC4", 5126, 16, 0}, {"_FAT", "SCALAR", 5126, 4, 0}};
    const void *from[7] = {m->pos, m->nrm, m->uv, m->col, m->joint, m->weight, m->fat};
    an_fmt(o->j, "%s{\"attributes\":{", first ? "" : ",");
    for (int a = 0; a < 7; a++) { const size_t s = (size_t)A[a].size; for (int i = 0; i < nv; i++) memcpy(t + (size_t)i * s, (const char *)from[a] + (size_t)src[i] * s, s); const int id = an_accessor(o, t, s * (size_t)nv, nv, A[a].comp, A[a].type, A[a].norm, 34962, a ? NULL : lim); an_fmt(o->j, "%s\"%s\":%d", a ? "," : "", A[a].name, id); }
    const int id = an_accessor(o, ix, 12 * (size_t)nt, nt * 3, 5125, "SCALAR", 0, 34963, NULL); an_fmt(o->j, "},\"indices\":%d,\"material\":%d,\"mode\":4}", id, mat);
    free(map); free(src); free(ix); free(t); return 1;
}
static void an_v3(AnBuf *j, const char *key, const float *f) { an_fmt(j, "\"%s\":[%.6g,%.6g,%.6g]", key, f[0], f[1], f[2]); }
/* caixa do corpo sem o rabo e, na ave, sem as asas: o que esbarra no mundo */
static void an_hull(const AnBody *b, double lo[3], double hi[3]) {
    const AnMesh *m = &b->mesh; for (int k = 0; k < 3; k++) { lo[k] = 1e9; hi[k] = -1e9; }
    for (int i = 0; i < m->nv; i++) { const char *r = b->bone[m->joint[4 * i]].role; if (!strcmp(r, "tail") || (b->par.species == AN_BIRD && !strncmp(r, "fore_", 5)) || (b->par.species == AN_HUMAN && (!strncmp(r, "fore_", 5) || !strcmp(r, "finger")))) continue; for (int k = 0; k < 3; k++) { lo[k] = fmin(lo[k], m->pos[3 * i + k]); hi[k] = fmax(hi[k], m->pos[3 * i + k]); } }
}
static int an_glb_write(const AnBody *b, const char *path, char *err, size_t cap) {
    AnBuf j = {0}, bin = {0}; AnOut o = {0}; o.j = &j; o.b = &bin; const AnMesh *m = &b->mesh; int ok = 0, np[4] = {0}, mat[4], nm = 0;
    for (int i = 0; i < m->nt; i++) np[m->part[i]]++;
    for (int p = 0; p < 4; p++) mat[p] = np[p] ? nm++ : -1;
    an_fmt(&j, "{\"asset\":{\"version\":\"2.0\",\"generator\":\"katana body\"},\"scene\":0,\"scenes\":[{\"nodes\":[0,%d]}],\"nodes\":[", b->nb);
    for (int i = 0; i < b->nb; i++) {
        const AnBone *q = &b->bone[i], *p = q->parent >= 0 ? &b->bone[q->parent] : NULL; double R[9], Q[4]; AnV t = an_f3(q->head);
        for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) R[3 * r + c] = p ? an_dot(an_axis(p, r), an_axis(q, c)) : q->rot[3 * r + c];
        if (p) t = an_tolocal(p, t);
        an_quat(R, Q);
        an_fmt(&j, "%s{\"name\":\"%s\",\"translation\":[%.9g,%.9g,%.9g],\"rotation\":[%.9g,%.9g,%.9g,%.9g]", i ? "," : "", q->name, t.x, t.y, t.z, Q[0], Q[1], Q[2], Q[3]);
        int n = 0; for (int k = i + 1; k < b->nb; k++) if (b->bone[k].parent == i) an_fmt(&j, "%s%d", n++ ? "," : ",\"children\":[", k);
        if (n) an_fmt(&j, "]");
        an_fmt(&j, ",\"extras\":{\"role\":\"%s\",\"length_m\":%.6g,\"limits_deg\":[[%.4g,%.4g],[%.4g,%.4g],[%.4g,%.4g]],\"limits_source\":%d,\"mass_kg\":%.6g,", q->role, an_blen(q), q->lim[0][0], q->lim[0][1], q->lim[1][0], q->lim[1][1], q->lim[2][0], q->lim[2][1], q->lim_src, q->mass);
        an_v3(&j, "com", q->com); an_fmt(&j, ",\"radius_m\":%.5g", q->radius);
        if (i == 0) {
            double lo[3], hi[3]; an_hull(b, lo, hi); const int *V = AN_VERT[b->par.species];
            an_fmt(&j, ",\"collision\":{\"shape\":\"%s\",\"size\":[%.4g,%.4g,%.4g],\"mass\":%.6g}", b->par.species == AN_HUMAN ? "capsule" : "box", hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2], b->mass);
            an_fmt(&j, ",\"body\":{\"species\":\"%s\",\"breed\":\"%s\",\"age\":%.4g,\"female\":%.3g,\"height\":%.5g,\"mass\":%.6g,\"fat\":%.6g,\"muscle\":%.6g,\"other\":%.6g,\"density\":%.5g", AN_NAMES[b->par.species], b->par.breed, b->par.age, b->par.female, b->height, b->mass, b->fat_kg, b->muscle_kg, b->other_kg, b->density);
            if (V[0]) an_fmt(&j, ",\"vertebrae\":{\"cervical\":%d,\"thoracic\":%d,\"lumbar\":%d,\"sacral\":%d}", V[0], V[1], V[2], V[3]);
            an_fmt(&j, ",\"muscles\":["); for (int k = 0; k < b->nm; k++) { const AnMuscle *u = &b->musc[k]; an_fmt(&j, "%s{\"name\":\"%s\",\"from\":\"%s\",\"to\":\"%s\",", k ? "," : "", u->name, b->bone[u->b0].name, b->bone[u->b1].name); an_v3(&j, "p0", u->p0); an_fmt(&j, ","); an_v3(&j, "p1", u->p1); an_fmt(&j, ",\"volume_cm3\":%.5g,\"belly_m\":%.4g,\"source\":%d}", u->vol * 1e6, u->belly, u->src); }
            an_fmt(&j, "],\"landmarks\":["); for (int k = 0; k < b->nk; k++) { const AnMark *u = &b->mark[k]; an_fmt(&j, "%s{\"name\":\"%s\",\"bone\":\"%s\",", k ? "," : "", u->name, b->bone[u->bone].name); an_v3(&j, "p", u->p); an_fmt(&j, ",\"girth_m\":%.4g}", u->girth); }
            an_fmt(&j, "]}");
        }
        an_fmt(&j, "}}");
    }
    an_fmt(&j, ",{\"name\":\"body\",\"mesh\":0,\"skin\":0}],\"meshes\":[{\"name\":\"body\",\"primitives\":[");
    { int first = 1; for (int p = 0; p < 4; p++) if (np[p] && an_glbprim(&o, m, p, mat[p], first)) first = 0; }
    an_fmt(&j, "]}],\"materials\":["); for (int p = 0, n = 0; p < 4; p++) if (np[p]) an_fmt(&j, "%s{\"name\":\"%s\",\"pbrMetallicRoughness\":{\"baseColorFactor\":[1,1,1,1],\"metallicFactor\":0,\"roughnessFactor\":%.3g}}", n++ ? "," : "", AN_PARTS[p], AN_ROUGH[p]);
    float ibm[AN_MAXBONE][16];      /* inversa de [R | cabeca], por colunas */
    for (int i = 0; i < b->nb; i++) { const AnBone *q = &b->bone[i]; for (int c = 0; c < 3; c++) { const AnV a = an_axis(q, c); ibm[i][c] = (float)a.x; ibm[i][4 + c] = (float)a.y; ibm[i][8 + c] = (float)a.z; ibm[i][12 + c] = (float)-an_dot(a, an_f3(q->head)); ibm[i][4 * c + 3] = 0; } ibm[i][15] = 1; }
    const int ia = an_accessor(&o, ibm, 64 * (size_t)b->nb, b->nb, 5126, "MAT4", 0, 0, NULL);
    an_fmt(&j, "],\"skins\":[{\"name\":\"body\",\"skeleton\":0,\"inverseBindMatrices\":%d,\"joints\":[", ia); for (int i = 0; i < b->nb; i++) an_fmt(&j, "%s%d", i ? "," : "", i);
    an_fmt(&j, "]}],\"accessors\":["); an_put(&j, o.acc.p, o.acc.n); an_fmt(&j, "],\"bufferViews\":["); an_put(&j, o.view.p, o.view.n); an_pad(&bin, 0); an_fmt(&j, "],\"buffers\":[{\"byteLength\":%zu}]}", bin.n); an_pad(&j, ' ');
    if (j.bad || bin.bad || o.acc.bad || o.view.bad) { snprintf(err, cap, "out of memory while writing"); goto end; }
    {   /* grava ao lado e troca no fim: quem le nunca ve o arquivo pela metade */
        char tmp[4200]; if (snprintf(tmp, sizeof tmp, "%s.part", path) >= (int)sizeof tmp) { snprintf(err, cap, "the path is too long"); goto end; }
        FILE *f = fopen(tmp, "wb"); if (!f) { snprintf(err, cap, "cannot write %.150s", path); goto end; }
        const uint32_t h[5] = {0x46546C67, 2, (uint32_t)(28 + j.n + bin.n), (uint32_t)j.n, 0x4E4F534A}, h2[2] = {(uint32_t)bin.n, 0x004E4942};
        ok = fwrite(h, 4, 5, f) == 5 && fwrite(j.p, 1, j.n, f) == j.n && fwrite(h2, 4, 2, f) == 2 && fwrite(bin.p, 1, bin.n, f) == bin.n; ok &= fclose(f) == 0;
#ifdef _WIN32
        if (ok) remove(path);
#endif
        if (!ok || rename(tmp, path)) { remove(tmp); ok = 0; snprintf(err, cap, "cannot write %.150s", path); }
    }
end:
    free(j.p); free(bin.p); free(o.acc.p); free(o.view.p); return ok;
}
