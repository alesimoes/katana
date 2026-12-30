/* ---------- studio/gen/chain.c: katana studio generate: o encadeamento inteiro com um pedido so (docs/studio/generate.md) ----------
 * origem -> classes -> subdivisao -> microrrelevo -> esqueleto e animacao -> niveis de distancia -> cabelo, sobrancelha e cilios -> conferencia -> imagens.
 * A origem, o cabelo, a conferencia do corpo e as imagens sao de outros modulos: rodam por `katana <comando>` noutro processo, e a etapa cujo
 * modulo falta ou esta desligado aparece como "pending". Nada e fingido: so conta como feito o que gravou arquivo. */
#ifndef SN_SELF
#define SN_SELF(o, n) sn_self(o, n)
static int sn_self(char *o, size_t cap) { const ssize_t n = readlink("/proc/self/exe", o, cap - 1); if (n <= 0) return 0; o[n] = 0; return 1; }
#endif
typedef struct { StB log, pend; int bad; } SnRep;
static void sn_say(SnRep *r, const char *step, const char *fmt, ...) { char t[900]; va_list a; va_start(a, fmt); vsnprintf(t, sizeof t, fmt, a); va_end(a); sb_f(&r->log, "%s: %s\n", step, t); if (isatty(2)) fprintf(stderr, "%s: %s\n", step, t); }      /* no terminal, o andamento aparece na hora */
static void sn_pend(SnRep *r, const char *step, const char *why) { sb_f(&r->pend, "pending: %s: %s\n", step, why); }
/* roda `katana a[0] a[1] ...` (NULL no fim); 1 = codigo 0. out: o que ele escreveu (free) */
static int sn_run(const char *const *a, char **out) {
    char self[1100]; StB c = {0}; int rc = -1, bad = !SN_SELF(self, sizeof self); size_t n = 0; *out = NULL;
    for (int i = -1; !bad && (i < 0 || a[i]); i++) { const char *w = i < 0 ? self : a[i]; const size_t q = strlen(w) * 4 + 8; char *s = xalloc(q, 1); if (!shq(w, s, q)) bad = 1; sb_f(&c, "%s%s", i < 0 ? "" : " ", s); free(s); }
    if (!bad) { sb_s(&c, " 2>&1 </dev/null"); *out = run_capture(c.p, 60000, &rc, &n); }
    free(c.p); return !bad && *out && rc == 0;
}
/* a linha que explica: a que comeca com `tag`, ou a ultima */
static void sn_line(const char *s, const char *tag, char *o, size_t cap) {
    const char *p = s ? strstr(s, tag) : NULL; if (!p && s) { const char *e = s + strlen(s); while (e > s && e[-1] == '\n') e--; p = e; while (p > s && p[-1] != '\n') p--; } snprintf(o, cap, "%.*s", p ? (int)strcspn(p, "\n") : 0, p ? p : "");
}
static int sn_has(const char *kind) { const StMaker *m = stu_maker(kind); return m && m->fn; }
static int sn_verb(const char *v) { const StMaker *m; for (int i = 0; (m = stu_part_at(i)) != NULL; i++) if (m->verb && !strcmp(m->verb, v)) return 1; return 0; }

/* ---- classe de cada material: a que veio no arquivo, senao o nome. Numa pessoa feita aqui, o que nao e pele, olho, dente ou couro e roupa ---- */
static const StClass *sn_class(const SiMat *M, int person) {
    char er[80], js[300]; snprintf(js, sizeof js, "{%s}", M->part); StJ *j = sj_parse(js, strlen(js), er, sizeof er);      /* part guarda so o miolo */ const StClass *c = stu_class(sj_s(j, "class", "")); sj_free(j); if (c) return c;
    c = stu_guess(M->name); return person && !strcmp(c->name, "other") ? stu_class("cloth") : c;
}
static const SrKind *sn_relief(const StClass *c, const char *name) {
    const char *n = c->name; return &SR_KINDS[!strcmp(n, "skin") ? SR_SKIN : !strcmp(n, "leather") ? SR_LEATHER : !strcmp(n, "stone") ? SR_STONE : !strcmp(n, "cloth") ? hw_says(name, "jean*|denim*|twill*") ? SR_DENIM : SR_CLOTH : SR_NONE];
}
static int sn_soft(const StClass *c) { static const char *const S[] = {"skin", "cloth", "leather", "scales", "stone", NULL}; for (int i = 0; S[i]; i++) if (!strcmp(c->name, S[i])) return 1; return 0; }      /* so estas arredondam: chapa e madeira tem quina */
static int sn_guide(const SiMat *M) { return !strncasecmp(M->name, "eyebrow", 7) || !strncasecmp(M->name, "eyelash", 7) || !strcmp(M->name, "beard"); }      /* malha que so marca onde os fios nascem */
static void sn_dropguides(SiModel *m) { int k = 0; for (int t = 0; t < m->nt; t++) if (!sn_guide(&m->M[m->T[t].mat])) m->T[k++] = m->T[t]; m->nt = k; }

/* ---- subdivide o que precisa ate passar do piso do perfil, sem passar do teto: primeiro as partes de triangulo maior (a pele conta 16 vezes: o rosto e o que se olha) ---- */
static void sn_dense(SiModel *m, const StClass *const *cls, const SnProfile *P, SnRep *r) {
    const int no = m->no; double *area = xalloc((size_t)no + 1, 8), *w = xalloc((size_t)no + 1, 8); int *n = xalloc((size_t)no + 1, sizeof *n), *soft = xalloc((size_t)no + 1, sizeof *soft), *lv = xalloc((size_t)no + 1, sizeof *lv); int guides = 0; StB s = {0};
    for (int o = 0; o < no; o++) soft[o] = 1;
    for (int t = 0; t < m->nt; t++) { const int o = m->T[t].obj, k = m->T[t].mat; n[o]++; area[o] += si_len(si_tn(m, t)) / 2; if (sn_guide(&m->M[k])) { soft[o] = 0; guides++; } if (!sn_soft(cls[k])) soft[o] = 0; w[o] = si_max(w[o], !strcmp(cls[k]->name, "skin") ? 16 : 1); }
    const long t0 = m->nt - guides; long tot = t0;
    while (tot < P->lo) {
        int b = -1; double best = 0; for (int o = 0; o < no; o++) if (soft[o] && n[o] && lv[o] < 3 && tot + 3L * n[o] <= P->hi && area[o] / n[o] * w[o] > best) { best = area[o] / n[o] * w[o]; b = o; }
        if (b < 0) break;
        const int q = sd_level(m, b, 0), n0 = n[b]; n[b] = 0; for (int t = 0; t < m->nt; t++) n[b] += m->T[t].obj == b; tot += n[b] - n0; lv[b]++; sb_f(&s, "%s%s %d to %d (%s)", s.n ? ", " : "", m->O[b].name, n0, n[b], q == 'c' ? "Catmull-Clark" : "Loop");
    }
    if (s.n) sn_say(r, "subdivision", "%ld to %ld triangles: %s", t0, tot, s.p); else sn_say(r, "subdivision", "%ld triangles, %s", t0, t0 >= P->lo ? "already in the range of this role" : "kept: hard surfaces are not rounded");
    if (tot < P->lo) sn_say(r, "note", "%ld triangles is under the %ld usual for this role; a denser model gives more", tot, P->lo);
    free(area); free(w); free(n); free(soft); free(lv); free(s.p);
}
static void sn_detail(SiModel *m, const StClass *const *cls, const SnProfile *P, double lines, const SrFace *face, SnRep *r) {      /* face: pessoa feita aqui, cuja pele ganha cor e brilho; NULL = so relevo */
    if (!P->relief) { sn_say(r, "relief", "not used at this distance"); return; }
    StB s = {0}, no = {0};
    for (int k = 0; k < m->nm; k++) {
        const SrKind *q = sn_relief(cls[k], m->M[k].name); char why[200]; if (!q->kind || sn_guide(&m->M[k])) continue; int used = 0; for (int t = 0; t < m->nt && !used; t++) used = m->T[t].mat == k; if (!used) continue;
        const int d = sr_displace(m, k, q), ok = sr_bake(m, k, q, P->relief, lines, face, why, sizeof why); StB *o = ok ? &s : &no; sb_f(o, "%s%s (%s%s)", o->n ? ", " : "", m->M[k].name, why, d ? ", and moved vertices" : "");
    }
    if (s.n) sn_say(r, "relief", "%s", s.p); if (no.n) sn_say(r, "relief", "not on %s", no.p); if (!s.n && !no.n) sn_say(r, "relief", "no part of a class that has it (skin, cloth, leather, stone)");
    free(s.p); free(no.p);
}
/* tira as imagens que ninguem mais usa (o mapa de normais que ganhou relevo) */
static void sn_images(SiModel *m) {
    int *mv = xalloc((size_t)m->ni + 1, sizeof *mv), k = 0; char *on = xalloc((size_t)m->nm + 1, 1); for (int t = 0; t < m->nt; t++) on[m->T[t].mat] = 1;
    for (int i = 0; i < m->nm; i++) { int *t[5] = {&m->M[i].tb, &m->M[i].tmr, &m->M[i].tn, &m->M[i].to, &m->M[i].te}; for (int c = 0; c < 5; c++) { if (!on[i]) *t[c] = -1; if (*t[c] >= 0) mv[*t[c]] = 1; } }
    for (int i = 0; i < m->ni; i++) if (mv[i]) { if (k != i) m->I[k] = m->I[i]; mv[i] = ++k; } else free(m->I[i].p);
    for (int i = 0; i < m->nm; i++) { int *t[5] = {&m->M[i].tb, &m->M[i].tmr, &m->M[i].tn, &m->M[i].to, &m->M[i].te}; for (int c = 0; c < 5; c++) if (*t[c] >= 0) *t[c] = mv[*t[c]] - 1; }
    m->ni = k; free(mv); free(on);
}
static void sn_mats(SiModel *m, const StClass **cls) {      /* idem para os materiais: os das malhas de guia sairam */
    int *mv = xalloc((size_t)m->nm + 1, sizeof *mv), k = 0; for (int t = 0; t < m->nt; t++) mv[m->T[t].mat] = 1;
    for (int i = 0; i < m->nm; i++) if (mv[i]) { m->M[k] = m->M[i]; cls[k] = cls[i]; mv[i] = k++; } for (int t = 0; t < m->nt; t++) m->T[t].mat = mv[m->T[t].mat]; m->nm = k; free(mv);
}
static int sn_write(SiModel *m, int side, const char *name, const char *extras, const char *path) {      /* com as imagens no maximo com `side` */
    SiModel q = *m; q.I = sr_small(m, side); const int ok = si_glb_write(&q, name, extras, path); for (int i = 0; i < q.ni; i++) free(q.I[i].p); free(q.I); return ok;
}
/* sombreamento em camadas nos materiais cuja classe pede (studio/parts.c), no proprio arquivo; sem parte que o peca, ou modulo desligado, nada muda */
static int sn_layers(const char *path, char *note, size_t cap) {
    const StTech *t = stu_tech("layers"); if (!t || !t->make) return 0; StB s = {0}; sb_s(&s, "{\"file\":"); sj_quote(&s, path); sb_s(&s, "}");
    const StAsk a = {"layers", "layers", s.p, path, {0, 0, 0}, 1, 0}; StGot g = {"", "", ""}; const int ok = t->make(&a, &g); free(s.p); if (ok && note) snprintf(note, cap, "%s", g.note); return ok;
}
static long sn_size(const char *p) { struct stat st; return stat(p, &st) ? 0 : (long)st.st_size; }

/* ---- cabelo: estilo, comprimento, cor e barba, ja resolvidos; 1 = fez, e os caminhos dos fios e do retrato ficam em groom e pic ---- */
static int sn_hair(const StJ *q, const SnProfile *P, const char *glb, const char *base, char *groom, char *pic, size_t cap, SnRep *r) {
    static const struct { const char *n, *eu, *ph; } K[] = {{"brown", "1.1", "0.5"}, {"black", "6", "0.2"}, {"dark_brown", "2.4", "0.35"}, {"light_brown", "0.55", "0.5"}, {"blonde", "0.25", "0.35"}, {"platinum", "0.07", "0.10"}, {"auburn", "0.9", "1.4"}, {"red", "0.28", "1.7"}, {"gray", "0.45", "-0.38"}, {"white", "0.06", "-0.045"}};      /* melanina escura e clara do fio */
    static const struct { const char *n; float len[3]; } L[] = {{"straight", {.15f, .27f, .42f}}, {"wavy", {.15f, .27f, .42f}}, {"curly", {.12f, .24f, .38f}}, {"coily", {.045f, .080f, .13f}}, {"braids", {.16f, .30f, .44f}}, {"back", {.12f, .17f, .20f}}};      /* metros: curto, medio, comprido */
    const char *st = sj_s(q, "hair", "wavy"), *c = sj_s(q, "hair_color", "brown"), *ln = sj_s(q, "hair_length", ""), *bd = sj_s(q, "beard", "none"); char ns[16], le[16] = "0", *o = NULL, line[400]; int i = 0; groom[0] = pic[0] = 0; for (int k = 0; k < 10; k++) if (!strcmp(c, K[k].n)) i = k;
    for (size_t k = 0; k < sizeof L / sizeof *L; k++) if (!strcmp(L[k].n, st)) snprintf(le, sizeof le, "%.3f", L[k].len[!strcmp(ln, "short") ? 0 : !strcmp(ln, "long") ? 2 : 1]);
    if (!sn_verb("draw")) { sn_pend(r, "hair, beard, eyebrows and lashes", "the hair module (studio_gpu) is off or not in this katana"); return 0; }
    snprintf(ns, sizeof ns, "%d", (int)sj_d(q, "strands", P->strands)); snprintf(groom, cap, "%s.kgroom", base); snprintf(pic, cap, "%s_portrait.png", base);
    const char *const a[] = {"studio", "draw", "--glb", glb, "--style", st, "--length", le, "--beard", bd, "--strands", ns, "--eu", K[i].eu, "--ph", K[i].ph, "--save-groom", groom, "--out", pic, "--size", "1000x1200", "--az", "24", "--card", "2", NULL};
    if (sn_run(a, &o) && sn_size(groom) && sn_size(pic)) { sn_line(o, "solid ", line, sizeof line); sn_say(r, "hair", "%s %s%s%s, beard %s, curves over an inner mass: %s", K[i].n, st, atof(le) > 0 ? " " : "", atof(le) > 0 ? ln : "", bd, line); free(o); return 1; }
    sn_line(o, "error", line, sizeof line); sn_say(r, "DEFECT", "hair was not made: %s", line); r->bad++; free(o); groom[0] = pic[0] = 0; return 0;
}

/* ---- pessoa: o corpo vem do modulo body ---- */
static uint32_t sn_seed(const StJ *q) {      /* o pedido inteiro escolhe o rosto e a roupa: igual, a mesma pessoa; outro nome ou outra palavra, outra */
    if (sj_get(q, "seed")) return (uint32_t)si_clamp(sj_d(q, "seed", 1), 0, 4294967295.0); return hw_hash(sj_s(q, "name", ""), hw_hash(sj_s(q, "description", ""), 2166136261u));
}
/* le os campos soltos e a descricao, completa o que falta e devolve tudo resolvido em q, com a semente */
static void sn_who(StJ *q, SnRep *r) {
    static const char *const OWN[] = {"description", "name", "out", "op", "role", "crowd", "model", "photo", "seed", "fivem", "kind", "triangles", "texture", "relief", "lods", "strands", "wear", "armor", "feathers", "clothes", NULL};
    HwAsk *a = xalloc(1, sizeof *a); uint32_t seed = sn_seed(q); char t[600];
    for (const StJ *v = q->kid; v; v = v->next) { int own = 0; for (int k = 0; OWN[k]; k++) own |= !strcmp(OWN[k], v->k); if (own) continue; if (v->t == SJ_STR) snprintf(t, sizeof t, "%.590s", v->s); else if (v->t == SJ_NUM) snprintf(t, sizeof t, "%g", v->n); else continue; if (!*t) continue; if (!hw_field(a, v->k, t)) hw_say(a, "\"%.24s\" is not a field of a person: ignored", v->k); else if (!sj_get(q, "seed") && strcmp(v->k, "expression")) seed = hw_hash(t, hw_hash(v->k, seed)); }
    hw_text(a, sj_s(q, "description", ""), 1); if (sj_get(q, "crowd")) hw_crowd(a, seed); hw_fill(a, seed); sj_set(q, "seed", sj_num(seed)); StB s = {0};
    for (int k = 0; k < HW_NK; k++) if (a->v[k].val[0]) { sj_set(q, HW_KEYS[k], strcmp(HW_KEYS[k], "age") ? sj_str(a->v[k].val) : sj_num(atof(a->v[k].val))); if (!a->v[k].said) sb_f(&s, "%s%s %s", s.n ? ", " : "", HW_KEYS[k], a->v[k].val); }
    if (a->note[0]) sn_say(r, "note", "%s", a->note); if (s.n) sn_say(r, "chosen here", "%s", s.p); free(s.p); free(a);
}
static int sn_person(const StJ *q, const SnProfile *P, const char *tmp, SnRep *r) {
    static const char *const K[] = {"seed", "wear", "armor", "clothes"}; StJ *b = sj_new(SJ_OBJ); StB s = {0}; char *o = NULL;
    if (!sn_has("human")) { fprintf(stderr, "error: not available: the module body, which makes people, is off or not in this katana. Nothing was written\nnext: katana module on body, or give a realistic person of yours in \"model\"\n"); sj_free(b); return 0; }
    for (int k = 0; k < HW_NK; k++) if (sj_get(q, HW_KEYS[k])) sj_set(b, HW_KEYS[k], sj_copy(sj_get(q, HW_KEYS[k]))); for (int i = 0; i < 4; i++) if (sj_get(q, K[i])) sj_set(b, K[i], sj_copy(sj_get(q, K[i])));
    sj_set(b, "texture", sj_num(P->tex)); sj_set(b, "guides", sj_bool(1)); if (*sj_s(q, "description", "")) sj_set(b, "description", sj_str(sj_s(q, "description", ""))); sj_write(&s, b, -1); sj_free(b);
    const char *const a[] = {"body", "make", s.p, tmp, NULL}; const int ok = sn_run(a, &o) && sn_size(tmp) > 0;
    if (ok) sn_say(r, "person", "%s", o); else fprintf(stderr, "error: the person was not made\n%s", o ? o : "");
    free(o); free(s.p); return ok;
}
/* a receita que o corpo gravou (docs/body/wardrobe.md): o pedido resolvido e as pecas, uma linha cada; assim o arquivo pronto pode trocar de roupa. NULL = nao ha */
static char *sn_wear(const char *glb, const StJ *q) {
    size_t n; char *b = stu_slurp(glb, &n), er[200], *out = NULL; if (!b || n < 20) { free(b); return NULL; } uint32_t jl; memcpy(&jl, b + 12, 4); StJ *r = jl <= n - 20 ? sj_parse(b + 20, jl, er, sizeof er) : NULL; free(b); const StJ *nd = r ? sj_get(r, "nodes") : NULL, *w = NULL; for (int i = 0; nd && i < sj_len(nd) && !w; i++) { const StJ *x = sj_get(sj_at(nd, i), "extras"); w = x ? sj_get(x, "wear") : NULL; }
    if (w && sj_get(w, "pieces")) { StJ *o = sj_new(SJ_OBJ), *sp = sj_copy(q); static const char *const NO[] = {"clothes", "out", "op", "fivem", "kind", "photo"}; StJ *s2 = sj_new(SJ_OBJ); for (const StJ *k = sp->kid; k; k = k->next) { int no = 0; for (int i = 0; i < 6; i++) no |= !strcmp(k->k, NO[i]); if (!no) sj_set(s2, k->k, sj_copy(k)); } sj_set(o, "spec", s2); sj_set(o, "pieces", sj_copy(sj_get(w, "pieces"))); StB t = {0}; sj_write(&t, o, -1); out = t.p; sj_free(o); sj_free(sp); }
    sj_free(r); return out;
}
/* a pessoa pronta vira recurso de FiveM conferido e instalado (studio/ship.c). kind: ped, clothes ou both: os dois juntos sao dois recursos, cada um com o seu nome */
static int sn_no(const char *s) { return !*s || !strcasecmp(s, "false") || !strcasecmp(s, "no") || !strcasecmp(s, "nao") || !strcmp(s, "0"); }
static int sn_fivem(const StJ *q) { const StJ *f = sj_get(q, "fivem"); char t[4000]; if (f) return f->t == SJ_STR ? !sn_no(f->s) : f->n != 0; hw_plain(sj_s(q, "description", ""), t, sizeof t); return hw_says(t, "fivem|gta") > 0; }
static int sn_ship(const StJ *q, const char *glb, const char *name, const char *kind) {
    const int both = !strcmp(kind, "both"); int ok = 1;
    for (int i = 0; i < 1 + both; i++) { const char *k = both ? i ? "clothes" : "ped" : kind; char *o = NULL, nw[64]; if (i) snprintf(nw, sizeof nw, "%.14s_wear", name); else snprintf(nw, sizeof nw, "%s", name); const char *const a[] = {"studio", "ship", glb, "--kind", k, "--name", nw, "--sex", sj_s(q, "sex", "female"), NULL}; ok &= sn_run(a, &o); if (o) fputs(o, stdout); free(o); }
    return ok;
}
static const char SN_HELP[] =
"katana studio generate <person|object|vehicle|scene> <folder> [\"description\" | JSON | @file]\n"
"  The whole chain with one request: source, subdivision, fine relief, skeleton and movement, hair in curves, copies for distance, check, pictures.\n"
"  Every number has a default by role (docs/studio/generate.md); the keys below only change what you want different.\n"
"  description  in words, English or Portuguese: \"a strong 45-year-old man with short black hair, in a suit\"\n"
"  model        your own realistic model (.glb .gltf .obj .fbx); needed for object, vehicle and scene\n"
"  role         main (default), medium, distant        name  a-z 0-9 _\n"
"  person: every field is optional and takes plain words, English or Portuguese; what is missing is chosen, and an unknown word uses the nearest one:\n"
"          sex  age (30, child, idoso)  height (tall, 1.80 m)  build (very_slim slim average athletic strong chubby heavy)\n"
"          muscle (weak average strong very_strong)  shoulders, hips (narrow wide)  legs (short long)  neck (short long thick thin)  hands, head (small big)\n"
"          ancestry (black white mixed indigenous east_asian southeast_asian south_asian arab mediterranean latino pacific; two of them = a mix)  skin (very_light light medium tan brown dark very_dark or #8a5a3c)\n"
"          face (oval round square long heart diamond triangular)  eyes (brown blue green ...)  eye_shape (almond narrow hooded deep big small round)  nose (big small wide narrow hooked flat upturned bulbous straight)  mouth (full thin wide small)\n"
"          hair (straight wavy curly coily braids back crop fade buzz none)  hair_length (short medium long)  hair_color (black dark_brown brown light_brown blonde platinum auburn red gray white)  beard (none stubble short full goatee mustache)\n"
"          outfit (casual elegant sport work urban historical armor)  top  bottom  top_color  bottom_color  pattern  expression (relaxed neutral smile laugh serious angry sad surprised tired)\n"
"          fivem (true: also the FiveM resource, checked and installed)  kind (for fivem: ped clothes both)  seed (number): the same request and name give the same person; another seed, another\n"
"  expert: triangles [low, high], texture, relief (pixels, 0 = off), lods, strands\n";
static int sn_main(int argc, char **argv) {
    if (argc < 2 || !strcmp(argv[0], "help")) { fputs(SN_HELP, argc ? stdout : stderr); return argc ? 0 : 2; }
    const char *kind = argv[0], *dir = argv[1], *txt = argc > 2 ? argv[2] : ""; char er[200] = "", *own = NULL; size_t tn = strlen(txt); int rc = 1; StJ *q = NULL; SnRep R; memset(&R, 0, sizeof R); SiModel m; memset(&m, 0, sizeof m); int loaded = 0; char *wear = NULL, tmp[1500] = "", hb[1500] = ""; const StClass **cls = NULL; g_si_err[0] = g_si_next[0] = 0;
    if (!sn_profile(kind, "main")) { fprintf(stderr, "error: \"%s\" is not a kind\nnext: use person, object, vehicle or scene\n", kind); return 2; }
    if (*txt == '@' && !(txt = own = stu_slurp(txt + 1, &tn))) { fprintf(stderr, "error: cannot read %s\n", argv[2] + 1); return 2; }
    { const char *p = txt; while (*p == ' ' || *p == '\n') p++; if (*p == '{') q = sj_parse(txt, tn, er, sizeof er); else { q = sj_new(SJ_OBJ); if (*p) sj_set(q, "description", sj_str(p)); } }
    if (!q || q->t != SJ_OBJ) { fprintf(stderr, "error: the request is not a JSON object: %s\n", er); goto end; }
    const int person = !strcmp(kind, "person"); { StJ *said = sj_copy(q); if (!*sj_s(q, "role", "") && *sn_role(sj_s(q, "description", ""))) sj_set(said, "role", sj_str(sn_role(sj_s(q, "description", "")))); sj_free(q); q = said; }
    const int game = person && sn_fivem(q); const char *gk = *sj_s(q, "kind", "") ? sj_s(q, "kind", "") : "ped";
    if (person && strcmp(gk, "ped") && strcmp(gk, "clothes") && strcmp(gk, "both")) { fprintf(stderr, "error: kind is ped, clothes or both: what the FiveM resource holds\n"); goto end; }
    if (game && !sn_verb("fivem")) { fprintf(stderr, "error: the FiveM exporter is off, so nothing was made\nnext: katana module on studio_fivem\n"); goto end; }
    const SnProfile *P0 = sn_profile(kind, sj_s(q, "role", "main")); if (!P0) { fprintf(stderr, "error: role \"%.30s\" does not exist\nnext: use main, medium or distant\n", sj_s(q, "role", "")); goto end; }
    SnProfile P = *P0; { const StJ *t = sj_get(q, "triangles"); if (sj_len(t) == 2 && sj_at(t, 0)->n > 0 && sj_at(t, 1)->n >= sj_at(t, 0)->n) { P.lo = (long)sj_at(t, 0)->n; P.hi = (long)sj_at(t, 1)->n; } else if (t) { fprintf(stderr, "error: triangles must be [low, high]\nnext: \"triangles\": [%ld, %ld]\n", P.lo, P.hi); goto end; } }
    P.tex = (int)si_clamp(sj_d(q, "texture", P.tex), 256, 8192); P.relief = (int)si_clamp(sj_d(q, "relief", P.relief), 0, 8192); P.lods = (int)si_clamp(sj_d(q, "lods", P.lods), 0, 5);
    char name[64]; { char w[64]; snprintf(w, sizeof w, "%s", sj_s(q, "name", "")); if (!w[0]) { const char *b = strrchr(dir, '/'); snprintf(w, sizeof w, "%s", b && b[1] ? b + 1 : dir); } si_mkname(w, name, sizeof name); if (!si_isname(name)) snprintf(name, sizeof name, "%s", kind); sj_set(q, "name", sj_str(name)); }
    if (!si_mkdirs(dir)) { fprintf(stderr, "error: cannot make the folder %s\n", dir); goto end; }
    char base[1200], glb[1300]; snprintf(base, sizeof base, "%s/%s", dir, name); snprintf(glb, sizeof glb, "%s.glb", base); if (strlen(base) > 1000) { fprintf(stderr, "error: the path of the folder is too long\n"); goto end; }
    sn_say(&R, "profile", "%s, %s: %ld to %ld triangles, textures up to %d px, relief %d px, %d copies for distance", kind, P.role, P.lo, P.hi, P.tex, P.relief, P.lods);

    if (person) sn_who(q, &R);

    /* 1. origem */
    const char *model = sj_s(q, "model", "");
    const int model_given = model[0] != 0;
    if (!model[0] && !person) { fprintf(stderr, "error: not available: nothing in this katana makes a realistic %s from a description. Nothing was written\nnext: give a realistic model (.glb .gltf .obj .fbx) in \"model\"; the rest of the chain runs on it\n", kind); goto end; }
    if (!model[0]) { snprintf(tmp, sizeof tmp, "%s_source.glb", base); if (!sn_person(q, &P, tmp, &R)) goto end; model = tmp; } else sn_say(&R, "source", "%s", model);
    if (!model_given && person) wear = sn_wear(tmp, q); if (!si_load(model, &m)) { si_errout(); goto end; } loaded = 1;
    si_upright(&m, NULL); si_clean(&m, 1); if (m.unit > 0 && fabs(m.unit - 1) > 1e-6) { si_xform(&m, (SiQ){0, 0, 0, 1}, m.unit, si_v(0, 0, 0)); m.unit = 1; } si_ground(&m); if (!m.nt) { fprintf(stderr, "error: the model has no triangles\n"); goto end; }

    /* 2. classes, subdivisao, relevo */
    cls = xalloc((size_t)m.nm + 1, sizeof *cls); { StB s = {0}; for (int k = 0; k < m.nm; k++) { cls[k] = sn_class(&m.M[k], person); if (!sn_guide(&m.M[k])) sb_f(&s, "%s%s = %s", s.n ? ", " : "", m.M[k].name, cls[k]->name); if (!m.M[k].part[0]) snprintf(m.M[k].part, sizeof m.M[k].part, "\"class\":\"%s\"", cls[k]->name); } sn_say(&R, "parts", "%s", s.p ? s.p : ""); free(s.p); }
    sn_dense(&m, cls, &P, &R); { int gd = 0; for (int t = 0; t < m.nt; t++) gd += sn_guide(&m.M[m.T[t].mat]); if (m.nt - gd > P.hi) { if (!strcmp(P.role, "main")) sn_say(&R, "note", "the model has more triangles than usual for this role; all were kept"); else { const int t0 = m.nt - gd; for (int k = 0, g = gd; k < 3 && m.nt - g > P.hi; k++) { si_simplify(&m, m.nt - (int)(m.nt - g - P.hi)); g = 0; for (int t = 0; t < m.nt; t++) g += sn_guide(&m.M[m.T[t].mat]); gd = g; }      /* a reducao tambem gasta triangulos de guia, que nao contam */
            sn_say(&R, "reduction", "%d to %d triangles, for this role", t0, m.nt - gd); } } }
    { SrFace f; const char *anc = sj_s(q, "ancestry", ""); const uint32_t h = sn_seed(q); sr_face(&m, &f); f.seed = (float)(h % 997); f.fair = !strcmp(anc, "white") ? 1 : strstr(anc, "black") || strstr(sj_s(q, "skin", ""), "dark") ? 0 : .6f; f.freckle = hw_says(sj_s(q, "description", ""), "freckle*|sardas|sardent*") ? 1 : f.fair >= 1 && h / 997 % 4 == 0 ? .55f : 0;
      sn_detail(&m, cls, &P, si_clamp((sj_d(q, "age", 30) - 12) / 26, .15, 2), person && !model_given && f.on ? &f : NULL, &R); } sn_images(&m);

    /* 3. esqueleto e animacao */
    int map[SH_N]; double sp[2] = {0, 0}; const int man = person && m.nb > 0 && si_mapbones(&m, map) == 0;
    if (man) { int have = 0; for (int c = 0; c < m.nc; c++) have |= !strcmp(m.C[c].name, "walk"); if (!have) { si_gait(&m, map, "idle", 0, 1); sp[0] = si_gait(&m, map, "walk", 1, 1); sp[1] = si_gait(&m, map, "run", 2, 1); sn_say(&R, "movement", "%d bones; idle, walk %.2f m/s, run %.2f m/s", m.nb, sp[0], sp[1]); } else sn_say(&R, "movement", "%d bones, %d animations of the model", m.nb, m.nc); }
    else if (person) sn_pend(&R, "skeleton and movement", "the model has no skeleton with known bone names; katana studio import person makes one"); else if (m.nc) sn_say(&R, "movement", "%d animations of the model", m.nc);
    if (!strcmp(kind, "vehicle")) sn_pend(&R, "wheels that turn", "katana studio import vehicle separates them, as another step");
    if (person && m.nmo) { StB s = {0}; for (int k = 0; k < m.nmo; k++) sb_f(&s, "%s%s", k ? " " : "", m.mon[k]); sn_say(&R, "face", "%s; shape keys: %s", model_given ? "the shape keys of the model" : sj_s(q, "expression", "relaxed"), s.p); free(s.p); } else if (person) sn_pend(&R, "face expressions", "the model has no shape keys, and none are made for a model of yours");

    /* 4. cabelo: nasce na pele final; as malhas de guia ficam so no arquivo de trabalho */
    char groom[1500] = "", pic[1500] = "", sheet[1500] = ""; int hair = 0;
    if (person) { snprintf(hb, sizeof hb, "%s_hairbase.glb", base); if (!si_glb_write(&m, name, NULL, hb)) { si_errout(); goto end; } hair = sn_hair(q, &P, hb, base, groom, pic, sizeof groom, &R); if (hair) sn_pend(&R, "hair movement", "the strands do not move with the animation yet"); }
    sn_dropguides(&m); si_compact(&m); sn_mats(&m, cls); sn_images(&m);

    /* 5. arquivos: o inteiro e as copias de distancia */
    { SiV lo, hi; si_box(&m, &lo, &hi); StB x = {0}; sb_f(&x, "{\"kind\":\"%s\",\"role\":\"%s\",\"size\":[%.4f,%.4f,%.4f]", kind, P.role, hi.x - lo.x, hi.y - lo.y, hi.z - lo.z); if (sp[0] > 0) sb_f(&x, ",\"speeds\":{\"walk\":%.4f,\"run\":%.4f}", sp[0], sp[1]); if (person && !model_given && sj_d(q, "age", 0) > 0) sb_f(&x, ",\"body\":{\"age\":%g}", sj_d(q, "age", 0)); if (hair) sb_f(&x, ",\"hair\":{\"technique\":\"curves\",\"file\":\"%s.kgroom\"}", name); if (wear) { sb_s(&x, ",\"wear\":"); sb_s(&x, wear); } sb_s(&x, "}");
      if (!sn_write(&m, P.tex, name, x.p, glb)) { free(x.p); si_errout(); goto end; }
      StB s = {0}; int side = P.tex; long prev = m.nt; for (int l = 1; l <= P.lods; l++) { SiModel c = si_copy(&m); c.note[0] = 0; si_clean(&c, 0); si_simplify(&c, (int)(m.nt * sn_lodtris(l))); side = side > 512 ? side / 2 : side; char p[1500]; snprintf(p, sizeof p, "%s_lod%d.glb", base, l); if (c.nt > .85 * prev) { si_copyfree(&c); sn_say(&R, "note", "copy %d was not written: the mesh does not reduce below %ld triangles", l, prev); break; } prev = c.nt; const int ok = sn_write(&c, side, name, x.p, p); sb_f(&s, "%s%d triangles (%d px)", s.n ? ", " : "", c.nt, side); si_copyfree(&c); if (!ok) { free(x.p); free(s.p); si_errout(); goto end; } }
      { char ln[600] = ""; if (sn_layers(glb, ln, sizeof ln)) { sn_say(&R, "layers", "%s", ln); for (int l = 1; l <= P.lods; l++) { char p[1500]; snprintf(p, sizeof p, "%s_lod%d.glb", base, l); if (sn_size(p)) sn_layers(p, NULL, 0); } } }
      if (person) sn_say(&R, "sex", "%s", sj_s(q, "sex", "female")); sn_say(&R, "file", "%s, %d triangles, %.1f MB", glb, m.nt, (double)sn_size(glb) / 1048576); if (s.n) sn_say(&R, "distance", "%s", s.p); free(s.p); free(x.p); }

    /* 6. conferencia do que foi gravado */
    { SiRep c = {{0}, 0}; si_check(glb, person ? 'p' : 'm', sp, 0, &c); char *sv = NULL; if (c.o.p) for (char *l = strtok_r((char *)c.o.p, "\n", &sv); l; l = strtok_r(NULL, "\n", &sv)) sb_f(&R.log, "check: %s\n", l); R.bad += c.bad; cy_free(&c.o); }
    if (person && sn_has("human")) { const char *const a[] = {"body", "check", glb, "--no-image", NULL}; char *o = NULL; sn_run(a, &o); char *sv = NULL; if (o) for (char *l = strtok_r(o, "\n", &sv); l; l = strtok_r(NULL, "\n", &sv)) if (strstr(l, "ERROR") || strstr(l, "WARN") || !strncmp(l, "result", 6)) { sb_f(&R.log, "body check: %s\n", l); R.bad += strstr(l, "ERROR ") != NULL; } free(o); }

    { size_t n = 0; char *b = stu_slurp(glb, &n); StGlb g; if (!b || !stu_glb_check((const uint8_t *)b, n, 0, &g)) { sb_f(&R.log, "DEFECT: the file is not valid: %s\n", b ? g.err[0] : "cannot read it"); R.bad++; } free(b); }

    /* 7. imagens */
    if (hair) {      /* com cabelo: a folha sai do mesmo desenho do retrato */
        snprintf(sheet, sizeof sheet, "%s_sheet.png", base); const char *const a[] = {"studio", "draw", "--sheet", "1", "--card", "2", "--glb", glb, "--groom", groom, "--size", "1500x1500", "--frames", "8", "--out", sheet, NULL}; char *o = NULL, line[300]; if (!sn_run(a, &o) || !sn_size(sheet)) { sn_line(o, "error", line, sizeof line); sn_say(&R, "DEFECT", "no picture of the views: %s", line); R.bad++; sheet[0] = 0; } free(o);
    } else if (sn_has("sheet")) { StJ *j = sj_new(SJ_OBJ); sj_set(j, "glb", sj_str(glb)); StB s = {0}; sj_write(&s, j, -1); sj_free(j); snprintf(sheet, sizeof sheet, "%s_sheet.png", base); const char *const a[] = {"studio", "part", "sheet", sheet, s.p, NULL}; char *o = NULL, line[300]; if (!sn_run(a, &o)) { sn_line(o, "error", line, sizeof line); sn_say(&R, "DEFECT", "no picture: %s", line); R.bad++; sheet[0] = 0; } free(o); free(s.p); } else sn_pend(&R, "pictures", "the module studio_view is off or not in this katana");

    /* 8. o que a tabela de tecnicas pede e ninguem faz ainda */
    { char need[300] = "", all[300]; for (int k = 0; k < m.nm; k++) { int used = 0; for (int t = 0; t < m.nt && !used; t++) used = m.T[t].mat == k; if (!used) continue; snprintf(all, sizeof all, "%s,%s", cls[k]->main, cls[k]->also); char *sv = NULL; for (char *w = strtok_r(all, ",", &sv); w; w = strtok_r(NULL, ",", &sv)) if (!stu_tech(w) && !strstr(need, w)) { if (need[0]) strcat(need, ", "); strcat(need, w); } }
      if (need[0]) { char t[400]; snprintf(t, sizeof t, "%s: recorded per part in the file, not drawn by this katana yet", need); sn_pend(&R, "techniques", t); } }
    fputs(R.log.p, stdout); if (R.pend.p) fputs(R.pend.p, stdout);
    printf("studio generate: %s\nnext: look at the picture%s%s%s%s\n", R.bad ? "DONE, WITH DEFECTS (above)" : "ok", pic[0] ? " " : "", pic, sheet[0] ? pic[0] ? " and " : " " : "", sheet); rc = 0;
    if (game && R.bad) printf("fivem: not made, because the person above has defects\nnext: fix it, or send the .glb as it is: katana studio ship %s --kind %s\n", glb, strcmp(gk, "clothes") ? "ped" : "clothes"); else if (game) { fflush(stdout); rc = !sn_ship(q, glb, name, gk); }
end:
    if (tmp[0]) unlink(tmp); if (hb[0]) unlink(hb); if (loaded) si_free(&m); free(cls); free(wear); free(own); free(R.log.p); free(R.pend.p); sj_free(q); return rc;
}
