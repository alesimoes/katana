/* ---------- body/anatomy_make.c: o pedido do estudio (docs/studio/architecture.md, secao 4) vira um corpo num GLB ----------
 * Chaves: sex, age, height, mass, build, fat, muscle, breed, skin, coat. As que nao sao daqui (color, wear, hair...) passam sem erro. */
typedef struct { const uint8_t *skin, *coat; } AnTint;
static const uint8_t AN_TONES[6][3] = {{232, 194, 170}, {218, 174, 146}, {201, 164, 142}, {172, 124, 92}, {128, 86, 62}, {86, 58, 44}};      /* escolhidos */

/* so pelo padrao da especie: preenche o que ficou em zero e confere as faixas; 0 = err */
static int an_defaults(AnParams *p, char *err, size_t cap) {
    if (p->species < 0 || p->species >= AN_NSPECIES) { snprintf(err, cap, "species: %d does not exist", p->species); return 0; }
    if (p->muscle <= 0) p->muscle = 1;
    if (p->max_tris <= 0) p->max_tris = ST_TRIS_PART;
    if (p->max_tris < 3000 && !p->no_mesh) { snprintf(err, cap, "max_tris: a body needs at least 3000"); return 0; }
    if (p->max_tris > 200000) p->max_tris = 200000;
    if (p->species != AN_HUMAN) return 1;
    if (p->age <= 0) p->age = 30;
    if (p->age < 2 || p->age > 90) { snprintf(err, cap, "age: %.4g is outside 2 to 90 years", p->age); return 0; }
    const int kid = p->age < 18.5; const double h0 = kid ? an_cdc(0, p->female, p->age) : an_lerp(1.756, 1.628, p->female); if (p->height <= 0) p->height = h0;
    if (p->height < h0 * .72 || p->height > h0 * 1.32) { snprintf(err, cap, "height: %.4g m does not fit a person of %.3g years (%.3g to %.3g)", p->height, p->age, h0 * .73, h0 * 1.31); return 0; }
    const double h2 = p->height * p->height, bmi0 = kid ? an_cdc(1, p->female, p->age) / (h0 * h0) : 23.5; if (p->mass <= 0) p->mass = bmi0 * h2;
    const double lo = bmi0 * .62, hi = bmi0 * 2.1; if (p->mass < lo * h2 || p->mass > hi * h2) { snprintf(err, cap, "mass: %.4g kg does not fit a height of %.3g m (%.3g to %.3g)", p->mass, p->height, lo * h2 * 1.01, hi * h2 * .99); return 0; }
    return 1;
}
static int an_build_tint(const AnParams *in, const AnTint *t, AnBody *b, char *err, size_t cap) {
    AnParams p = *in; memset(b, 0, sizeof *b); if (cap) err[0] = 0;
    if (!an_defaults(&p, err, cap)) return 0;
    b->par = p;
    const int ok = p.species == AN_HUMAN ? an_human(b, &p, t && t->skin ? t->skin : AN_TONES[2], err, cap) : p.species == AN_BIRD ? an_avian(b, &p, t ? t->coat : NULL, err, cap) : an_quadruped(b, &p, t ? t->coat : NULL, err, cap);
    if (!ok) an_free(b);
    return ok;
}
static int an_build(const AnParams *p, AnBody *b, char *err, size_t cap) { return an_build_tint(p, NULL, b, err, cap); }

/* numero com faixa; 1 = ok (ausente mantem o valor) */
static int an_num(const char *spec, const char *key, double lo, double hi, double eg, double *out, StGot *g) {
    char v[64] = "", ty = 0, *e; if (!an_json(spec, key, v, sizeof v, &ty)) return 1;
    const double x = strtod(v, &e); if ((ty == 'n' || ty == 's') && e != v && !*e && x >= lo && x <= hi) { *out = x; return 1; }
    snprintf(g->error, sizeof g->error, "\"%s\": %s is not a number from %g to %g", key, ty == 'o' ? "this value" : v, lo, hi); snprintf(g->next, sizeof g->next, "set \"%s\":%g, or leave it out", key, eg); return 0;
}
static int an_hex(const char *spec, const char *key, uint8_t *rgb, int *has, StGot *g) {
    char v[64] = "", ty = 0; unsigned x = 0; int n = 0; if (!an_json(spec, key, v, sizeof v, &ty) || ty == 'o') return 1;      /* um objeto e assunto de outro modulo */
    if (ty == 's' && strlen(v) == 7 && sscanf(v, "#%6x%n", &x, &n) == 1 && n == 7) { rgb[0] = (uint8_t)(x >> 16); rgb[1] = (uint8_t)(x >> 8); rgb[2] = (uint8_t)x; *has = 1; return 1; }
    snprintf(g->error, sizeof g->error, "\"%s\": \"%.40s\" is not a color", key, v); snprintf(g->next, sizeof g->next, "write it as \"%s\":\"#c9a48e\"", key); return 0;
}
static const struct { const char *kind; int sp; const char *breed; double age, female; } AN_KIND[] = {
    {"human", AN_HUMAN, "", 0, -1}, {"man", AN_HUMAN, "", 0, 0}, {"woman", AN_HUMAN, "", 0, 1}, {"child", AN_HUMAN, "", 8, -1}, {"dog", AN_DOG, "", 0, -1}, {"cat", AN_CAT, "", 0, -1}, {"horse", AN_HORSE, "", 0, -1},
    {"bird", AN_BIRD, "", 0, -1}, {"pigeon", AN_BIRD, "pigeon", 0, -1}, {"sparrow", AN_BIRD, "sparrow", 0, -1}, {"crow", AN_BIRD, "crow", 0, -1}, {"eagle", AN_BIRD, "eagle", 0, -1}, {"chicken", AN_BIRD, "chicken", 0, -1}};
#define AN_KINDS "human|man|woman|child|dog|cat|horse|bird|pigeon|sparrow|crow|eagle|chicken"
/* porte em palavras: IMC sobre o normal, musculo; os numeros sao escolhas */
static const struct { const char *name; double mass, muscle; } AN_PORTE[] = {{"slim", .82, .95}, {"average", 1, 1}, {"athletic", 1.06, 1.15}, {"strong", 1.22, 1.35}, {"heavy", 1.42, 1.08}};

static void an_breeds(int sp, char *o, size_t cap) {
    size_t n = 0; o[0] = 0;
    if (sp == AN_BIRD) { for (size_t i = 0; i < sizeof AN_AVE / sizeof *AN_AVE && n < cap; i++) n += (size_t)snprintf(o + n, cap - n, "%s%s", n ? ", " : "", AN_AVE[i].name); }
    else for (size_t i = 0; i < sizeof AN_QUAD / sizeof *AN_QUAD && n < cap; i++) if (AN_QUAD[i].sp == sp) n += (size_t)snprintf(o + n, cap - n, "%s%s", n ? ", " : "", AN_QUAD[i].name);
}
__attribute__((unused)) static int an_make(const StAsk *a, StGot *g) {
    memset(g, 0, sizeof *g); AnParams p; memset(&p, 0, sizeof p); p.fat = -1; p.muscle = 1; p.max_tris = a->max_tris > 0 ? a->max_tris : ST_TRIS_PART; const char *spec = a->spec ? a->spec : "{}"; int k = -1; const int nk = (int)(sizeof AN_KIND / sizeof *AN_KIND);
    for (int i = 0; i < nk; i++) if (a->kind && !strcmp(a->kind, AN_KIND[i].kind)) k = i;
    if (k < 0) { snprintf(g->error, sizeof g->error, "\"kind\": \"%.40s\" is not a body", a->kind ? a->kind : ""); snprintf(g->next, sizeof g->next, "use \"kind\":\"human\" (or dog, cat, horse, bird)"); return 0; }
    p.species = AN_KIND[k].sp; p.age = AN_KIND[k].age; snprintf(p.breed, sizeof p.breed, "%s", AN_KIND[k].breed); const int human = p.species == AN_HUMAN; char v[64], ty;
    p.female = AN_KIND[k].female > 0;
    if (AN_KIND[k].female < 0 && an_json(spec, "sex", v, sizeof v, &ty)) {
        if (ty == 's' && (!strcmp(v, "female") || !strcmp(v, "woman"))) p.female = 1; else if (ty != 's' || (strcmp(v, "male") && strcmp(v, "man"))) { snprintf(g->error, sizeof g->error, "\"sex\": \"%.40s\" is not known", v); snprintf(g->next, sizeof g->next, "use \"sex\":\"female\" or \"sex\":\"male\""); return 0; } }
    if (!human && !p.breed[0] && an_json(spec, "breed", v, sizeof v, &ty)) {
        snprintf(p.breed, sizeof p.breed, "%.23s", v); char l[160]; an_breeds(p.species, l, sizeof l); if (ty != 's' || (p.species == AN_BIRD ? !an_ave_find(p.breed) : !an_quad_find(p.species, p.breed))) { snprintf(g->error, sizeof g->error, "\"breed\": \"%.40s\" is not known for a %s", v, AN_NAMES[p.species]); snprintf(g->next, sizeof g->next, "use one of: %.150s", l); return 0; } }
    int metres = 0; char hv[64], ht; metres = an_json(spec, "height", hv, sizeof hv, &ht);
    if (!an_num(spec, "age", human ? 2 : .1, 90, human ? 30 : 3, &p.age, g) || !an_num(spec, "height", .03, 3, human ? 1.75 : p.species == AN_HORSE ? 1.6 : p.species == AN_BIRD ? .3 : .5, &p.height, g) || !an_num(spec, "mass", .005, 1500, human ? 75 : p.species == AN_HORSE ? 500 : p.species == AN_BIRD ? .4 : 20, &p.mass, g) || !an_num(spec, "muscle", .5, 2, 1.2, &p.muscle, g) || !an_num(spec, "fat", .03, .6, .2, &p.fat, g)) return 0;
    double porte = 1;
    if (an_json(spec, "build", v, sizeof v, &ty)) {
        int f = -1; for (int i = 0; i < 5; i++) if (ty == 's' && !strcmp(v, AN_PORTE[i].name)) f = i;
        if (f < 0) { snprintf(g->error, sizeof g->error, "\"build\": \"%.40s\" is not known", v); snprintf(g->next, sizeof g->next, "use \"build\":\"slim\", \"average\", \"athletic\", \"strong\" or \"heavy\""); return 0; }
        porte = AN_PORTE[f].mass; if (!an_json(spec, "muscle", v, sizeof v, &ty)) p.muscle = AN_PORTE[f].muscle; }
    uint8_t skin[3], coat[3]; int hs = 0, hc = 0; if (!an_hex(spec, "skin", skin, &hs, g) || !an_hex(spec, "coat", coat, &hc, g)) return 0;
    if (!hs) memcpy(skin, AN_TONES[(a->seed * 0x9E3779B97F4A7C15ull >> 32) % 6], 3);
    AnBody *b = calloc(1, sizeof *b); if (!b) { snprintf(g->error, sizeof g->error, "out of memory"); snprintf(g->next, sizeof g->next, "close other programs and try again"); return 0; }
    int ok = 0; char err[200] = ""; const AnTint t = {skin, hc ? coat : NULL};
    if (porte != 1 && p.mass <= 0) { AnParams q = p; q.no_mesh = 1; q.muscle = 1; q.fat = -1; if (!an_build_tint(&q, &t, b, err, sizeof err)) goto bad; p.mass = b->mass * porte; an_free(b); }      /* massa normal do mesmo corpo, vezes o porte */
    if (!an_build_tint(&p, &t, b, err, sizeof err)) goto bad;
    {   /* sem height em metros, a altura da caixa pedida escala o corpo inteiro */
        double lo[3] = {1e9, 1e9, 1e9}, hi[3] = {-1e9, -1e9, -1e9}, s = 1; const AnMesh *m = &b->mesh; for (int i = 0; i < m->nv; i++) for (int e = 0; e < 3; e++) { lo[e] = fmin(lo[e], m->pos[3 * i + e]); hi[e] = fmax(hi[e], m->pos[3 * i + e]); }
        if (!metres && a->size[1] > 0) { s = a->size[1] / (hi[1] - lo[1]); an_rescale(b, s); const double s3 = s * s * s; b->mass *= s3; b->fat_kg *= s3; b->muscle_kg *= s3; b->other_kg *= s3; b->height *= s; }
        if (!an_glb_write(b, a->out, err, sizeof err)) goto bad;
        snprintf(g->note, sizeof g->note, "%s%s%s, %.3g kg (%.0f%% fat, %.0f%% muscle), box %.3g x %.3g x %.3g m, %d triangles, %d bones, %d muscles", human ? (p.female > .5 ? "female " : "male ") : p.breed, !human && p.breed[0] ? " " : "", AN_NAMES[p.species], b->mass, 100 * b->fat_kg / b->mass, 100 * b->muscle_kg / b->mass, (hi[0] - lo[0]) * s, (hi[1] - lo[1]) * s, (hi[2] - lo[2]) * s, m->nt, b->nb, b->nm);
        ok = 1;
    }
bad:
    if (!ok) { snprintf(g->error, sizeof g->error, "%s", err[0] ? err : "the body could not be made");
        const char *c = strchr(err, ':'); if (c && c - err < 12 && strncmp(err, "internal", 8)) { const double least = p.species == AN_BIRD ? 12000 : 3000; if (!strncmp(err, "max_tris", 8)) snprintf(g->next, sizeof g->next, "set \"max_tris\":%.0f", least); else snprintf(g->next, sizeof g->next, "use a \"%.*s\" in that range, or leave it out", (int)(c - err), err); }
        else snprintf(g->next, sizeof g->next, "leave out height, mass, fat and muscle: the defaults always work"); }
    an_free(b); free(b); return ok;
}
