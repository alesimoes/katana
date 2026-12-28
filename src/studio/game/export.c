/* ---------- studio/game/export.c: grava o jogo pronto, para o navegador (sobre o esqueleto de data/game/web) ou para o Godot 4 ----------
 * Os textos das mecanicas moram em data/studio/game e entram no binario por tools/gengameplay.sh. */
#if defined(__has_include)
#if __has_include("studio/game/files.inc")
#include "studio/game/files.inc"
#define GK_HAVE_FILES 1
#endif
#endif
#ifndef GK_HAVE_FILES
static const struct { const char *path, *b64; } GK_FILES[] = {{0, 0}};
#endif
#ifdef _WIN32
#include <direct.h>
#define GK_MKDIR(p) _mkdir(p)
#else
#include <sys/stat.h>
#define GK_MKDIR(p) mkdir(p, 0777)
#endif
static const char *const GK_MODULES[] = {"core", "control", "combat", "items", "economy", "progress", "puzzle", "story", "save", "camera", "nav", "ai", "sense", "crowd", "brain", "world", "net"};
#define GK_NMOD (int)(sizeof GK_MODULES / sizeof *GK_MODULES)

static char *gk_text(GkA *a, const char *path) {      /* arquivo embutido, ou NULL */
    for (int i = 0; GK_FILES[i].path; i++) if (!strcmp(GK_FILES[i].path, path)) {
        const char *s = GK_FILES[i].b64; char *o = gk_new(a, strlen(s) / 4 * 3 + 4); size_t k = 0; uint32_t acc = 0; int bits = 0;
        for (; *s && *s != '='; s++) { const char c = *s; const int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : 63; acc = acc << 6 | (uint32_t)v; bits += 6; if (bits >= 8) { bits -= 8; o[k++] = (char)(acc >> bits & 255); } }
        o[k] = 0; return o;
    }
    return NULL;
}
static const char *gk_brains_text(void) { static GkA a; static const char *t; if (!t) t = gk_text(&a, "presets/brains.json"); return t ? t : ""; }
static char *gk_swap(GkA *a, const char *t, const char *from, const char *to) {
    GkS s = {0}; const size_t l = strlen(from); gks_put(&s, "", 0);
    for (const char *m; (m = strstr(t, from)); t = m + l) { gks_put(&s, t, (size_t)(m - t)); gks_put(&s, to, strlen(to)); }
    gks_put(&s, t, strlen(t)); char *o = gk_dup(a, s.p, s.n); free(s.p); return o;
}
static char *gk_read(GkA *a, const char *path) {
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    GkS s = {0}; char b[8192]; size_t n; gks_put(&s, "", 0); while ((n = fread(b, 1, sizeof b, f)) > 0 && s.n < 4u << 20) gks_put(&s, b, n);
    fclose(f); char *o = gk_dup(a, s.p, s.n); free(s.p); return o;
}
static int gk_write(const char *path, const char *t, size_t n) {      /* cria as pastas; grava ao lado e troca, para nao deixar arquivo pela metade */
    char d[4400], tmp[4420]; if (strlen(path) >= sizeof d) return 0;
    snprintf(d, sizeof d, "%s", path); for (char *c = d + 1; *c; c++) if (*c == '/') { *c = 0; GK_MKDIR(d); *c = '/'; }
    snprintf(tmp, sizeof tmp, "%s.tmp", path); FILE *f = fopen(tmp, "wb"); if (!f) return 0;
    const int ok = fwrite(t, 1, n, f) == n; if (fclose(f) != 0 || !ok) { remove(tmp); return 0; }
#ifdef _WIN32
    remove(path);
#endif
    return rename(tmp, path) == 0;
}

/* texto livre -> descricao: o tipo de jogo e as mecanicas cujas palavras aparecem. Sem modelo: e um ponto de partida que o modelo depois edita */
static int gk_words(const GkJ *w, const char *low) { for (const GkJ *k = w ? w->kid : NULL; k; k = k->next) { const char *m = low; while ((m = strstr(m, k->s))) { if (m == low || !isalnum((unsigned char)m[-1])) return 1; m++; } } return 0; }
static GkJ *gk_about(GkCtx *x, const char *text, GkS *said) {
    char low[2000], e[200]; size_t n = 0;
    for (const unsigned char *c = (const unsigned char *)text; *c && n < sizeof low - 1; c++) {      /* minusculas, sem acento (UTF-8, faixa C3) */
        if (*c == 0xC3 && c[1]) { static const char F[] = "aaaaaaaceeeeiiiidnooooo ouuuuy  aaaaaaaceeeeiiiidnooooo ouuuuy y"; c++; low[n++] = *c >= 0x80 && *c < 0xC0 ? F[*c - 0x80] : ' '; } else low[n++] = (char)tolower(*c);
    }
    low[n] = 0; const char *src = gk_text(&x->a, "presets/about.json"); GkJ *ab = src ? gkj_parse(&x->a, src, e, sizeof e) : NULL; if (!ab) { gk_fail(x, "build with build.sh", "the presets are missing in this build%s%s", src ? ": " : "", src ? e : ""); return NULL; }
    const GkJ *kinds = gkj_get(ab, "kinds"), *parts = gkj_get(ab, "parts"), *kind = NULL; GkJ *g; int use[64] = {0}, i = 0;
    for (const GkJ *k = kinds->kid; k && !kind; k = k->next) if (!strcmp(gk_str(k, "kind", ""), low) || gk_words(gkj_get(k, "words"), low)) kind = k;
    if (!kind) kind = kinds->last;      /* sem pista do tipo: salas */
    g = gkj_copy(&x->a, gkj_get(kind, "game")); const char *kn = gk_str(kind, "kind", ""); gks_f(said, "%s", kn);
    if (strcmp(kn, "puzzle")) {
        for (const GkJ *p = parts->kid; p; p = p->next, i++) if (gk_words(gkj_get(p, "words"), low)) { use[i] = 1; const GkJ *w = gkj_get(p, "with"); int j = 0; for (const GkJ *q = parts->kid; w && q; q = q->next, j++) if (!strcmp(gk_str(q, "name", ""), w->kid->s)) use[j] = 1; }
        i = 0; for (const GkJ *p = parts->kid; p; p = p->next, i++) if (use[i]) { g = gkj_merge(&x->a, g, gkj_get(p, "game")); gks_f(said, ", %s", gk_str(p, "name", "")); }
        if (strstr(low, "facil") || strstr(low, "easy")) gkj_sets(&x->a, g, "difficulty", "easy"); else if (strstr(low, "dificil") || strstr(low, "hard")) gkj_sets(&x->a, g, "difficulty", "hard");
    }
    return g;
}

/* a descricao inteira: regras, fases provadas e duelos simulados. levels = lista pronta para exportar; report = uma linha por coisa feita */
typedef struct { GkJ *in, *def, *levels, *balance; GkS report; } GkMade;
static int gk_levels(GkCtx *x, const GkJ *in, const GkJ *def, GkMade *m) {
    const int n = (int)gk_get(x, in, "game", "levels", 1, 1, 40); const uint32_t seed = (uint32_t)gk_get(x, in, "game", "seed", 1, 0, 4294967295.0); if (x->error[0]) return 0;
    m->levels = gkj_new(&x->a, 'a');
    for (int i = 0; i < n; i++) {
        GkLevel *l = calloc(1, sizeof *l); GkKind k[80]; int nk = 0, tries = 0; GkRuns r = {0}; GkProof pf; memset(&pf, 0, sizeof pf); if (!l) abort();
        const int ok = gk_level(x, in, def, i, seed, l, k, &nk, &r, &pf, &tries);
        if (ok) {
            gkj_put(m->levels, NULL, gk_level_json(&x->a, l, k, &r, gk_str(def, "kind", ""), seed), &x->a);
            if (r.len) { int st = 0; for (int q = 0; q < r.len; q++) st += r.n[q]; gks_f(&m->report, "level %d: %dx%d, %d things, can be finished: proof of %.1f s", i + 1, l->w, l->h, l->n, st / 60.0); if (pf.pushes) gks_f(&m->report, " and %d pushes", pf.pushes); gks_f(&m->report, " (try %d)\n", tries ? tries : 1); }
            else gks_f(&m->report, "level %d: %dx%d, %d things, no goal to reach, so there is no proof\n", i + 1, l->w, l->h, l->n);
            if (pf.dead > 0) gks_f(&m->report, "warning: level %d: suspected place without a way back at [%d, %d]\n", i + 1, pf.dx, pf.dy);
        }
        gk_level_free(l); free(l); gk_runs_free(&r); if (!ok) return 0;
    }
    return 1;
}
static int gk_build(GkCtx *x, const GkJ *in, GkMade *m) {
    memset(m, 0, sizeof *m); gks_put(&m->report, "", 0); m->in = gkj_copy(&x->a, in);
    if (!(m->def = gk_compile(x, m->in)) || !gk_levels(x, m->in, m->def, m)) return 0;
    if (strcmp(gk_str(m->def, "view", ""), "grid")) {
        m->balance = gk_balance(x, m->in, m->def, m->levels, 400, (uint32_t)gk_get(x, in, "game", "seed", 1, 0, 4294967295.0));
        for (const GkJ *q = gkj_get(m->balance, "warnings")->kid; q; q = q->next) gks_f(&m->report, "warning: %s\n", q->s);
    }
    if (x->warn.n) { gks_put(&m->report, x->warn.p, x->warn.n); x->warn.n = 0; x->nwarn = 0; }
    return 1;
}
/* mecanicas, regras e fases num arquivo .js so */
static int gk_bundle(GkCtx *x, const GkMade *m, GkS *s) {
    for (int i = 0; i < GK_NMOD; i++) { char n[60]; snprintf(n, sizeof n, "js/%s.js", GK_MODULES[i]); const char *t = gk_text(&x->a, n); if (!t) return gk_fail(x, "build with build.sh", "%s is missing in this build", n); gks_put(s, t, strlen(t)); }
    gks_f(s, "Mech.RULES = "); gkj_write(s, m->def, 0); gks_f(s, ";\nMech.LEVELS = "); gkj_write(s, m->levels, 0); gks_f(s, ";\nif (typeof module !== \"undefined\") module.exports = Mech;\n"); return 1;
}
/* dificuldade medida jogando: playtest.js no node, com as regras e o mapa de verdade (tambem para o Godot: as regras sao as mesmas).
 * Fora da faixa, ajusta vida e forca dos inimigos em game.json, a nao ser que ele diga "balance": "done" ou "off". */
static int gk_playtest(GkCtx *x, GkMade *m, const char *dir) {
    const char *mode = gk_str(m->in, "balance", "auto"); if (!strcmp(mode, "off") || !strcmp(gk_str(m->def, "view", ""), "grid")) return 1;
#ifdef _WIN32
    (void)dir; gks_f(&m->report, "balance: not played on this system\n"); return 1;
#else
    char base[4200], b[4300], t[4300], cmd[9400]; snprintf(base, sizeof base, "%s/.katana/playtest", dir); if (strchr(base, '\'')) return 1;
    snprintf(b, sizeof b, "%s/game.js", base); snprintf(t, sizeof t, "%s/playtest.js", base); GkS s = {0}; const char *pt = gk_text(&x->a, "web/playtest.js");
    if (!pt || !gk_bundle(x, m, &s) || !gk_write(b, s.p, s.n) || !gk_write(t, pt, strlen(pt))) { free(s.p); return gk_fail(x, "check the folder", "cannot write in %.200s", base); }
    s.n = 0; s.p[0] = 0; snprintf(cmd, sizeof cmd, "KATANA_GAME=\"$(cd '%s' && pwd)/game.js\" node '%s' --json --runs 10 --steps 600 --cpu 45%s 2>/dev/null", base, t, !strcmp(mode, "auto") ? " --tune" : "");
    FILE *f = popen(cmd, "r"); if (f) { char q[4096]; size_t n; while ((n = fread(q, 1, sizeof q, f)) > 0) gks_put(&s, q, n); pclose(f); }
    remove(b); remove(t); remove(base); snprintf(b, sizeof b, "%s/.katana", dir); remove(b);      /* remove so apaga pasta vazia */
    char e[200]; const int late = s.n && strstr(s.p, "stopped by --cpu") != NULL; const GkJ *o = s.n && !late ? gkj_parse(&x->a, s.p, e, sizeof e) : NULL; free(s.p);
    if (late) { gks_f(&m->report, "balance: not measured, it takes more than 45 s of processor; run `node playtest.js --tune` in the game folder and put the change it prints in game.json\n"); return 1; }
    if (!o || !gkj_get(o, "average")) { gks_f(&m->report, "balance: not measured (it needs node); run `node playtest.js --tune` in a browser game\n"); return 1; }
    const GkJ *band = gkj_get(o, "band"), *p = gkj_get(o, "patch"); const double av = gkj_get(o, "average")->d; if (av < 0) { gks_f(&m->report, "balance: not measured, the time ended\n"); return 1; }
    gks_f(&m->report, "balance (10 games by each simulated player): wins careful %g%%, average %g%%, careless %g%%; wanted for average %g to %g%%\n", gkj_get(o, "careful")->d, av, gkj_get(o, "careless")->d, band->kid->d, band->last->d);
    if (!p) return 1;
    const double got = gkj_get(o, "reached")->d; if (gkj_get(o, "factor")->d == 100) { gks_f(&m->report, "warning: balance: no strength of the enemies gets closer to that; change their number, lives or healing\n"); return 1; }
    GkS w = {0}; gkj_write(&w, p, -1); gks_f(&m->report, "balance: enemies at %g%%, average player now wins %g%%. Changed in game.json: ", gkj_get(o, "factor")->d, got); gks_put(&m->report, w.p, w.n < 700 ? w.n : 700); gks_put(&m->report, "\n", 1); free(w.p);
    if (got < band->kid->d || got > band->last->d) gks_f(&m->report, "warning: balance is still outside the wanted range; change the number of enemies, lives or healing\n");
    m->in = gkj_merge(&x->a, m->in, p); gkj_sets(&x->a, m->in, "balance", "done"); m->def = gk_compile(x, m->in); return m->def != NULL;
#endif
}

static const char GK_NOTE[] = "generated from game.json by katana; do not edit";
static int gk_put_file(GkS *rep, const char *dir, const char *name, const char *t, int generated) {      /* o que o autor pode ter mudado nao e regravado */
    char p[4400]; snprintf(p, sizeof p, "%s/%s", dir, name); FILE *f = generated ? NULL : fopen(p, "rb");
    if (f) { fclose(f); gks_f(rep, "kept %s\n", p); return 1; }
    if (!gk_write(p, t, strlen(t))) { gks_f(rep, "error: cannot write %s: %s\n", p, strerror(errno)); return 0; }
    gks_f(rep, "wrote %s\n", p); return 1;
}
/* a pasta esta vazia de jogo, ou ja e um jogo destas mecanicas? */
static int gk_can_export(GkCtx *x, const char *dir, const char *engine) {
    const int godot = !strcmp(engine, "godot"); char p[4400];
    if (!godot && strcmp(engine, "web")) return gk_fail(x, "use web or godot", "engine: \"%.40s\" has no ready mechanics", engine);
    if (!GK_FILES[0].path) return gk_fail(x, "build with build.sh", "this build has no mechanics files");
    snprintf(p, sizeof p, "%s/%s", dir, godot ? "data/rules.json" : "src/rules.js"); FILE *f = fopen(p, "rb"); const int again = f != NULL; if (f) fclose(f);
    snprintf(p, sizeof p, "%s/%s", dir, godot ? "project.godot" : "index.html"); f = fopen(p, "rb"); if (f) { fclose(f); if (!again) return gk_fail(x, "give an empty folder", "%.200s already has another game", dir); }
    return 1;
}
/* grava a pasta do jogo; engine = "web" ou "godot". Numa pasta que ja e deste tipo, so refaz o que e gerado */
static int gk_export(GkCtx *x, GkMade *m, const char *dir, const char *engine, GkS *rep) {
    GkA *a = &x->a; const int godot = !strcmp(engine, "godot"); char p[4400], n[200], t2[200]; int ok = 1; GkS s = {0}; const char *title = gk_str(m->def, "title", "Game");
    for (int i = 0; i < GK_NMOD; i++) { snprintf(n, sizeof n, godot ? "gd/%s.gd" : "js/%s.js", GK_MODULES[i]); snprintf(t2, sizeof t2, godot ? "scripts/mech/%s.gd" : "src/mech/%s.js", GK_MODULES[i]); const char *t = gk_text(a, n); if (!t) return gk_fail(x, "build with build.sh", "%s is missing in this build", n); snprintf(p, sizeof p, "%s/%s", dir, t2); if (!gk_write(p, t, strlen(t))) return gk_fail(x, "check the folder", "cannot write %.200s", p); }
    gks_f(rep, "wrote %s/%s (%d mechanics)\n", dir, godot ? "scripts/mech" : "src/mech", GK_NMOD);
    if (godot) { gkj_write(&s, m->def, 0); gks_put(&s, "\n", 1); ok &= gk_put_file(rep, dir, "data/rules.json", s.p, 1); s.n = 0; gks_put(&s, "[\n", 2); } else { gks_f(&s, "// %s\nMech.RULES = ", GK_NOTE); gkj_write(&s, m->def, 0); gks_put(&s, ";\n", 2); ok &= gk_put_file(rep, dir, "src/rules.js", s.p, 1); s.n = 0; gks_f(&s, "// %s. proof: the keys that finish the level, [mask, steps]\nMech.LEVELS = [\n", GK_NOTE); }
    for (const GkJ *l = m->levels->kid; l; l = l->next) {
        gks_put(&s, "{", 1);
        for (const GkJ *k = l->kid; k; k = k->next) { gks_quote(&s, k->key); gks_put(&s, ": ", 2); if (!strcmp(k->key, "rows")) { gks_put(&s, "[\n", 2); for (const GkJ *r = k->kid; r; r = r->next) { gks_put(&s, "  ", 2); gks_quote(&s, r->s); gks_put(&s, r->next ? ",\n" : "]", r->next ? 2 : 1); } } else gkj_write(&s, k, -1); if (k->next) gks_put(&s, k->next && (!strcmp(k->key, "h") || !strcmp(k->key, "rows") || !strcmp(k->key, "things") || !strcmp(k->key, "start")) ? ",\n" : ", ", 2); }
        gks_put(&s, l->next ? "},\n" : "}\n", l->next ? 3 : 2);
    }
    gks_f(&s, godot ? "]\n" : "];\n"); ok &= gk_put_file(rep, dir, godot ? "data/levels.json" : "src/levels.js", s.p, 1);
    s.n = 0; gkj_write(&s, m->in, 0); gks_put(&s, "\n", 1); ok &= gk_put_file(rep, dir, "game.json", s.p, 1);
    if (godot) {
        static const char *const F[][2] = {{"project.godot", "project.godot"}, {"main.tscn", "main.tscn"}, {"gitignore", ".gitignore"}, {"scripts/game.gd", "scripts/game.gd"}, {"scripts/main.gd", "scripts/main.gd"}, {"tests/run_tests.gd", "tests/run_tests.gd"}, {"KATANA.md", "KATANA.md"}};
        for (size_t i = 0; i < sizeof F / sizeof *F; i++) { snprintf(n, sizeof n, "godot/%s", F[i][0]); const char *t = gk_text(a, n); if (!t) return gk_fail(x, "build with build.sh", "%s is missing in this build", n); ok &= gk_put_file(rep, dir, F[i][1], gk_swap(a, t, "@@TITLE@@", title), 0); }
    } else {
        static const char *const F[][2] = {{"skeleton/src/input.js", "src/input.js"}, {"skeleton/src/sound.js", "src/sound.js"}, {"web/src/keys.js", "src/keys.js"}, {"web/src/logic.js", "src/logic.js"}, {"web/src/draw.js", "src/draw.js"}, {"web/src/main.js", "src/main.js"}, {"web/load.js", "load.js"}, {"web/tests.js", "tests.js"}, {"web/playtest.js", "playtest.js"}, {"web/KATANA.md", "KATANA.md"}, {"skeleton/index.html", "index.html"}};
        for (size_t i = 0; i < sizeof F / sizeof *F; i++) {
            char *t = gk_text(a, F[i][0]); if (!t) return gk_fail(x, "build with build.sh", "%s is missing in this build", F[i][0]);
            if (!strcmp(F[i][1], "index.html")) {      /* a mesma pagina do esqueleto, com as mecanicas antes das regras do jogo */
                static const char L[] = "<script src=\"src/logic.js\"></script>", S[] = "<script src=\"src/sound.js\"></script>"; s.n = 0;
                if (!strstr(t, L) || !strstr(t, S)) return gk_fail(x, "keep the script tags of data/game/web/index.html", "the browser skeleton changed: src/logic.js or src/sound.js not found");
                for (int q = 0; q < GK_NMOD; q++) gks_f(&s, "<script src=\"src/mech/%s.js\"></script>\n", GK_MODULES[q]);
                gks_f(&s, "<script src=\"src/rules.js\"></script>\n<script src=\"src/levels.js\"></script>\n%s", L); t = gk_swap(a, t, L, s.p); s.n = 0; gks_f(&s, "%s\n<script src=\"src/keys.js\"></script>", S); t = gk_swap(a, t, S, s.p);
            }
            ok &= gk_put_file(rep, dir, F[i][1], gk_swap(a, t, "@@TITLE@@", title), 0);
        }
    }
    free(s.p); return ok ? 1 : gk_fail(x, "check the folder and the free space", "some files could not be written");
}
