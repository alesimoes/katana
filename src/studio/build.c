/* ---------- studio/build.c: montar o projeto: arquivos, pecas conferidas, fases, estado em disco (docs/studio/architecture.md) ---------- */
typedef struct { const char *path, *b64; } StFile;
#if defined(__has_include)
#if __has_include("studio/files.inc")
#include "studio/files.inc"
#define ST_HAVE_FILES 1
#endif
#endif
#ifndef ST_HAVE_FILES
static const StFile ST_FILES[] = {{0, 0}};
static const char ST_SKILL_B64[] = "";
#endif

typedef struct { StMake fn; const char *kinds, *help, *example, *part; } StMaker;
static const StMaker ST_MAKERS[] = {      /* os modulos presentes; o primeiro que anuncia o tipo fica com ele, a espinha por ultimo */
#ifdef ST_MAKER_BODY
    {ST_MAKER_BODY, "BODY"},
#endif
#ifdef ST_MAKER_ANATOMY
    {ST_MAKER_ANATOMY, "ANATOMY"},
#endif
#ifdef ST_MAKER_DEFORM
    {ST_MAKER_DEFORM, "DEFORM"},
#endif
#ifdef ST_MAKER_MOTION
    {ST_MAKER_MOTION, "MOTION"},
#endif
#ifdef ST_MAKER_WORLD
    {ST_MAKER_WORLD, "WORLD"},
#endif
#ifdef ST_MAKER_IMPORT
    {ST_MAKER_IMPORT, "IMPORT"},
#endif
#ifdef ST_MAKER_GEO
    {ST_MAKER_GEO, "GEO"},
#endif
#ifdef ST_MAKER_MAT
    {ST_MAKER_MAT, "MAT"},
#endif
#ifdef ST_MAKER_PHYS
    {ST_MAKER_PHYS, "PHYS"},
#endif
#ifdef ST_MAKER_GAME
    {ST_MAKER_GAME, "GAME"},
#endif
#ifdef ST_MAKER_AUDIO
    {ST_MAKER_AUDIO, "AUDIO"},
#endif
#ifdef ST_MAKER_VIEW
    {ST_MAKER_VIEW, "VIEW"},
#endif
    {shape_make, SM_KINDS, "simple solids", "{\"kind\":\"gem\",\"color\":\"#66ccff\"}", ""}};
#define ST_NMAKER ((int)(sizeof ST_MAKERS / sizeof ST_MAKERS[0]))
static int stu_on(const StMaker *m) { char v[40]; snprintf(v, sizeof v, "KATANA_STUDIO_%s", m->part); const char *e = getenv(v); return !m->part[0] || !e || strcmp(e, "0"); }      /* KATANA_STUDIO_<PARTE>=0 desliga uma parte; a espinha fica */
static const StMaker *stu_maker(const char *kind) {
    char q[70]; snprintf(q, sizeof q, "|%.60s|", kind);
    for (int i = 0; i < ST_NMAKER; i++) { char all[2000]; snprintf(all, sizeof all, "|%s|", ST_MAKERS[i].kinds); if (kind[0] && strstr(all, q) && stu_on(&ST_MAKERS[i])) return &ST_MAKERS[i]; }
    return NULL;
}
static void sb_b64(StB *o, const void *p, size_t n) {
    static const char A[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; const uint8_t *b = p;
    for (size_t i = 0; i < n; i += 3) {
        const uint32_t v = (uint32_t)b[i] << 16 | (i + 1 < n ? (uint32_t)b[i + 1] << 8 : 0) | (i + 2 < n ? b[i + 2] : 0);
        const char t[4] = {A[v >> 18], A[v >> 12 & 63], i + 1 < n ? A[v >> 6 & 63] : '=', i + 2 < n ? A[v & 63] : '='}; sb_add(o, t, 4);
    }
}
static void stu_unb64(StB *o, const char *s) {
    uint32_t a = 0; int bits = 0; sb_add(o, "", 0);
    for (; *s && *s != '='; s++) {
        const char c = *s; const int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
        if (v < 0) continue;
        a = a << 6 | (uint32_t)v; bits += 6; if (bits >= 8) { bits -= 8; const char k = (char)(a >> bits); sb_add(o, &k, 1); }
    }
}
static const char *stu_path(const char *dir, const char *f) { static char p[4][4500]; static int i; i = (i + 1) & 3; snprintf(p[i], sizeof p[i], "%.4000s/%.400s", dir, f); return p[i]; }
/* arquivo do esqueleto; keep = nao tocar se ja existe */
static int stu_put(const char *dir, const StFile *f, const char *title, int keep) {
    const char *to = stu_path(dir, f->path); if (keep && access(to, F_OK) == 0) return 1;
    StB t = {0}, o = {0}; stu_unb64(&t, f->b64); sb_add(&o, "", 0);
    for (const char *q = t.p;;) {
        const char *m = strstr(q, "@@TITLE@@"); if (!m) { sb_s(&o, q); break; }
        sb_add(&o, q, (size_t)(m - q)); for (const char *c = title; *c; c++) if (*c != '<' && *c != '&' && *c != '>' && (unsigned char)*c >= 32) sb_add(&o, c, 1);
        q = m + 9;
    }
    const int ok = stu_save(to, o.p, o.n); free(t.p); free(o.p); return ok;
}
/* a skill studio, para a ferramenta Skill (tools/skill.c); NULL se o binario foi feito sem tools/genstudio.sh */
__attribute__((unused)) static char *studio_skill_text(void) { if (!ST_SKILL_B64[0]) return NULL; StB t = {0}; stu_unb64(&t, ST_SKILL_B64); return t.p; }
static const char *stu_file_text(const char *path) { for (int i = 0; ST_FILES[i].path; i++) if (!strcmp(ST_FILES[i].path, path)) return ST_FILES[i].b64; return ""; }

/* ---- pecas ---- */
typedef struct { const char *kind, *color; double sz[3]; } StDef;
static StDef stu_def_look(const StGame *g, int i) {      /* i = -1 jogador, -2 tiro */
    static const char *const E[] = {"#c0504a", "#9a5cc6", "#4f9a63", "#c98a2e"};
    if (i == -1) return (StDef){"figure", "#4f8fd8", {0.62, 0.9, 0.62}};
    if (i == -2) return (StDef){"ball", "#ffe28a", {0.22, 0.22, 0.22}};
    switch (g->th[i].role) {
        case SR_COLLECT: return (StDef){"gem", "#58d6e8", {0.42, 0.5, 0.42}};
        case SR_KEY: return (StDef){"key", "#f0c040", {0.55, 0.7, 0.3}};
        case SR_DOOR: return (StDef){"gate", "#8a6a48", {1, 1, 0.34}};
        case SR_ENEMY: return (StDef){"blob", E[i % 4], {0.7, 0.75, 0.7}};
        case SR_HAZARD: return (StDef){"spikes", "#b8bcc8", {0.8, 0.4, 0.8}};
        case SR_HEAL: return (StDef){"cross", "#6fdc7a", {0.45, 0.5, 0.45}};
        case SR_BOOST: return (StDef){"cylinder", "#f08cd0", {0.34, 0.5, 0.34}};
        default: return (StDef){"portal", "#ffd76a", {0.9, 0.95, 0.9}};
    }
}
/* faz, confere e guarda a peca; se a pedida falha, a de formas simples entra no lugar. Devolve triangulos, -1 = nem a simples */
static long stu_part(const char *dir, const StGame *g, int i, StJ *cache, StB *js, StSay *s, int *stand, int *made) {
    const char *id = i == -1 ? "player" : i == -2 ? "shot" : g->th[i].id; const StJ *look = i == -1 ? g->look : i == -2 ? NULL : g->th[i].look; const StDef d = stu_def_look(g, i);
    char rel[80], wh[80], out[4500]; snprintf(rel, sizeof rel, "parts/%s.glb", id); snprintf(out, sizeof out, "%s", stu_path(dir, rel));
    if (i == -1) snprintf(wh, sizeof wh, "player.look"); else snprintf(wh, sizeof wh, "things.%s.look", id);
    if (look && look->t != SJ_OBJ) ss_bad(s, "write look as an object, for example {\"kind\":\"gem\",\"color\":\"#66ccff\"}", "%s must be an object", wh);
    StJ *spec = look && look->t == SJ_OBJ ? sj_copy(look) : sj_new(SJ_OBJ);
    if (!sj_get(spec, "kind")) sj_set(spec, "kind", sj_str(d.kind));
    if (!sj_get(spec, "color")) sj_set(spec, "color", sj_str(d.color));
    StAsk a = {id, sj_s(spec, "kind", ""), NULL, out, {d.sz[0], d.sz[1], d.sz[2]}, g->seed, (long)sj_d(spec, "max_tris", ST_TRIS_PART)}; StGot got = {"", "", ""};
    if (sj_get(spec, "size") && !(stu_vec3(sj_get(spec, "size"), a.size) && a.size[0] > 0 && a.size[1] > 0 && a.size[2] > 0 && a.size[0] <= 50 && a.size[1] <= 50 && a.size[2] <= 50)) {
        char n[160]; snprintf(n, sizeof n, "set %s.size to [%g,%g,%g]", wh, d.sz[0], d.sz[1], d.sz[2]); ss_bad(s, n, "%s.size must be 3 numbers in metres, above 0 and up to 50", wh); memcpy(a.size, d.sz, sizeof a.size); }
    uint64_t used = 0;      /* arquivos que a peca le ("path", "on"): caminho a partir da pasta do projeto; o conteudo entra na chave, para refazer quando mudam */
    if (strcmp(a.kind, "file")) for (int k = 0; k < 2; k++) {
        const char *key = k ? "on" : "path", *f = sj_s(spec, key, ""); if (!f[0]) continue;
        char full[4500]; snprintf(full, sizeof full, "%s", f[0] == '/' ? f : stu_path(dir, f)); size_t l = 0; char *t = stu_slurp(full, &l); if (t) used ^= stu_hash(t, l) * (uint64_t)(k + 1); free(t); sj_set(spec, key, sj_str(full));
    }
    StB sp = {0}; sj_write(&sp, spec, -1); a.spec = sp.p;
    char key[40]; snprintf(key, sizeof key, "%016llx", (unsigned long long)(stu_hash(sp.p, sp.n) ^ used ^ a.seed * 31 ^ stu_hash(KATANA_BUILD, strlen(KATANA_BUILD))));
    size_t n = 0; char *b = NULL; StGlb q; int ok = 0; const int file = !strcmp(a.kind, "file");
    if (!file && !strcmp(sj_s(cache, id, ""), key) && (b = stu_slurp(out, &n)) != NULL && stu_glb_check((const uint8_t *)b, n, a.max_tris, &q)) ok = 1;      /* igual a da ultima vez */
    if (!ok) {
        free(b); b = NULL; (*made)++;
        const StMaker *m = stu_maker(a.kind);
        if (file) {
            const char *f = sj_s(spec, "path", ""); b = stu_slurp(f[0] == '/' ? f : stu_path(dir, f), &n);
            if (!b) { snprintf(got.error, sizeof got.error, "%s.path: cannot read \"%.150s\"", wh, f); snprintf(got.next, sizeof got.next, "give the path of a .glb file, relative to the project folder"); }
        } else if (!m) { snprintf(got.error, sizeof got.error, "%s.kind \"%.40s\" does not exist", wh, a.kind); snprintf(got.next, sizeof got.next, "use a kind from Studio(op=\"catalog\"), for example \"%s\"", d.kind); }
        else { remove(out); mkdir(stu_path(dir, "parts"), 0777); if (m->fn(&a, &got) && !(b = stu_slurp(out, &n))) snprintf(got.error, sizeof got.error, "%s: the maker of \"%.40s\" wrote no file", wh, a.kind); }
        if (b) {
            ok = stu_glb_check((const uint8_t *)b, n, a.max_tris, &q);
            if (!ok) { snprintf(got.error, sizeof got.error, "%.60s: the model of \"%.40s\" is not valid: %.120s", wh, a.kind, q.err[0]); if (!got.next[0]) snprintf(got.next, sizeof got.next, "change %s.kind, for example to \"%s\"", wh, d.kind); }
            else if (file && !stu_save(out, b, n)) ok = 0;
        }
    }
    if (!ok) {
        ss_bad(s, got.next[0] ? got.next : "change the look", "%s", got.error[0] ? got.error : "a part could not be made"); (*stand)++;
        char sj[80]; snprintf(sj, sizeof sj, "{\"kind\":\"%s\",\"color\":\"%s\"}", d.kind, d.color); StAsk f = {id, d.kind, sj, out, {d.sz[0], d.sz[1], d.sz[2]}, g->seed, ST_TRIS_PART}; StGot z = {"", "", ""};
        free(b); b = NULL; key[0] = 0;
        if (!shape_make(&f, &z) || !(b = stu_slurp(out, &n)) || !stu_glb_check((const uint8_t *)b, n, ST_TRIS_PART, &q)) { free(b); sj_free(spec); free(sp.p); return -1; }
    }
    sj_set(cache, id, sj_str(key)); sb_f(js, "Studio.parts[\"%s\"]=\"", id); sb_b64(js, b, n); sb_s(js, "\";\n");
    free(b); sj_free(spec); free(sp.p);
    return q.tris;
}

static StJ *stu_load(const char *path, char *err, size_t cap) {
    size_t n; char *t = stu_slurp(path, &n); if (!t) return NULL;
    StJ *j = sj_parse(t, n, err, cap); free(t);
    if (j && j->t != SJ_OBJ) { snprintf(err, cap, "it is not an object"); sj_free(j); j = NULL; }
    return j;
}

/* ---- sons ---- */
static const char ST_EVENTS[] = "|music|jump|collect|key|open|hurt|attack|hit|defeat|heal|boost|won|lost|";
/* WAV do formato comum: PCM 16 bits, mono, 44100 Hz, com som e sem estourar; devolve NULL ou o que esta errado */
static const char *stu_wav_check(const uint8_t *b, size_t n) {
    if (n < 46 || memcmp(b, "RIFF", 4) || memcmp(b + 8, "WAVE", 4)) return "it is not a WAV file";
    int fmt = 0; for (size_t p = 12; p + 8 <= n; ) {
        const size_t l = sg_u32(b + p + 4); if (l > n - p - 8) return "a chunk is cut";
        if (!memcmp(b + p, "fmt ", 4) && l >= 16) { const uint8_t *q = b + p + 8; if (q[0] != 1 || q[2] != 1 || sg_u32(q + 4) != 44100 || q[14] != 16) return "it must be PCM, 16 bit, mono, 44100 Hz"; fmt = 1; }
        if (!memcmp(b + p, "data", 4)) {
            int top = 0; for (size_t i = 0; i + 1 < l; i += 2) { const int v = abs((int16_t)(b[p + 8 + i] | b[p + 9 + i] << 8)); if (v > top) top = v; }
            return !fmt ? "the format comes after the data" : top < 64 ? "it is silent" : top > 29300 ? "its peak is above -1 dBFS" : NULL;
        }
        p += 8 + l + (l & 1);
    }
    return "it has no data";
}
static void stu_sounds(const char *dir, const StGame *g, StB *js, StSay *s, int *n) {      /* sem modulo de som, ou se falhar, ficam as notas de runtime/sound.js */
    sb_s(js, "Studio.sounds={};\n");
    if (g->sounds && g->sounds->t != SJ_OBJ) { ss_bad(s, "write sounds keyed by event, for example {\"collect\":{\"kind\":\"...\"}}", "sounds must be an object keyed by event"); return; }
    for (const StJ *c = g->sounds ? g->sounds->kid : NULL; c; c = c->next) {
        char q[64], rel[64], nx[200]; snprintf(q, sizeof q, "|%.40s|", c->k); StGot got = {"", "", ""}; StB sp = {0}; sj_write(&sp, c, -1);
        const char *kind = sj_s(c, "kind", ""); const StMaker *m = stu_maker(kind); size_t len = 0; char *b = NULL;
        if (!strstr(ST_EVENTS, q)) ss_bad(s, "use music, jump, collect, key, open, hurt, attack, hit, defeat, heal, boost, won or lost", "sounds.%.40s is not an event", c->k);
        else if (!m) { snprintf(nx, sizeof nx, "use a sound kind from Studio(op=\"catalog\"), or remove sounds.%.20s with null", c->k); ss_bad(s, nx, "sounds.%.20s.kind \"%.40s\" does not exist in this build", c->k, kind); }
        else {
            snprintf(rel, sizeof rel, "sounds/%.20s.wav", c->k); mkdir(stu_path(dir, "sounds"), 0777); char out[4500]; snprintf(out, sizeof out, "%s", stu_path(dir, rel));
            const StAsk a = {c->k, kind, sp.p, out, {0, 0, 0}, g->seed, 0}; const char *bad = m->fn(&a, &got) ? (b = stu_slurp(out, &len)) ? stu_wav_check((const uint8_t *)b, len) : "the maker wrote no file" : got.error[0] ? got.error : "it could not be made";
            if (bad) { snprintf(nx, sizeof nx, "%.150s", got.next[0] ? got.next : "use another kind of sound"); ss_bad(s, nx, "sounds.%.20s: %.250s", c->k, bad); }
            else { sb_f(js, "Studio.sounds[\"%s\"]=\"", c->k); sb_b64(js, b, len); sb_s(js, "\";\n"); (*n)++; }
        }
        free(b); free(sp.p);
    }
}

/* ---- regras e fases em data/game.js ---- */
static void stu_ids(StB *b, const StGame *g, uint32_t m) { int k = 0; sb_s(b, "["); for (int i = 0; i < g->n; i++) if (m >> i & 1) sb_f(b, "%s%d", k++ ? "," : "", i); sb_s(b, "]"); }
static void stu_rules(StB *b, const StGame *g) {
    sb_f(b, "{\"side\":%s,\"seed\":%u,\"time\":%g,\"player\":{\"speed\":%g,\"jump\":%g,\"health\":%g,\"attack\":\"%s\"},\"things\":[", g->kind == SK_PLAT ? "true" : "false", (unsigned)g->seed, g->limit, g->speed, g->jump, g->health, ST_ATT[g->attack]);
    for (int i = 0; i < g->n; i++) sb_f(b, "%s{\"id\":\"%s\",\"role\":\"%s\",\"move\":\"%s\",\"speed\":%g,\"amount\":%g,\"health\":%g,\"needs\":\"%s\"}", i ? "," : "", g->th[i].id, ST_ROLE[g->th[i].role], ST_MOVE[g->th[i].move], g->th[i].speed, g->th[i].amount, g->th[i].health, g->th[i].needs);
    sb_s(b, "],\"win\":{\"collect\":"); stu_ids(b, g, g->collect); sb_s(b, ",\"defeat\":"); stu_ids(b, g, g->defeat); sb_f(b, ",\"reach\":%d,\"survive\":%g}", g->reach, g->survive);
}
static void stu_color_of(StB *b, const StGame *g) {      /* sem cores pedidas: uma familia de cor tirada da semente */
    static const char *const P[][3] = {{"#5b6b8c", "#2b3348", "#141a2c"}, {"#7a5c48", "#3a2c26", "#1c1418"}, {"#4f7a62", "#26382f", "#101c1c"}, {"#76588c", "#352a44", "#181226"}, {"#8a7a4a", "#403a2a", "#1c1a14"}};
    uint64_t r = g->seed; const int k = stu_ri(&r, 5);
    sb_f(b, ",\"colors\":{\"wall\":\"%s\",\"floor\":\"%s\",\"sky\":\"%s\"},\"title\":", sj_s(g->colors, "wall", P[k][0]), sj_s(g->colors, "floor", P[k][1]), sj_s(g->colors, "sky", P[k][2])); sj_quote(b, g->title); sb_s(b, "}");
}
static void stu_level_js(StB *b, const StLevel *L, const StTune *t) {
    sb_f(b, "{\"w\":%d,\"h\":%d,\"pace\":%g,\"start\":[%d,%d],\"rows\":[", L->w, L->h, t->speed, L->sx, L->sy);
    for (int y = 0; y < L->h; y++) { sb_s(b, y ? ",\"" : "\""); sb_add(b, L->c + (size_t)y * (size_t)L->w, (size_t)L->w); sb_s(b, "\""); }
    sb_s(b, "],\"things\":["); for (int i = 0; i < L->nt; i++) sb_f(b, "%s{\"t\":%d,\"x\":%d,\"y\":%d}", i ? "," : "", L->t[i].th, L->t[i].x, L->t[i].y);
    sb_s(b, "]}");
}
typedef struct { StTune tu, good; int has_good, mapped, dir, tries, done, accepted, secs; char *js; double win[3], step_us; StJ *inputs; } StLv;
static const StJ *stu_map_of(const StGame *g, int i) { char k[8]; snprintf(k, sizeof k, "%d", (i + 1) % 1000); return sj_get(g->maps, k); }
/* fase feita por um modulo: {"kind":"level",...} em maps; o arquivo traz w, h, rows, start e things com o nome de cada coisa */
static int lv_made(const char *dir, const StGame *g, int idx, const StJ *m, StLevel *L) {
    const char *kind = sj_s(m, "kind", ""); const StMaker *k = stu_maker(kind); StB sp = {0}; StGot got = {"", "", ""}; char rel[60], out[4500], er[200] = "it cannot be read"; int ok = 0; StJ *j = NULL;
    snprintf(L->next, sizeof L->next, "remove maps.%d with null to use a generated level", idx + 1);
    if (!k) { snprintf(L->err, sizeof L->err, "maps.%d.kind \"%.40s\" does not exist in this build", idx + 1, kind); return 0; }
    snprintf(rel, sizeof rel, ".katana/studio/level-%d.json", idx + 1); snprintf(out, sizeof out, "%s", stu_path(dir, rel)); sj_write(&sp, m, -1); stu_save(out, "{}", 2);
    const StAsk a = {"level", kind, sp.p, out, {g->w, 0, g->h}, g->seed + (uint64_t)idx, 0};
    if (!k->fn(&a, &got)) { snprintf(L->err, sizeof L->err, "maps.%d: %.250s", idx + 1, got.error); if (got.next[0]) snprintf(L->next, sizeof L->next, "%.190s", got.next); goto end; }
    j = stu_load(out, er, sizeof er); const StJ *r = sj_get(j, "rows"), *st = sj_get(j, "start"), *th = sj_get(j, "things"); StJ *plain = sj_new(SJ_ARR); int y = 0;
    if (!r || r->t != SJ_ARR || !sj_at(st, 0) || !sj_at(st, 1) || !th || th->t != SJ_ARR) { snprintf(L->err, sizeof L->err, "maps.%d: the level of \"%.40s\" is not valid: %.120s", idx + 1, kind, j ? "it needs rows, start and things" : er); sj_free(plain); goto end; }
    for (const StJ *c = r->kid; c; c = c->next, y++) {      /* so paredes e o comeco; as coisas entram pelo nome */
        StJ *t = sj_str(c->t == SJ_STR ? c->s : ""); for (char *q = t->s; *q; q++) *q = *q == '#' ? '#' : q - t->s == (long)sj_at(st, 0)->n && y == (int)sj_at(st, 1)->n ? 'P' : '.';
        sj_push(plain, t);
    }
    for (const StJ *c = th->kid; c; c = c->next) {
        const char *id = sj_s(c, "id", "?"); const int i = ss_find(g, id), x = (int)sj_d(c, "x", -1), yy = (int)sj_d(c, "y", -1); StJ *row = (StJ *)sj_at(plain, yy);
        if (i < 0) { snprintf(L->err, sizeof L->err, "maps.%d: the level has a thing \"%.40s\" that the game does not have", idx + 1, id); snprintf(L->next, sizeof L->next, "add \"%.40s\" to things with its role", id); sj_free(plain); goto end; }
        if (!row || x < 0 || x >= (int)strlen(row->s) || row->s[x] != '.') { snprintf(L->err, sizeof L->err, "maps.%d: the level puts %.40s at column %d row %d, which is not empty", idx + 1, id, x + 1, yy + 1); sj_free(plain); goto end; }
        row->s[x] = g->th[i].sym;
    }
    ok = lv_map(g, idx, plain, L); sj_free(plain);
end:
    sj_free(j); free(sp.p); return ok;
}
static int stu_make_level(const char *dir, const StGame *g, int i, StLv *v, StSay *s) {
    StLevel L = {0}; const StJ *m = stu_map_of(g, i); v->mapped = m != NULL;
    const int ok = m && m->t == SJ_OBJ ? lv_made(dir, g, i, m, &L) : m ? lv_map(g, i, m, &L) : lv_generate(g, i, &v->tu, &L);
    if (!ok) ss_bad(s, L.next, "%s", L.err); else { StB b = {0}; stu_level_js(&b, &L, &v->tu); free(v->js); v->js = b.p; }
    lv_free_level(&L); return ok;
}
static int stu_write_game(const char *dir, const StGame *g, const StLv *v) {
    StB b = {0}; sb_s(&b, "Studio.game="); stu_rules(&b, g); stu_color_of(&b, g); sb_s(&b, ";\nStudio.levels=[\n");
    for (int i = 0; i < g->levels; i++) { sb_s(&b, v[i].js); sb_s(&b, i + 1 < g->levels ? ",\n" : "\n"); }
    sb_s(&b, "];\n"); const int ok = stu_save(stu_path(dir, "data/game.js"), b.p, b.n); free(b.p); return ok;
}
static int stu_danger(const StGame *g) { for (int i = 0; i < g->n; i++) if ((g->th[i].role == SR_ENEMY || g->th[i].role == SR_HAZARD) && g->th[i].count && g->th[i].amount > 0) return 1; return 0; }

/* ---- outros programas (node, navegador) ---- */
static int stu_has(const char *prog) { char c[200]; snprintf(c, sizeof c, "command -v %s >/dev/null 2>&1", prog); return system(c) == 0; }
static char *stu_run(const char *cmd, int *rc) {      /* saida do comando, em memoria nova */
    FILE *f = popen(cmd, "r"); if (!f) return NULL;
    StB b = {0}; char t[8192]; size_t k; sb_add(&b, "", 0); while ((k = fread(t, 1, sizeof t, f)) > 0) if (b.n < (size_t)16 << 20) sb_add(&b, t, k);
    const int st = pclose(f); *rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128; return b.p;
}
static int stu_quote_sh(const char *s, char *o, size_t cap) {
    size_t n = 0; if (cap < 3) return 0;
    o[n++] = '\''; for (; *s; s++) { if (n + 6 > cap) return 0; if (*s == '\'') { memcpy(o + n, "'\\''", 4); n += 4; } else o[n++] = *s; }
    o[n++] = '\''; o[n] = 0; return 1;
}

/* ---- estado em disco ---- */
typedef struct { const char *stage, *rules, *played, *error, *next; int ok, rounds, nlv; const StLv *lv; const StJ *parts; } StState;
static void stu_state(const char *dir, const StState *w) {
    #define ST_OR(x) sj_str((x) ? (x) : "")
    StJ *j = sj_new(SJ_OBJ); sj_set(j, "format", sj_num(ST_FORMAT)); sj_set(j, "stage", sj_str(w->stage)); sj_set(j, "ok", sj_bool(w->ok)); sj_set(j, "rounds", sj_num(w->rounds)); sj_set(j, "rules", ST_OR(w->rules));
    sj_set(j, "error", ST_OR(w->error)); sj_set(j, "next", ST_OR(w->next)); sj_set(j, "played", ST_OR(w->played)); if (w->parts) sj_set(j, "parts", sj_copy(w->parts));
    #undef ST_OR
    StJ *a = sj_new(SJ_ARR);
    for (int i = 0; w->lv && i < w->nlv; i++) { StJ *o = sj_new(SJ_OBJ); sj_set(o, "seed_add", sj_num(w->lv[i].tu.seed_add)); sj_set(o, "speed", sj_num(w->lv[i].tu.speed)); sj_set(o, "enemies", sj_num(w->lv[i].tu.enemies)); sj_push(a, o); }
    sj_set(j, "tune", a); StB b = {0}; sj_write(&b, j, 0); sb_s(&b, "\n"); stu_save(stu_path(dir, ".katana/studio/state.json"), b.p, b.n); free(b.p); sj_free(j);
}
