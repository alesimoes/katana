/* ---------- studio/guide/guide.c: o guia das ferramentas do estudio, para qualquer agente (docs/studio/guide.md) ----------
 * Uma fonte so, data/guide: about.md (o que e e as regras), index.md, recipes/<nome>.md e tools/<Ferramenta>.md, embutidos por tools/genguide.sh.
 * Daqui saem as instrucoes, os recursos, os prompts e a ferramenta StudioGuide do servidor MCP (encaixe "guide"), a skill studio-guide do modelo
 * local e `katana studio guide`. Quem pede diz onde esta (mcp, agent, shell) e quais ferramentas existem ali:
 *  - uma linha que cita ferramenta que nao existe ali some, com as chamadas dela; um passo numerado some inteiro e os outros sao renumerados;
 *  - uma linha que comeca com [mcp], [agent] ou [shell] (ou [mcp|shell]) so sai ali;
 *  - `> Ferramenta {json}` e uma chamada, escrita do jeito de cada lugar; `>> ` e a que o teste roda de verdade (tools/tooltest/studio_guide.sh). */
#if __has_include("studio/guide/files.inc")
#include "studio/guide/files.inc"
#else
static const StFile GD_FILES[] = {{0, 0}};
#endif
#define GD_MAX 160
typedef struct { char id[48], title[120], about[300], ask[400], group[40], needs[200]; int recipe; char *text; const char *body; } GdPage;      /* recipe: 1 receita, 0 ferramenta, -1 about e index */
typedef struct { int n; GdPage p[GD_MAX]; } GdBook;
typedef int (*GdHas)(const char *tool);
static int gd_table(const char *name) { const char *n, *d, *p, *r; for (int i = 0; ct_tool_info(i, &n, &d, &p, &r); i++) if (!strcmp(n, name)) return 1; return 0; }

static const char *gd_head(const char *t, const char *key, char *o, size_t cap) {      /* valor de `key:` no cabecalho; devolve o corpo */
    const size_t k = strlen(key); o[0] = 0; if (strncmp(t, "---\n", 4)) return t;
    for (const char *l = t + 4; *l; ) {
        const size_t n = strcspn(l, "\n"); if (n == 3 && !strncmp(l, "---", 3)) return l + 3 + (l[3] == '\n');
        if (n > k && !strncmp(l, key, k) && l[k] == ':') { const char *v = l + k + 1; while (*v == ' ') v++; snprintf(o, cap, "%.*s", (int)(l + n - v), v); }
        l += n + (l[n] == '\n');
    }
    return t;
}
static GdBook *gd_open(void) {
    GdBook *b = calloc(1, sizeof *b); if (!b) die("sem memoria");
    for (int i = 0; GD_FILES[i].path && b->n < GD_MAX; i++) {
        const char *f = GD_FILES[i].path, *s = strrchr(f, '/'); GdPage *p = &b->p[b->n++]; StB t = {0}; stu_unb64(&t, GD_FILES[i].b64);
        snprintf(p->id, sizeof p->id, "%.*s", (int)strcspn(s ? s + 1 : f, "."), s ? s + 1 : f); p->recipe = !s ? -1 : !strncmp(f, "recipes/", 8); p->text = t.p;
        gd_head(t.p, "title", p->title, sizeof p->title); gd_head(t.p, "ask", p->ask, sizeof p->ask); gd_head(t.p, "group", p->group, sizeof p->group); gd_head(t.p, "needs", p->needs, sizeof p->needs); p->body = gd_head(t.p, "for", p->about, sizeof p->about);
        if (!p->title[0]) snprintf(p->title, sizeof p->title, "%s", p->id);
    }
    return b;
}
static void gd_close(GdBook *b) { for (int i = 0; i < b->n; i++) free(b->p[i].text); free(b); }
/* a linha cita uma ferramenta que nao existe aqui? */
static int gd_missing(const char *l, size_t n, GdHas has) {
    for (size_t i = 0; i < n; ) {
        if (!isalpha((unsigned char)l[i])) { i++; continue; }
        size_t k = i; while (k < n && isalnum((unsigned char)l[k])) k++;
        char w[64]; snprintf(w, sizeof w, "%.*s", (int)(k - i), l + i); i = k;
        if (((!strncmp(w, "Studio", 6) || !strncmp(w, "Game", 4)) && isupper((unsigned char)w[strncmp(w, "Studio", 6) ? 4 : 6])) || !strcmp(w, "Studio") || !strcmp(w, "Render")) if (!has(w)) return 1;
    }
    return 0;
}
static int gd_on(const GdPage *p, GdHas has) { return p->recipe < 0 || (p->recipe ? !gd_missing(p->needs, strlen(p->needs), has) : has(p->id)); }
static void gd_call(StB *o, const char *c, size_t n, const char *where) {      /* c: Ferramenta {json} */
    const size_t k = strcspn(c, " {"); const char *j = c + k; while (*j == ' ') j++;
    const size_t m = n - (size_t)(j - c); sb_s(o, "   ");
    if (!strcmp(where, "shell")) { sb_f(o, "katana tool %.*s '", (int)k, c); for (size_t i = 0; i < m; i++) if (j[i] == '\'') sb_s(o, "'\\''"); else sb_add(o, j + i, 1); sb_s(o, "'\n"); return; }
    if (strcmp(where, "agent")) { sb_add(o, c, n); sb_s(o, "\n"); return; }
    char e[200]; StJ *v = sj_parse(j, m, e, sizeof e); sb_f(o, "%.*s(", (int)k, c);
    if (v && v->t == SJ_OBJ) { const char *p = j + 1; char key[80]; const char *x, *q; int f = 0; while ((q = mcp_member(p, key, sizeof key, &x))) { const char *z = mcp_skip(x); sb_f(o, "%s%s=%.*s", f++ ? ", " : "", key, (int)(z - x), x); p = q; } }
    sj_free(v); sb_s(o, ")\n");
}
static void gd_body(StB *o, const GdBook *b, const GdPage *p, const char *where, GdHas has);
static int gd_named(const char *list, const char *w, size_t n) { for (const char *q = list; *q; ) { q += strspn(q, ", "); const size_t k = strcspn(q, ","); if (k == n && !strncmp(q, w, n)) return 1; q += k; } return 0; }
static void gd_recipes(StB *o, const GdBook *b, GdHas has) { for (int i = 0; i < b->n; i++) if (b->p[i].recipe == 1 && gd_on(&b->p[i], has)) sb_f(o, "- `%s`: %s\n", b->p[i].id, b->p[i].about); }
/* as ferramentas por grupo, na ordem de order; um grupo que nao esta la vem no fim. O modelo local le so os nomes: a tabela dele ja tem as descricoes */
static void gd_tools(StB *o, const GdBook *b, const char *order, const char *where, GdHas has) {
    const int brief = !strcmp(where, "agent"); char g[600]; snprintf(g, sizeof g, "%s", order); for (int i = 0; i < b->n; i++) if (!b->p[i].recipe && !gd_named(g, b->p[i].group, strlen(b->p[i].group))) { const size_t n = strlen(g); snprintf(g + n, sizeof g - n, ",%s", b->p[i].group); }
    for (const char *q = g; *q; ) {
        q += strspn(q, ", "); const size_t k = strcspn(q, ","); int n = 0;
        for (int i = 0; k && i < b->n; i++) { const GdPage *p = &b->p[i]; if (p->recipe || strlen(p->group) != k || strncmp(p->group, q, k) || !gd_on(p, has)) continue;
            if (!n++) sb_f(o, brief ? "- %.*s: " : "\n%.*s\n", (int)k, q); else if (brief) sb_s(o, ", "); if (brief) sb_s(o, p->id); else sb_f(o, "- %s: %s\n", p->id, p->about); }
        if (n && brief) sb_s(o, "\n");
        q += k;
    }
}
static void gd_body(StB *o, const GdBook *b, const GdPage *p, const char *where, GdHas has) {
    int step = 0, skip = 0; char order[600]; gd_head(p->text, "groups", order, sizeof order); sb_add(o, "", 0);
    for (const char *l = p->body; *l; ) {
        const char *s = l; size_t n = strcspn(l, "\n"); l += n + (l[n] == '\n');
        const int call = *s == '>'; if (call && skip) continue;
        skip = 0;
        if (*s == '[' && islower((unsigned char)s[1])) { const char *e = memchr(s, ']', n); if (e) { char w[80], *sv = NULL; int in = 0; snprintf(w, sizeof w, "%.*s", (int)(e - s - 1), s + 1); for (char *t = strtok_r(w, "|", &sv); t; t = strtok_r(NULL, "|", &sv)) in |= !strcmp(t, where); if (!in) { skip = 1; continue; } e++; while (*e == ' ') e++; n -= (size_t)(e - s); s = e; } }
        if (n > 1 && s[0] == '{' && s[1] == '{') {
            if (!strncmp(s, "{{recipes}}", 11)) gd_recipes(o, b, has); else if (!strncmp(s, "{{tools}}", 9)) gd_tools(o, b, order, where, has);
            else for (int i = 0; i < b->n; i++) if (b->p[i].recipe < 0 && !strncmp(s + 2, b->p[i].id, strlen(b->p[i].id)) && &b->p[i] != p) gd_body(o, b, &b->p[i], where, has);
            continue;
        }
        if (gd_missing(s, n, has)) { skip = 1; continue; }
        if (call) { while (n && (*s == '>' || *s == ' ')) { s++; n--; } gd_call(o, s, n, where); continue; }
        size_t d = strspn(s, "0123456789"); if (d && d < 3 && s[d] == '.' && s[d + 1] == ' ') { sb_f(o, "%d", ++step); s += d; n -= d; }
        sb_add(o, s, n); sb_s(o, "\n");
    }
}
static void gd_page(StB *o, const GdBook *b, const GdPage *p, const char *where, GdHas has) {
    if (p->recipe >= 0) { sb_f(o, "# %s\n", p->recipe ? p->title : p->id); if (!p->recipe) sb_f(o, "For: %s\n", p->about); if (p->ask[0]) sb_f(o, "Asked like: %s\n", p->ask); }
    gd_body(o, b, p, where, has);
}
/* quantas palavras do pedido aparecem no nome, no uso e nos exemplos da pagina */
static int gd_score(const GdPage *p, const char *want) {
    char t[1200], *f = malloc(sizeof t * 2), *q = malloc(strlen(want) + 1), *sv = NULL; if (!f || !q) die("sem memoria"); int n = 0;
    f[0] = ' '; snprintf(t, sizeof t, "%s %s %s %s", p->id, p->title, p->about, p->ask); sh_fold(t, f + 1, ""); sh_fold(want, q, ""); const size_t l = strlen(f); f[l] = ' '; f[l + 1] = 0;
    for (char *w = strtok_r(q, " ", &sv); w; w = strtok_r(NULL, " ", &sv)) { char k[80]; if (strlen(w) < 3 || strstr(" para com uma the and for quero want como how que fazer faca crie make create ", (snprintf(k, sizeof k, " %.60s ", w), k))) continue; n += strstr(f, k) ? 3 : 0; if (strlen(w) > 4) { snprintf(k, sizeof k, " %.*s", (int)strlen(w) - 1, w); n += strstr(f, k) != NULL; } }
    free(f); free(q); return n;
}
static const GdPage *gd_find(const GdBook *b, const char *want, GdHas has) {
    char w[60], s[60]; snprintf(w, sizeof w, "%s", want); size_t n = strlen(w); while (n && isspace((unsigned char)w[n - 1])) w[--n] = 0;
    for (int k = 0; k < 2; k++) for (int i = 0; i < b->n; i++) { const GdPage *p = &b->p[i]; if (!gd_on(p, has)) continue; snprintf(s, sizeof s, "Studio%.50s", w); if (!strcasecmp(p->id, k ? s : w)) return p; }
    return NULL;
}
/* o texto de um topico: vazio = o indice, "about", uma receita, uma ferramenta, "all", ou o pedido em palavras (diz os topicos mais perto) */
static char *gd_text(const char *topic, const char *where, GdHas has) {
    if (!has) has = gd_table;
    GdBook *b = gd_open(); StB o = {0}; sb_add(&o, "", 0); const char *t = topic ? topic + strspn(topic, " \n\t") : "";
    const GdPage *p = gd_find(b, *t ? t : "index", has);
    if (p) gd_page(&o, b, p, where, has);
    else if (!strcasecmp(t, "all")) { for (int r = -1; r < 2; r++) for (int i = 0; i < b->n; i++) { const int k = r == 0 ? 1 : r == 1 ? 0 : -1; if (b->p[i].recipe != k || (k < 0 && strcmp(b->p[i].id, "index")) || !gd_on(&b->p[i], has)) continue; if (o.n) sb_s(&o, "\n"); gd_page(&o, b, &b->p[i], where, has); } }
    else if (b->n) {
        int used[GD_MAX] = {0}, n = 0;
        for (; n < 4; n++) { int best = -1, bs = 0; for (int i = 0; i < b->n; i++) if (b->p[i].recipe >= 0 && !used[i] && gd_on(&b->p[i], has)) { const int s = gd_score(&b->p[i], t); if (s > bs) { bs = s; best = i; } } if (best < 0) break; used[best] = 1; sb_f(&o, "%s- `%s`: %s\n", n ? "" : "Nearest topics of the guide, the best first:\n", b->p[best].id, b->p[best].about); }
        if (!n) { sb_f(&o, "error: the guide has no topic \"%.80s\". Recipes:\n", t); gd_recipes(&o, b, has); sb_s(&o, "Or the name of a tool. Without a topic: the index.\n"); }
    }
    gd_close(b); return o.p;
}
static int gd_topic(int i, GdHas has, ModTopic *t) {      /* receitas e depois ferramentas */
    if (!has) has = gd_table;
    GdBook *b = gd_open(); int ok = 0; for (int r = 1; r >= 0 && !ok; r--) for (int k = 0; k < b->n && !ok; k++) if (b->p[k].recipe == r && gd_on(&b->p[k], has) && i-- == 0) { snprintf(t->name, sizeof t->name, "%s", b->p[k].id); snprintf(t->title, sizeof t->title, "%s", b->p[k].title); snprintf(t->about, sizeof t->about, "%s", b->p[k].about); t->recipe = r; ok = 1; }
    gd_close(b); return ok;
}
static const ModGuide GD_GUIDE = {gd_text, gd_topic};

/* ---- a skill do modelo local: o indice curto, ou o topico que vem em args ---- */
static char *gd_skill(const char *args) {
    char *t = gd_text(args, "agent", NULL); StB o = {0}; sb_s(&o, "---\nname: studio-guide\nwhen: Which studio tool to use, and how, for anything 3D: objects, cars, people, cities, medieval places, games, sound, FiveM, Godot, Unreal\n---\n"); sb_s(&o, t); free(t); return o.p;
}
static char *gd_skill_index(void) { return gd_skill(NULL); }

/* ---- katana studio guide [topico] [--for mcp|agent|shell] [--write [PASTA]] ---- */
#define GD_A "<!-- katana studio guide: begin (written by the command; changes inside are lost) -->\n"
#define GD_Z "<!-- katana studio guide: end -->\n"
static int gd_main(int argc, char **argv) {
    char topic[400] = ""; const char *where = "shell", *dir = NULL;
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--for") && i + 1 < argc && stt_in("mcp|agent|shell", argv[i + 1])) where = argv[++i];
        else if (!strcmp(argv[i], "--write")) { dir = i + 1 < argc && argv[i + 1][0] != '-' ? argv[++i] : "."; }
        else if (argv[i][0] == '-') { fprintf(stderr, "usage: katana studio guide [topic, tool or a request in words] [--for shell|mcp|agent] [--write [FOLDER]]\n  topic all: everything. --write puts the guide in FOLDER/AGENTS.md, in a block of its own\n"); return 2; }
        else { const size_t n = strlen(topic); snprintf(topic + n, sizeof topic - n, "%s%s", n ? " " : "", argv[i]); }
    }
    char *t = gd_text(topic, where, NULL); if (!strncmp(t, "error", 5)) { fputs(t, stderr); free(t); return 1; }
    fputs(t, stdout); int rc = 0;
    if (dir) {      /* o que a pessoa escreveu no AGENTS.md fica: so o bloco entre as marcas e nosso */
        char p[4500]; snprintf(p, sizeof p, "%.4400s/AGENTS.md", dir); size_t n = 0; const int had = access(p, F_OK) == 0; char *old = had ? stu_slurp(p, &n) : NULL; StB o = {0}; sb_add(&o, "", 0);
        char *a = old ? strstr(old, GD_A) : NULL, *z = a ? strstr(a, GD_Z) : NULL;
        if ((had && !old) || (a && !z)) { fprintf(stderr, "error: %s was not changed: %s\n", p, old ? "the end mark of the guide is missing" : "it cannot be read"); rc = 1; }
        else {
            if (a) sb_add(&o, old, (size_t)(a - old)); else if (old) { sb_add(&o, old, n); sb_s(&o, n && old[n - 1] != '\n' ? "\n\n" : n ? "\n" : ""); }
            sb_s(&o, GD_A); sb_s(&o, t); sb_s(&o, GD_Z); if (z) sb_s(&o, z + strlen(GD_Z));
            rc = !stu_save(p, o.p, o.n); fprintf(stderr, rc ? "error: cannot write %s\n" : "guide written: %s\n", p); free(o.p);
        }
        free(old);
    }
    free(t); return rc;
}
