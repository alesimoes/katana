/* ---------- studio/import/base.c: contas, memoria, JSON e o modelo na memoria ----------
 * Convencao do estudio: metros, Y para cima, frente para +Z, a esquerda do personagem e +X, triangulos anti-horarios. */
#define SI_PI 3.14159265358979323846
typedef struct { double x, y, z; } SiV;
typedef struct { double x, y, z, w; } SiQ;
typedef struct { double m[16]; } SiM;      /* por coluna, como no glTF */
static SiV si_v(double x, double y, double z) { SiV r = {x, y, z}; return r; }
static SiV si_f3(const float *p) { return si_v(p[0], p[1], p[2]); }
static void si_put3(float *p, SiV a) { p[0] = (float)a.x; p[1] = (float)a.y; p[2] = (float)a.z; }
static SiV si_add(SiV a, SiV b) { return si_v(a.x + b.x, a.y + b.y, a.z + b.z); }
static SiV si_sub(SiV a, SiV b) { return si_v(a.x - b.x, a.y - b.y, a.z - b.z); }
static SiV si_mul(SiV a, double k) { return si_v(a.x * k, a.y * k, a.z * k); }
static SiV si_mix(SiV a, SiV b, double t) { return si_add(si_mul(a, 1 - t), si_mul(b, t)); }
static double si_dot(SiV a, SiV b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static SiV si_cross(SiV a, SiV b) { return si_v(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static double si_len(SiV a) { return sqrt(si_dot(a, a)); }
static SiV si_unit(SiV a) { const double l = si_len(a); return l > 1e-300 ? si_mul(a, 1 / l) : si_v(0, 0, 0); }
static double si_clamp(double x, double a, double b) { return x < a ? a : x > b ? b : x; }
static double si_max(double a, double b) { return a > b ? a : b; }
static double si_min(double a, double b) { return a < b ? a : b; }
static int si_fin(float f) { uint32_t u; memcpy(&u, &f, 4); return (u & 0x7F800000u) != 0x7F800000u; }      /* isfinite nao vale com -ffast-math */

static SiQ si_qmul(SiQ a, SiQ b) { SiQ r = {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z}; return r; }
static SiQ si_qinv(SiQ a) { SiQ r = {-a.x, -a.y, -a.z, a.w}; return r; }
static SiQ si_qnorm(SiQ a) { const double l = sqrt(a.x * a.x + a.y * a.y + a.z * a.z + a.w * a.w); SiQ r = {0, 0, 0, 1}; if (l > 1e-12) { r.x = a.x / l; r.y = a.y / l; r.z = a.z / l; r.w = a.w / l; } return r; }
static SiV si_qrot(SiQ q, SiV v) { const SiV u = {q.x, q.y, q.z}, t = si_mul(si_cross(u, v), 2); return si_add(si_add(v, si_mul(t, q.w)), si_cross(u, t)); }
static SiQ si_qaxis(SiV a, double ang) { a = si_unit(a); const double s = sin(ang / 2); SiQ r = {a.x * s, a.y * s, a.z * s, cos(ang / 2)}; return r; }
static SiQ si_qarc(SiV a, SiV b) {      /* menor giro que leva a em b */
    a = si_unit(a); b = si_unit(b); const double d = si_dot(a, b);
    if (d < -0.999999) return si_qaxis(fabs(a.x) < 0.8 ? si_cross(a, si_v(1, 0, 0)) : si_cross(a, si_v(0, 1, 0)), SI_PI);
    const SiV c = si_cross(a, b); SiQ r = {c.x, c.y, c.z, 1 + d}; return si_qnorm(r);
}
static SiQ si_qcols(SiV x, SiV y, SiV z) {      /* base ortonormal (colunas) -> quaternio */
    const double t = x.x + y.y + z.z; SiQ q;
    if (t > 0) { const double s = sqrt(t + 1) * 2; q.w = s / 4; q.x = (y.z - z.y) / s; q.y = (z.x - x.z) / s; q.z = (x.y - y.x) / s; }
    else if (x.x > y.y && x.x > z.z) { const double s = sqrt(1 + x.x - y.y - z.z) * 2; q.w = (y.z - z.y) / s; q.x = s / 4; q.y = (y.x + x.y) / s; q.z = (z.x + x.z) / s; }
    else if (y.y > z.z) { const double s = sqrt(1 + y.y - x.x - z.z) * 2; q.w = (z.x - x.z) / s; q.x = (y.x + x.y) / s; q.y = s / 4; q.z = (z.y + y.z) / s; }
    else { const double s = sqrt(1 + z.z - x.x - y.y) * 2; q.w = (x.y - y.x) / s; q.x = (z.x + x.z) / s; q.y = (z.y + y.z) / s; q.z = s / 4; }
    return si_qnorm(q);
}
static SiM si_mid(void) { SiM r = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}}; return r; }
static SiM si_mm(SiM a, SiM b) { SiM r; for (int c = 0; c < 4; c++) for (int l = 0; l < 4; l++) { double s = 0; for (int k = 0; k < 4; k++) s += a.m[k * 4 + l] * b.m[c * 4 + k]; r.m[c * 4 + l] = s; } return r; }
static SiV si_mp(const SiM *a, SiV p) { return si_v(a->m[0] * p.x + a->m[4] * p.y + a->m[8] * p.z + a->m[12], a->m[1] * p.x + a->m[5] * p.y + a->m[9] * p.z + a->m[13], a->m[2] * p.x + a->m[6] * p.y + a->m[10] * p.z + a->m[14]); }
static SiV si_md(const SiM *a, SiV p) { return si_v(a->m[0] * p.x + a->m[4] * p.y + a->m[8] * p.z, a->m[1] * p.x + a->m[5] * p.y + a->m[9] * p.z, a->m[2] * p.x + a->m[6] * p.y + a->m[10] * p.z); }
static SiV si_col(const SiM *a, int c) { return si_v(a->m[c * 4], a->m[c * 4 + 1], a->m[c * 4 + 2]); }
static double si_det(const SiM *a) { return si_dot(si_col(a, 0), si_cross(si_col(a, 1), si_col(a, 2))); }
static SiM si_minv(SiM a) {      /* afim */
    const SiV x = si_col(&a, 0), y = si_col(&a, 1), z = si_col(&a, 2), t = si_col(&a, 3); double d = si_det(&a); if (fabs(d) < 1e-30) d = 1e-30;
    const SiV r0 = si_mul(si_cross(y, z), 1 / d), r1 = si_mul(si_cross(z, x), 1 / d), r2 = si_mul(si_cross(x, y), 1 / d);
    SiM r = {{r0.x, r1.x, r2.x, 0, r0.y, r1.y, r2.y, 0, r0.z, r1.z, r2.z, 0, -si_dot(r0, t), -si_dot(r1, t), -si_dot(r2, t), 1}}; return r;
}
static SiV si_mnorm(const SiM *a, SiV n) { const SiV x = si_col(a, 0), y = si_col(a, 1), z = si_col(a, 2); const double s = si_det(a) < 0 ? -1 : 1; return si_unit(si_mul(si_add(si_add(si_mul(si_cross(y, z), n.x), si_mul(si_cross(z, x), n.y)), si_mul(si_cross(x, y), n.z)), s)); }
static SiM si_trs(const float *t, const float *q, const float *s) {
    const SiQ k = si_qnorm((SiQ){q[0], q[1], q[2], q[3]}); const SiV x = si_mul(si_qrot(k, si_v(1, 0, 0)), s[0]), y = si_mul(si_qrot(k, si_v(0, 1, 0)), s[1]), z = si_mul(si_qrot(k, si_v(0, 0, 1)), s[2]);
    SiM r = {{x.x, x.y, x.z, 0, y.x, y.y, y.z, 0, z.x, z.y, z.z, 0, t[0], t[1], t[2], 1}}; return r;
}
static SiQ si_mrot(const SiM *a) { SiV x = si_unit(si_col(a, 0)), y = si_col(a, 1), z = si_col(a, 2); if (si_det(a) < 0) x = si_mul(x, -1); y = si_unit(si_sub(y, si_mul(x, si_dot(x, y)))); z = si_cross(x, y); return si_qcols(x, y, z); }
static void si_untrs(const SiM *a, float *t, float *q, float *s) {
    const SiQ r = si_mrot(a); si_put3(t, si_col(a, 3)); q[0] = (float)r.x; q[1] = (float)r.y; q[2] = (float)r.z; q[3] = (float)r.w;
    for (int c = 0; c < 3; c++) s[c] = (float)si_len(si_col(a, c)); if (si_det(a) < 0) s[0] = -s[0];
}

/* ======== erros: uma mensagem com a proxima acao ======== */
static char g_si_err[400], g_si_next[300];
static int si_fail(const char *next, const char *fmt, ...) { va_list a; va_start(a, fmt); vsnprintf(g_si_err, sizeof g_si_err, fmt, a); va_end(a); snprintf(g_si_next, sizeof g_si_next, "%s", next ? next : ""); return 0; }

/* ======== JSON: arvore num vetor so ======== */
typedef struct { char t; double n; const char *s, *k; int kid, next; } SiJn;      /* t: o a s n b z */
typedef struct { SiJn *v; int n, cap; char *txt, *p; int bad; } SiJ;
static void si_jws(SiJ *j) { while (*j->p == ' ' || *j->p == '\n' || *j->p == '\r' || *j->p == '\t') j->p++; }
static char *si_jstr(SiJ *j) {      /* em cima do proprio texto: a saida nunca e maior que a entrada */
    if (*j->p != '"') { j->bad = 1; return j->p; }
    char *o = ++j->p, *w = o;
    while (*j->p && *j->p != '"') {
        if (*j->p != '\\') { *w++ = *j->p++; continue; }
        const char c = *++j->p; if (!c) break; j->p++;
        if (c == 'u') { unsigned u = 0; for (int i = 0; i < 4; i++) { const char h = *j->p; if (!isxdigit((unsigned char)h)) { j->bad = 1; return o; } u = u * 16 + (unsigned)(h <= '9' ? h - '0' : (h | 32) - 'a' + 10); j->p++; }
            if (!u) u = '?'; if (u < 0x80) *w++ = (char)u; else if (u < 0x800) { *w++ = (char)(0xC0 | u >> 6); *w++ = (char)(0x80 | (u & 63)); } else { *w++ = (char)(0xE0 | u >> 12); *w++ = (char)(0x80 | (u >> 6 & 63)); *w++ = (char)(0x80 | (u & 63)); } }
        else *w++ = c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c == 'b' ? '\b' : c == 'f' ? '\f' : c;
    }
    if (*j->p != '"') { j->bad = 1; return o; }
    j->p++; *w = 0; return o;
}
static int si_jval(SiJ *j, int depth) {
    if (depth > 60 || j->bad) { j->bad = 1; return -1; }
    if (j->n == j->cap) { j->cap = j->cap ? j->cap * 2 : 256; j->v = realloc(j->v, (size_t)j->cap * sizeof *j->v); if (!j->v) die("out of memory"); }
    const int id = j->n++; SiJn e = {'z', 0, "", "", -1, -1}; si_jws(j); const char c = *j->p;
    if (c == '{' || c == '[') {
        e.t = c == '{' ? 'o' : 'a'; j->v[id] = e; j->p++; int last = -1; si_jws(j);
        if (*j->p == (c == '{' ? '}' : ']')) { j->p++; return id; }
        for (;;) {
            char *k = ""; si_jws(j); if (c == '{') { k = si_jstr(j); si_jws(j); if (j->bad || *j->p != ':') { j->bad = 1; return id; } j->p++; }
            const int q = si_jval(j, depth + 1); if (j->bad) return id;
            j->v[q].k = k; if (last < 0) j->v[id].kid = q; else j->v[last].next = q; last = q; si_jws(j);
            if (*j->p == ',') { j->p++; continue; }
            if (*j->p == (c == '{' ? '}' : ']')) { j->p++; return id; }
            j->bad = 1; return id;
        }
    }
    if (c == '"') { e.t = 's'; e.s = si_jstr(j); }
    else if (c == '-' || (c >= '0' && c <= '9')) { char *q; e.t = 'n'; e.n = strtod(j->p, &q); if (q == j->p) j->bad = 1; j->p = q; }
    else if (!strncmp(j->p, "true", 4)) { e.t = 'b'; e.n = 1; j->p += 4; } else if (!strncmp(j->p, "false", 5)) { e.t = 'b'; j->p += 5; } else if (!strncmp(j->p, "null", 4)) j->p += 4; else j->bad = 1;
    j->v[id] = e; return id;
}
static int si_jopen(SiJ *j, const char *s, size_t n) { memset(j, 0, sizeof *j); j->txt = xalloc(n + 1, 1); memcpy(j->txt, s, n); j->txt[n] = 0; j->p = j->txt; si_jval(j, 0); if (!j->bad) { si_jws(j); if (*j->p) j->bad = 1; } return !j->bad; }
static void si_jclose(SiJ *j) { free(j->v); free(j->txt); memset(j, 0, sizeof *j); }
static int si_jget(const SiJ *j, int o, const char *k) { if (o < 0 || j->v[o].t != 'o') return -1; for (int q = j->v[o].kid; q >= 0; q = j->v[q].next) if (!strcmp(j->v[q].k, k)) return q; return -1; }
static int si_jlen(const SiJ *j, int o) { int n = 0; if (o >= 0) for (int q = j->v[o].kid; q >= 0; q = j->v[q].next) n++; return n; }
static double si_jnum(const SiJ *j, int o, const char *k, double d) { const int q = si_jget(j, o, k); return q >= 0 && (j->v[q].t == 'n' || j->v[q].t == 'b') ? j->v[q].n : d; }
static int si_jint(const SiJ *j, int o, const char *k, int d) { const double x = si_jnum(j, o, k, d); return x < -2e9 || x > 2e9 ? -1 : (int)x; }
static const char *si_jtxt(const SiJ *j, int o, const char *k, const char *d) { const int q = si_jget(j, o, k); return q >= 0 && j->v[q].t == 's' ? j->v[q].s : d; }
static int si_jarr(const SiJ *j, int o, const char *k, float *out, int n) { const int a = si_jget(j, o, k); if (a < 0 || j->v[a].t != 'a' || si_jlen(j, a) != n) return 0; int i = 0; for (int q = j->v[a].kid; q >= 0; q = j->v[q].next) out[i++] = (float)j->v[q].n; return 1; }
static int *si_jlist(const SiJ *j, int o, int *n) { *n = si_jlen(j, o); int *r = xalloc((size_t)*n + 1, sizeof *r), i = 0; if (o >= 0) for (int q = j->v[o].kid; q >= 0; q = j->v[q].next) r[i++] = q; return r; }
static void si_jesc(CyBuf *b, const char *s) { cy_put(b, '"'); for (; *s; s++) { const unsigned char c = (unsigned char)*s; if (c == '"' || c == '\\') { cy_put(b, '\\'); cy_put(b, c); } else if (c < 32) { char t[8]; snprintf(t, sizeof t, "\\u%04x", c); cy_str(b, t); } else cy_put(b, c); } cy_put(b, '"'); }
__attribute__((format(printf, 2, 3))) static void si_pf(CyBuf *b, const char *fmt, ...) { char t[2000]; va_list a; va_start(a, fmt); vsnprintf(t, sizeof t, fmt, a); va_end(a); cy_str(b, t); }

/* ======== arquivos ======== */
static uint8_t *si_read(const char *p, size_t *n, size_t max) {
    struct stat st; FILE *f = fopen(p, "rb"); if (!f || fstat(fileno(f), &st) || !S_ISREG(st.st_mode)) { if (f) fclose(f); si_fail("check the path", "cannot read %s", p); return NULL; }
    if ((uint64_t)st.st_size > max) { fclose(f); si_fail("use a smaller file", "%s has %.0f MB (limit %.0f MB)", p, st.st_size / 1048576.0, max / 1048576.0); return NULL; }
    uint8_t *b = xalloc((size_t)st.st_size + 1, 1); *n = fread(b, 1, (size_t)st.st_size, f); fclose(f); b[*n] = 0; return b;
}
static int si_write(const char *p, const void *b, size_t n) {
    char t[1300]; snprintf(t, sizeof t, "%s.part", p); FILE *f = fopen(t, "wb"); if (!f) return si_fail("choose a folder that can be written", "cannot write %s", p);
    const int ok = (fwrite(b, 1, n, f) == n) & (fclose(f) == 0); if (!ok || rename(t, p)) { remove(t); return si_fail("free some disk space", "cannot write %s", p); } return 1;
}
static int si_isfile(const char *p) { struct stat st; return !stat(p, &st) && S_ISREG(st.st_mode); }
static int si_isdir(const char *p) { struct stat st; return !stat(p, &st) && S_ISDIR(st.st_mode); }
static int si_mkdirs(const char *p) { char t[1200]; snprintf(t, sizeof t, "%s", p); for (char *q = t + 1; *q; q++) if (*q == '/') { *q = 0; mkdir(t, 0755); *q = '/'; } mkdir(t, 0755); return si_isdir(p) ? 1 : si_fail("choose another folder", "cannot create the folder %s", p); }
static void si_dirof(const char *p, char *o, size_t n) { snprintf(o, n, "%s", p); char *s = strrchr(o, '/'); if (s) *s = 0; else snprintf(o, n, "."); }
static const char *si_ext(const char *p) { const char *s = strrchr(p, '.'); return s && !strchr(s, '/') ? s + 1 : ""; }

/* ======== o modelo ======== */
typedef struct { float p[3], n[3], t[2], w[4]; uint16_t j[4], c[4], mr[2]; int mid; } SiVx;      /* c: cor linear e alfa, 65535 = 1; mr: metal e rugosidade do ponto (65534 = 1; 65535 = nao tem, vale o material); mid: linha dele em SiModel.mod (formas); 0 = nenhuma */
typedef struct { int v[3], mat, obj; } SiT;
typedef struct { char name[64]; float base[4], metal, rough, emis[3], cut, nscale; int alpha, two, tb, tmr, tn, to, te; char ext[700], part[260]; } SiMat;      /* alpha: 0 opaco, 1 recorte, 2 mistura; t*: imagem ou -1; ext: extensoes do glTF com valores numericos (brilho, verniz, ...), ja em JSON; part: extras.katana (studio/parts.c) */
typedef struct { uint8_t *p; size_t n; char mime[24], name[64]; } SiImg;
typedef struct { char name[64]; float piv[3]; } SiObj;      /* objeto = no do arquivo; a geometria fica no espaco do modelo, piv e a origem do no */
typedef struct { char name[64]; int parent; float t[3], q[4], s[3]; } SiBone;      /* a pose de descanso E a de ligacao */
typedef struct { int bone, path, n, step; float *tm, *val; } SiTrack;      /* path: 0 posicao, 1 giro, 2 escala; 3 peso das formas: bone e o objeto, e val tem nmo numeros por chave */
typedef struct { char name[48]; SiTrack *tr; int n; double dur; } SiClip;
typedef struct {
    SiVx *V; SiT *T; SiMat *M; SiImg *I; SiObj *O; SiBone *B; SiClip *C; int nv, nt, nm, ni, no, nb, nc, cv, ct;
    char (*mon)[48]; float *mod, mow[400]; int nmo, nmid, cmid;      /* formas (morfos): nomes; por linha e forma, 3 de posicao e 3 de normal. A linha 0 e zero. mow: o peso com que cada uma sai (a cara da pessoa) */
    int has_uv, has_n, has_c; double unit; char up; char note[1500];      /* unit: metros por unidade se o arquivo diz (0 = nao diz); up: 'y' ou 'z' se o arquivo diz */
} SiModel;
static void si_note(SiModel *m, const char *fmt, ...) { const size_t k = strlen(m->note); if (k + 4 > sizeof m->note) return; va_list a; va_start(a, fmt); vsnprintf(m->note + k, sizeof m->note - k - 2, fmt, a); va_end(a); strcat(m->note, "\n"); }
static int si_vadd(SiModel *m, const SiVx *v) { if (m->nv == m->cv) { m->cv = m->cv ? m->cv * 2 : 4096; m->V = realloc(m->V, (size_t)m->cv * sizeof *m->V); if (!m->V) die("out of memory"); } m->V[m->nv] = *v; return m->nv++; }
static void si_tadd(SiModel *m, int a, int b, int c, int mat, int obj) { if (m->nt == m->ct) { m->ct = m->ct ? m->ct * 2 : 4096; m->T = realloc(m->T, (size_t)m->ct * sizeof *m->T); if (!m->T) die("out of memory"); } m->T[m->nt++] = (SiT){{a, b, c}, mat, obj}; }
static int si_mrow(SiModel *m) {      /* linha nova, zerada */
    if (!m->nmid) m->nmid = 1;
    if (m->nmid >= m->cmid) { const int c = m->cmid ? m->cmid * 2 : 4096; const size_t w = (size_t)m->nmo * 6; m->mod = realloc(m->mod, (size_t)c * w * sizeof(float)); if (!m->mod) die("out of memory"); memset(m->mod + (size_t)m->cmid * w, 0, (size_t)(c - m->cmid) * w * sizeof(float)); m->cmid = c; }
    return m->nmid++;
}
static SiVx si_vx0(void) { SiVx v; memset(&v, 0, sizeof v); memset(v.c, 255, sizeof v.c); memset(v.mr, 255, sizeof v.mr); return v; }
static SiMat si_mat0(const char *name) { SiMat m; memset(&m, 0, sizeof m); snprintf(m.name, sizeof m.name, "%s", name); m.base[0] = m.base[1] = m.base[2] = m.base[3] = 1; m.rough = 1; m.cut = 0.5f; m.nscale = 1; m.tb = m.tmr = m.tn = m.to = m.te = -1; return m; }
static int si_madd(SiModel *m, SiMat x) { m->M = realloc(m->M, (size_t)(m->nm + 1) * sizeof x); m->M[m->nm] = x; return m->nm++; }
static int si_oadd(SiModel *m, const char *name) { SiObj o; memset(&o, 0, sizeof o); snprintf(o.name, sizeof o.name, "%s", name && *name ? name : "part"); m->O = realloc(m->O, (size_t)(m->no + 1) * sizeof o); m->O[m->no] = o; return m->no++; }
static int si_iadd(SiModel *m, uint8_t *p, size_t n, const char *name) { SiImg i; memset(&i, 0, sizeof i); i.p = p; i.n = n; const char *k = img_kind(p, n); snprintf(i.mime, sizeof i.mime, "image/%s", k ? k : "unknown"); snprintf(i.name, sizeof i.name, "%s", name); m->I = realloc(m->I, (size_t)(m->ni + 1) * sizeof i); m->I[m->ni] = i; return m->ni++; }
static void si_clipfree(SiClip *c) { for (int i = 0; i < c->n; i++) { free(c->tr[i].tm); free(c->tr[i].val); } free(c->tr); memset(c, 0, sizeof *c); }
static void si_free(SiModel *m) { for (int i = 0; i < m->ni; i++) free(m->I[i].p); for (int i = 0; i < m->nc; i++) si_clipfree(&m->C[i]); free(m->V); free(m->T); free(m->mon); free(m->mod); free(m->M); free(m->I); free(m->O); free(m->B); free(m->C); memset(m, 0, sizeof *m); }
static SiModel si_copy(const SiModel *a) {      /* copia propria so da malha; imagens, ossos, formas e animacoes sao de `a` (soltar com si_copyfree) */
    SiModel m = *a; m.V = xalloc((size_t)a->nv + 1, sizeof *m.V); memcpy(m.V, a->V, (size_t)a->nv * sizeof *m.V); m.T = xalloc((size_t)a->nt + 1, sizeof *m.T); memcpy(m.T, a->T, (size_t)a->nt * sizeof *m.T); m.cv = a->nv; m.ct = a->nt; return m;
}
static void si_copyfree(SiModel *m) { free(m->V); free(m->T); m->V = NULL; m->T = NULL; }
static void si_box(const SiModel *m, SiV *lo, SiV *hi) {
    *lo = si_v(1e30, 1e30, 1e30); *hi = si_v(-1e30, -1e30, -1e30); if (!m->nt) { *lo = *hi = si_v(0, 0, 0); return; }
    for (int i = 0; i < m->nt; i++) for (int k = 0; k < 3; k++) { const float *p = m->V[m->T[i].v[k]].p; lo->x = si_min(lo->x, p[0]); lo->y = si_min(lo->y, p[1]); lo->z = si_min(lo->z, p[2]); hi->x = si_max(hi->x, p[0]); hi->y = si_max(hi->y, p[1]); hi->z = si_max(hi->z, p[2]); }
}
static SiV si_tn(const SiModel *m, int t) { const int *v = m->T[t].v; const SiV a = si_f3(m->V[v[0]].p); return si_cross(si_sub(si_f3(m->V[v[1]].p), a), si_sub(si_f3(m->V[v[2]].p), a)); }      /* normal x 2 areas */
/* matriz global de cada osso; os pais vem antes dos filhos */
static void si_globals(const SiModel *m, SiM *g) { for (int i = 0; i < m->nb; i++) { const SiBone *b = &m->B[i]; const SiM l = si_trs(b->t, b->q, b->s); g[i] = b->parent >= 0 ? si_mm(g[b->parent], l) : l; } }
/* pose de uma animacao no tempo t */
static void si_pose(const SiModel *m, const SiClip *c, double t, SiM *g) {
    SiBone *b = xalloc((size_t)m->nb + 1, sizeof *b); memcpy(b, m->B, (size_t)m->nb * sizeof *b);
    for (int i = 0; c && i < c->n; i++) {
        const SiTrack *r = &c->tr[i]; if (r->path == 3) continue; const int w = r->path == 1 ? 4 : 3; int k = 0; while (k + 1 < r->n && r->tm[k + 1] <= t) k++;
        float *o = r->path == 0 ? b[r->bone].t : r->path == 1 ? b[r->bone].q : b[r->bone].s; const float *x = r->val + k * w, *y = k + 1 < r->n ? x + w : x;
        double f = k + 1 < r->n && !r->step ? (t - r->tm[k]) / si_max(1e-9, r->tm[k + 1] - r->tm[k]) : 0; f = si_clamp(f, 0, 1); double d = 0; if (w == 4) for (int q = 0; q < 4; q++) d += (double)x[q] * y[q];
        for (int q = 0; q < w; q++) o[q] = (float)((1 - f) * x[q] + f * (d < 0 ? -y[q] : y[q]));
    }
    SiModel q = *m; q.B = b; si_globals(&q, g); free(b);
}
/* vertices na pose; out tem nv posicoes (e normais, se nao for NULL) */
static void si_skin(const SiModel *m, const SiM *rest, const SiM *now, SiV *out, SiV *nrm) {
    SiM *k = xalloc((size_t)m->nb + 1, sizeof *k); for (int i = 0; i < m->nb; i++) k[i] = si_mm(now[i], si_minv(rest[i]));
    for (int i = 0; i < m->nv; i++) { const SiVx *v = &m->V[i]; SiV p = {0, 0, 0}, n = {0, 0, 0}; for (int q = 0; q < 4; q++) if (v->w[q] > 0) { p = si_add(p, si_mul(si_mp(&k[v->j[q]], si_f3(v->p)), v->w[q])); if (nrm) n = si_add(n, si_mul(si_md(&k[v->j[q]], si_f3(v->n)), v->w[q])); } out[i] = p; if (nrm) nrm[i] = si_unit(n); }
    free(k);
}
