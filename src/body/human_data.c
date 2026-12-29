/* ---------- body/human_data.c: onde estao os dados CC0 do MakeHuman e como se leem (docs/body/models.md) ----------
 * Duas pastas: core (malha base, alvos, esqueleto, pesos) e pack (peles, olhos, dentes, roupas). Serve a copia propria em ~/.katana/human ou a que
 * o MPFB instalou; sem nenhuma, baixa as duas (so dados: do zip do MPFB sai apenas a pasta data, nenhum programa). So fatos de formato: nada do codigo do MPFB. */
#define HB_CORE_URL "https://github.com/makehumancommunity/mpfb2/archive/refs/tags/v2.0.18.zip"
#define HB_PACK_URL "https://files.makehumancommunity.org/asset_packs/makehuman_system_assets/makehuman_system_assets_cc0.zip"
static struct { char core[1200], pack[1200]; } g_hb;

static int hb_is_core(const char *d) { char p[1400]; snprintf(p, sizeof p, "%s/3dobjs/base.obj", d); if (access(p, R_OK)) return 0; snprintf(p, sizeof p, "%s/targets/macrodetails/caucasian-male-young.target.gz", d); if (access(p, R_OK)) return 0; snprintf(p, sizeof p, "%s/rigs/standard/weights.game_engine.json", d); return !access(p, R_OK); }
static int hb_is_pack(const char *d) { char p[1400]; snprintf(p, sizeof p, "%s/skins/young_caucasian_male/young_caucasian_male.mhmat", d); if (access(p, R_OK)) return 0; snprintf(p, sizeof p, "%s/eyes/high-poly/high-poly.mhclo", d); return !access(p, R_OK); }
static void hb_try(const char *pat) {      /* pasta, ou padrao em que uma parte do caminho e * */
    if (g_hb.core[0] && g_hb.pack[0]) return; const char *w = strstr(pat, "/*/");
    if (!w) { if (!g_hb.core[0] && hb_is_core(pat)) snprintf(g_hb.core, sizeof g_hb.core, "%s", pat); if (!g_hb.pack[0] && hb_is_pack(pat)) snprintf(g_hb.pack, sizeof g_hb.pack, "%s", pat); return; }
    char d[1200], q[2400]; snprintf(d, sizeof d, "%.*s", (int)(w - pat), pat); DIR *D = opendir(d); if (!D) return;
    for (struct dirent *e; (e = readdir(D)); ) if (e->d_name[0] != '.') { snprintf(q, sizeof q, "%s/%s%s", d, e->d_name, w + 2); if (strlen(q) < 1190) hb_try(q); } closedir(D);
}
static void hb_home(char *o, size_t cap) { const char *e = getenv("KATANA_HUMAN_DATA"), *h = getenv("HOME"); if (e && *e) snprintf(o, cap, "%s", e); else snprintf(o, cap, "%s/.katana/human", h && *h ? h : "."); }
static int hb_find(void) {
    char d[1024], p[1200]; const char *h = getenv("HOME"), *e = getenv("KATANA_HUMAN_DATA"); g_hb.core[0] = g_hb.pack[0] = 0;
    hb_home(d, sizeof d); snprintf(p, sizeof p, "%s/core", d); hb_try(p); snprintf(p, sizeof p, "%s/pack", d); hb_try(p); if (e && *e) return g_hb.core[0] && g_hb.pack[0];      /* pasta dita pelo usuario: so ela */
    static const char *const M[] = {"%s/.config/blender/*/extensions/*/mpfb/data", "%s/.config/blender/*/extensions/.user/*/mpfb/data", "%s/Library/Application Support/Blender/*/extensions/*/mpfb/data", "%s/Library/Application Support/Blender/*/extensions/.user/*/mpfb/data", "%s/AppData/Roaming/Blender Foundation/Blender/*/extensions/*/mpfb/data", "%s/AppData/Roaming/Blender Foundation/Blender/*/extensions/.user/*/mpfb/data"};
    for (size_t i = 0; i < sizeof M / sizeof *M && h && *h; i++) { snprintf(p, sizeof p, M[i], h); hb_try(p); }
    return g_hb.core[0] && g_hb.pack[0];
}
/* tira do zip o que fica sob `under` (parte do caminho; "" = tudo) para dir; so extensoes de dado, nunca programa. Devolve quantos arquivos */
static int hb_unzip(const char *zip, const char *under, const char *dir) {
    static const char *const X[] = {".obj", ".gz", ".json", ".png", ".jpg", ".mhclo", ".mhmat", ".mhw", NULL}; int64_t fn = 0; const uint8_t *f = map_file(zip, &fn); const size_t n = (size_t)fn; DtZip z; int k = 0; if (!f) return 0;
    if (zp_open(&z, f, n)) {
        char nm[600]; size_t at = z.cd; for (int i = 0; i < z.count; i++) {
            const size_t nx = zp_entry(&z, at, nm, sizeof nm); if (!nx) break; const uint8_t *c = f + at; at = nx; const char *q = *under ? strstr(nm, under) : nm, *x = strrchr(nm, '.'); int ok = 0;
            if (!q || !x || strstr(nm, "..") || strchr(nm, '\\')) continue; q += strlen(under); if (!*q || *q == '/' || q[strlen(q) - 1] == '/') continue; for (int e = 0; X[e]; e++) ok |= !strcmp(x, X[e]); if (!ok) continue;
            const size_t cs = im_le32(c + 20), lo = im_le32(c + 42); const int me = (int)im_le16(c + 10); if (lo + 30 > n || memcmp(f + lo, "PK\3\4", 4)) continue; const size_t da = lo + 30 + im_le16(f + lo + 26) + im_le16(f + lo + 28); if (da > n || cs > n - da || (me != 0 && me != 8)) continue;
            size_t un = cs; uint8_t *u = me ? inflate_dyn(f + da, cs, 0, (size_t)256 << 20, 0, &un) : NULL; if ((me && !u) || im_crc32(me ? u : f + da, un) != im_le32(c + 16)) { free(u); k = 0; break; }
            char p[2000]; snprintf(p, sizeof p, "%s/%s", dir, q); mkdir_parents(p); FILE *o = fopen(p, "wb"); const int w = o && fwrite(me ? u : f + da, 1, un, o) == un; if (o) fclose(o); free(u); if (!w) { k = 0; break; } k++;
        }
    }
    munmap((void *)f, n); return k;
}
static int hb_get(const char *what, const char *url, const char *size, const char *under, const char *sub, char *err, size_t cap) {
    char d[1024], z[1100], to[1100], q1[4400], q2[1400], *cmd = xalloc(9000, 1); int rc = -1, k = 0; hb_home(d, sizeof d); snprintf(to, sizeof to, "%s/%s", d, sub); snprintf(z, sizeof z, "%s/%s.zip.part", d, sub); mkdir_parents(z);
    fprintf(stderr, "body: downloading %s (%s, CC0) once to %s\n  from %s\n", what, size, to, url);
    if (shq(z, q1, sizeof q1) && shq(url, q2, sizeof q2)) { snprintf(cmd, 9000, "curl -fL --retry 3 -C - --max-time 3600 %s -o %s %s", isatty(2) ? "-#" : "-sS", q1, q2); rc = system(cmd); }
    free(cmd); if (rc) { snprintf(err, cap, "%s could not be downloaded from %s (curl failed)", what, url); return 0; }
    k = hb_unzip(z, under, to); unlink(z); if (!k) snprintf(err, cap, "%s: the file downloaded from %s is damaged or the disk is full", what, url); return k > 0;      /* estragado: some, para a proxima vez comecar do zero */
}
/* 1 = as duas pastas prontas; se preciso, baixa (KATANA_OFFLINE=1 proibe) */
static int hb_need(char *err, size_t cap) {
    if (hb_find()) return 1; const char *off = getenv("KATANA_OFFLINE"), *u1 = getenv("KATANA_HUMAN_CORE_URL"), *u2 = getenv("KATANA_HUMAN_PACK_URL");
    if (off && *off == '1') { snprintf(err, cap, "the MakeHuman data (CC0) is not on this machine and KATANA_OFFLINE=1 forbids the download"); return 0; }
    if (!g_hb.core[0] && !hb_get("the MakeHuman base body", u1 && *u1 ? u1 : HB_CORE_URL, "about 50 MB", "/src/mpfb/data/", "core", err, cap)) return 0;
    if (!g_hb.pack[0] && !hb_get("the MakeHuman skins, eyes and clothes", u2 && *u2 ? u2 : HB_PACK_URL, "281 MB", "", "pack", err, cap)) return 0;
    if (hb_find()) return 1; snprintf(err, cap, "the downloaded MakeHuman data is incomplete"); return 0;
}

/* ----- leitura: tudo na arena do pedido (bd_alloc) ----- */
static const char g_hb_fix[] = "remove the folder ~/.katana/human and ask again: the data is downloaded once more";
static char *hb_file(const char *path, size_t *n, int must) {
    FILE *f = fopen(path, "rb"); if (!f) { if (must) bd_fail(g_hb_fix, "cannot read %s", path); return NULL; }
    fseek(f, 0, SEEK_END); const long l = ftell(f); fseek(f, 0, SEEK_SET); char *p = l >= 0 && l < 200 << 20 ? bd_alloc((size_t)l + 1) : NULL; const int ok = p && fread(p, 1, (size_t)l, f) == (size_t)l; fclose(f); if (!ok) bd_fail(g_hb_fix, "cannot read %s", path); *n = (size_t)l; return p;
}
static BdJ *hb_json(const char *rel) { char p[1500]; size_t n; snprintf(p, sizeof p, "%s/%s", g_hb.core, rel); char *s = hb_file(p, &n, 1); BdJ *j = bj_parse(s, n, rel); bd_free(s); return j; }
/* numero decimal simples; bem mais rapido que strtod e nao depende do idioma */
static const char *hb_num(const char *p, double *o) {
    while (*p == ' ' || *p == '\t') p++; double s = 1, v = 0, k = 1; const char *b = p; if (*p == '-') { s = -1; p++; } else if (*p == '+') p++;
    while (*p >= '0' && *p <= '9') v = v * 10 + (*p++ - '0'); if (*p == '.') { p++; while (*p >= '0' && *p <= '9') { v = v * 10 + (*p++ - '0'); k *= 10; } }
    v /= k; if ((*p | 32) == 'e' && p > b) { char *e; const double x = strtod(b, &e); *o = x; return e; } *o = s * v; return p > b ? p : NULL;
}
static const char *hb_eol(const char *p) { while (*p && *p != '\n') p++; return *p ? p + 1 : p; }

/* soma um alvo a d (n vertices, metros): linhas "indice dx dy dz", em decimetros, eixos do glTF. 0 = nao ha este alvo */
static int hb_target(BdV *d, int n, const char *name, double w) {
    char p[1500]; size_t zn, un; snprintf(p, sizeof p, "%s/targets/%s.target.gz", g_hb.core, name); char *z = hb_file(p, &zn, 0); if (!z) return 0;
    if (zn < 18 || (unsigned char)z[0] != 0x1f || (unsigned char)z[1] != 0x8b || z[2] != 8) bd_fail(g_hb_fix, "%s is damaged", p);
    size_t i = 10; const int fl = z[3]; if (fl & 4) i += 2 + (unsigned char)z[10] + ((size_t)(unsigned char)z[11] << 8); for (int k = 8; k <= 16; k *= 2) if (fl & k) { while (i < zn && z[i]) i++; i++; } if (fl & 2) i += 2;
    char *t = i < zn ? (char *)inflate_dyn((const uint8_t *)z + i, zn - i, 0, (size_t)64 << 20, 1, &un) : NULL; bd_free(z); if (!t) bd_fail(g_hb_fix, "%s is damaged", p);
    for (const char *q = t; *q; q = hb_eol(q)) { double v[4]; const char *e = q; int k = 0; if (*q == '#') continue; for (; k < 4 && e; k++) e = hb_num(e, v + k); if (!e || v[0] < 0 || v[0] >= n) continue; BdV *o = d + (int)v[0]; o->x += v[1] * .1 * w; o->y += v[2] * .1 * w; o->z += v[3] * .1 * w; }
    free(t); return 1;
}
/* malha OBJ: poligonos de 3 ou 4 cantos, com UV. grp: por face, se pertence ao grupo "body" (so na malha base) */
typedef struct { int n, nuv, nf; BdV *p; double *uv; int *f, *fu; char *on; } HbObj;      /* f, fu: 4 por face; f[3] < 0 = triangulo */
typedef struct { char name[32]; int v[8], n; } HbCube;
static HbObj *hb_obj(const char *path, HbCube *cb, int *ncb) {
    size_t n; char *s = hb_file(path, &n, 1); HbObj *o = BD_NEW(HbObj, 1); int cp = 0, cu = 0, cf = 0, cg = 0, co = 0, cur = -1, body = 1;
    for (const char *q = s; *q; q = hb_eol(q)) {
        if (q[0] == 'v' && q[1] == ' ') { double v[3]; const char *e = q + 1; for (int k = 0; k < 3 && e; k++) e = hb_num(e, v + k); if (!e) bd_fail(g_hb_fix, "%s is damaged", path); BD_PUSH(o->p, o->n, cp); o->p[o->n++] = bv(v[0] * .1, v[1] * .1, v[2] * .1); }
        else if (q[0] == 'v' && q[1] == 't') { double v[2]; const char *e = q + 2; for (int k = 0; k < 2 && e; k++) e = hb_num(e, v + k); if (!e) bd_fail(g_hb_fix, "%s is damaged", path); if (o->nuv >= cu) { cu = cu ? cu * 2 : 4096; o->uv = bd_realloc(o->uv, sizeof(double) * 2 * (size_t)cu); } o->uv[2 * o->nuv] = v[0]; o->uv[2 * o->nuv++ + 1] = v[1]; }
        else if (q[0] == 'g' && q[1] == ' ' && cb) { char g[32]; int l = 0; const char *e = q + 2; while (*e && *e != '\n' && *e != '\r' && l < 31) g[l++] = *e++; g[l] = 0; body = !strcmp(g, "body"); cur = -1; if (!strncmp(g, "joint-", 6) && *ncb < 200) { cur = *ncb; memset(&cb[cur], 0, sizeof *cb); snprintf(cb[(*ncb)++].name, 32, "%s", g); } }
        else if (q[0] == 'f' && q[1] == ' ') {
            int v[4] = {-1, -1, -1, -1}, t[4] = {-1, -1, -1, -1}, k = 0; const char *e = q + 1;
            while (k < 4) { while (*e == ' ') e++; if (*e < '0' || *e > '9') break; int a = 0, b = 0; while (*e >= '0' && *e <= '9') a = a * 10 + (*e++ - '0'); if (*e == '/') { e++; while (*e >= '0' && *e <= '9') b = b * 10 + (*e++ - '0'); if (*e == '/') { e++; while (*e >= '0' && *e <= '9') e++; } } v[k] = a - 1; t[k++] = b - 1; }
            if (k < 3) continue; for (int i = 0; i < k; i++) if (v[i] < 0 || v[i] >= o->n || t[i] >= o->nuv) bd_fail(g_hb_fix, "%s is damaged", path);
            if (cur >= 0) for (int i = 0; i < k; i++) { HbCube *c = cb + cur; int has = 0; for (int j = 0; j < c->n; j++) has |= c->v[j] == v[i]; if (!has && c->n < 8) c->v[c->n++] = v[i]; }
            if (o->nf >= cf) { cf = cf ? cf * 2 : 4096; o->f = bd_realloc(o->f, 16 * (size_t)cf); o->fu = bd_realloc(o->fu, 16 * (size_t)cf); } BD_PUSH(o->on, o->nf, cg); (void)co;
            for (int i = 0; i < 4; i++) { o->f[4 * o->nf + i] = v[i]; o->fu[4 * o->nf + i] = t[i]; } o->on[o->nf++] = (char)body;
        }
    }
    bd_free(s); if (!o->n || !o->nf || !o->nuv) bd_fail(g_hb_fix, "%s has no mesh", path); return o;
}
/* peca que se apoia no corpo (.mhclo): por vertice, tres vertices do corpo, pesos e um afastamento que cresce com o corpo */
typedef struct { int n, *v; double *w, *o; int sc[3][2]; double sd[3]; char obj[200], mat[300]; char *hide; } HbFit;      /* hide: vertices do corpo que a peca cobre */
static HbFit *hb_fit(const char *path, int nb) {
    size_t n; char *s = hb_file(path, &n, 1); HbFit *f = BD_NEW(HbFit, 1); f->hide = BD_NEW(char, nb); int cap = 0, st = 0;
    for (const char *q = s; *q; q = hb_eol(q)) {
        while (*q == ' ' || *q == '\t') q++; if (*q == '#' || *q == '\n' || *q == '\r' || !*q) { if (!*q) break; continue; }
        if (isalpha((unsigned char)*q)) {
            char k[40] = "", a[300] = ""; sscanf(q, "%39s %299[^\r\n]", k, a); st = !strcmp(k, "delete_verts") ? 2 : !strcmp(k, "verts") ? 1 : st == 2 ? 0 : st;      /* os sapatos tem outros campos entre "verts" e os numeros */
            for (size_t l = strlen(a); l && a[l - 1] == ' '; ) a[--l] = 0;
            if (!strcmp(k, "obj_file")) snprintf(f->obj, sizeof f->obj, "%.199s", a); else if (!strcmp(k, "material")) snprintf(f->mat, sizeof f->mat, "%.299s", a);
            for (int c = 0; c < 3; c++) { char z[8] = "x_scale"; z[0] = (char)('x' + c); if (!strcmp(k, z)) { double v[3]; const char *e = a; for (int i = 0; i < 3 && e; i++) e = hb_num(e, v + i); if (e && v[2] > 0 && v[0] >= 0 && v[0] < nb && v[1] >= 0 && v[1] < nb) { f->sc[c][0] = (int)v[0]; f->sc[c][1] = (int)v[1]; f->sd[c] = v[2] * .1; } } }
            continue;
        }
        if (st == 1) {
            double v[9]; const char *e = q; int k = 0; while (k < 9 && *e != '\n' && *e) { const char *x = hb_num(e, v + k); if (!x) break; e = x; k++; } if (k != 1 && k < 6) bd_fail(g_hb_fix, "%s is damaged", path);
            if (f->n >= cap) { cap = cap ? cap * 2 : 2048; f->v = bd_realloc(f->v, 12 * (size_t)cap); f->w = bd_realloc(f->w, 24 * (size_t)cap); f->o = bd_realloc(f->o, 24 * (size_t)cap); }
            for (int i = 0; i < 3; i++) { const double id = k == 1 ? v[0] : v[i]; if (id < 0 || id >= nb) bd_fail(g_hb_fix, "%s is damaged", path); f->v[3 * f->n + i] = (int)id; f->w[3 * f->n + i] = k == 1 ? !i : v[3 + i]; f->o[3 * f->n + i] = k == 9 ? v[6 + i] : 0; } f->n++;
        } else if (st == 2) {      /* "12 - 40 55 60 - 61" */
            const char *e = q; int last = -1, span = 0; while (*e && *e != '\n') { if (*e == '-') { span = 1; e++; continue; } if (*e < '0' || *e > '9') { e++; continue; } int a = 0; while (*e >= '0' && *e <= '9') a = a * 10 + (*e++ - '0'); if (a < nb) { if (span && last >= 0) for (int i = last; i <= a; i++) f->hide[i] = 1; f->hide[a] = 1; } last = a; span = 0; }
        }
    }
    bd_free(s); if (!f->n) bd_fail(g_hb_fix, "%s has no vertices", path); return f;
}
/* p: vertices do corpo ja com a forma. deslocamento (delta) so usa os pesos */
static void hb_place(const HbFit *f, const BdV *p, BdV *o, int delta) {
    double k[3] = {1, 1, 1}; if (!delta) for (int c = 0; c < 3; c++) if (f->sd[c] > 0) { BdV a = p[f->sc[c][0]], b = p[f->sc[c][1]]; k[c] = fabs(*bv_at(&a, c) - *bv_at(&b, c)) / f->sd[c]; }
    for (int i = 0; i < f->n; i++) { BdV r = bv(0, 0, 0); for (int j = 0; j < 3; j++) r = bv_mad(r, p[f->v[3 * i + j]], f->w[3 * i + j]); if (!delta) r = bv_add(r, bv(f->o[3 * i] * .1 * k[0], f->o[3 * i + 1] * .1 * k[1], f->o[3 * i + 2] * .1 * k[2])); o[i] = r; }
}
/* imagens do material (.mhmat): cor, normal, sombra das dobras; caminho vazio = nao ha */
typedef struct { char tx[3][1500]; } HbMat;
static void hb_mat(const char *path, HbMat *m) {
    static const char *const K[3] = {"diffuseTexture", "normalmapTexture", "aomapTexture"}; memset(m, 0, sizeof *m); size_t n; char *s = hb_file(path, &n, 0); if (!s) return; const char *sl = strrchr(path, '/'); const int dl = sl ? (int)(sl - path) : 0;
    for (const char *q = s; *q; q = hb_eol(q)) for (int k = 0; k < 3; k++) { const size_t l = strlen(K[k]); if (strncmp(q, K[k], l) || q[l] != ' ') continue; char a[300] = ""; sscanf(q + l, " %299[^\r\n]", a); snprintf(m->tx[k], sizeof m->tx[k], "%.*s/%s", dl, path, a); if (access(m->tx[k], R_OK)) m->tx[k][0] = 0; }
    bd_free(s);
}
/* imagem em bytes RGBA, com o lado maximo lim (media de blocos ate perto, depois bilinear); raw: os bytes do arquivo, se serve como esta */
typedef struct { int w, h; unsigned char *px; char *raw; size_t rawn; int alpha; } HbImg;
static HbImg *hb_img(const char *path, int lim) {
    char err[200] = ""; size_t n; char *b = hb_file(path, &n, 1); Img im; im_want_alpha = 1; const int ok = img_decode((const uint8_t *)b, n, &im, 0, err, sizeof err); im_want_alpha = 0; if (!ok) bd_fail(g_hb_fix, "%s: %s", path, err);
    HbImg *o = BD_NEW(HbImg, 1); const int big = im.w > im.h ? im.w : im.h, W = big > lim ? im.w * lim / big : im.w, H = big > lim ? im.h * lim / big : im.h; o->w = W > 0 ? W : 1; o->h = H > 0 ? H : 1; o->px = BD_NEW(unsigned char, 4 * (size_t)o->w * (size_t)o->h); o->alpha = im.alpha != NULL;
    if (o->w == im.w) { for (size_t i = 0; i < (size_t)im.w * (size_t)im.h; i++) { memcpy(o->px + 4 * i, im.rgb + 3 * i, 3); o->px[4 * i + 3] = im.alpha ? im.alpha[i] : 255; } o->raw = b; o->rawn = n; }
    else { bd_free(b); for (int y = 0; y < o->h; y++) { const int y0 = (int)((long)y * im.h / o->h), y1 = (int)((long)(y + 1) * im.h / o->h); for (int x = 0; x < o->w; x++) { const int x0 = (int)((long)x * im.w / o->w), x1 = (int)((long)(x + 1) * im.w / o->w); int s[4] = {0}, c = 0; for (int v = y0; v < y1; v++) for (int u = x0; u < x1; u++) { const size_t i = (size_t)v * (size_t)im.w + (size_t)u; for (int k = 0; k < 3; k++) s[k] += im.rgb[3 * i + (size_t)k]; s[3] += im.alpha ? im.alpha[i] : 255; c++; } for (int k = 0; k < 4; k++) o->px[4 * ((size_t)y * (size_t)o->w + (size_t)x) + (size_t)k] = (unsigned char)((s[k] + c / 2) / c); } } }
    free(im.rgb); free(im.alpha); return o;
}
