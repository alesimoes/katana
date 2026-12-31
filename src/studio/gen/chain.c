/* ---------- studio/gen/chain.c: katana studio generate: o encadeamento inteiro com um pedido so (docs/studio/generate.md) ----------
 * origem -> classes -> subdivisao -> microrrelevo -> esqueleto e animacao -> niveis de distancia -> cabelo, sobrancelha e cilios -> conferencia -> imagens.
 * A origem, o cabelo, a conferencia do corpo e as imagens sao de outros modulos: rodam por `katana <comando>` noutro processo, e a etapa cujo
 * modulo falta ou esta desligado aparece como "pending". Nada e fingido: so conta como feito o que gravou arquivo. */
#ifndef SN_SELF
#define SN_SELF(o, n) sn_self(o, n)
static int sn_self(char *o, size_t cap) { const ssize_t n = readlink("/proc/self/exe", o, cap - 1); if (n <= 0) return 0; o[n] = 0; return 1; }
#endif
typedef struct { StB log, pend, undone; int bad; } SnRep;      /* undone: linhas "NOT DONE": o que o pedido diz e nao saiu; quem chamou repassa ao usuario */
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

/* ---- o que a pessoa leva: "com o elmo debaixo do braco" (docs/studio/hold.md) ----
 * O texto perde o trecho, para o elmo nao ir para a cabeca; cada coisa vem de um .glb dito, das armas do studio_motion, ou do guarda-roupa, feita na
 * medida desta pessoa. O que nao tem de onde vir vira uma linha NOT DONE com o caminho. */
typedef struct { HdItem it; char src[1300]; int own; } SnHold;      /* src: arquivo da coisa; vazio = o corpo a fez (held<n>_) ; own: src e temporario */
typedef struct { SnHold v[HK_MAX]; int n; StJ *made; } SnHolds;      /* made: pedidos de peca para o corpo */
static void sn_not(SnRep *r, const char *fmt, ...) { char t[700]; va_list a; va_start(a, fmt); vsnprintf(t, sizeof t, fmt, a); va_end(a); sb_f(&r->undone, "NOT DONE (tell the user): %s\n", t); }
static const char *sn_where(const char *p) { return !strcmp(p, "arm") ? "under the arm" : !strcmp(p, "waist") ? "at the waist" : !strcmp(p, "back") ? "on the back" : !strcmp(p, "shoulder") ? "on the shoulder" : !strcmp(p, "head") ? "on the head" : "in the hand"; }
/* o texto t perde o que e segurado; os caminhos .glb guardam as maiusculas. Devolve o texto novo (free), ou NULL se nada foi lido */
static char *sn_holdtext(const char *t, int loose, HkItem *v, int *n, char file[][1300], int *nf) {
    char *f = xalloc(strlen(t) + 200, 1); hw_plain(t, f, strlen(t) + 1); for (char *c = f; *c; c++) *c = (char)tolower((unsigned char)*c); int any = 0;
    for (char *g; *nf < HK_MAX && strlen(f) == strlen(t) && (g = strstr(f, ".glb")) != NULL; (*nf)++) { char *a = g; while (a > f && !strchr(" ,;:\"'", a[-1])) a--; const size_t k = (size_t)(g + 4 - a); snprintf(file[*nf], 1300, "%.*s", (int)k, t + (a - f)); char w[16]; const int m = snprintf(w, sizeof w, "file%d", *nf); if ((size_t)m > k) break; memset(a, ' ', k); memcpy(a, w, (size_t)m); any = 1; }
    const int k = hk_read(f, v + *n, HK_MAX - *n, loose); (void)any; if (!k) { free(f); return NULL; } *n += k; return f;
}
static int sn_blank(const char *s) { for (; *s; s++) if (isalnum((unsigned char)*s)) return 0; return 1; }
static void sn_holds(StJ *q, SnHolds *H, const char *base, SnRep *r) {
    static char file[HK_MAX][1300]; HkItem v[HK_MAX]; int n = 0, nf = 0; memset(H, 0, sizeof *H); const StJ *h = sj_get(q, "hold"); const int off = h && h->t != SJ_STR && h->t != SJ_ARR && h->t != SJ_OBJ && !h->n; char *t;
    /* 1. ler: a descricao, as roupas e o campo hold (texto, lista, ou o que um arquivo nosso guardou) */
    StJ *keep = sj_new(SJ_ARR); if (h && h->t == SJ_ARR) { for (long i = 0; i < sj_len(h); i++) { const StJ *o = sj_at(h, i); if (o->t == SJ_OBJ && *sj_s(o, "what", "") && *sj_s(o, "place", "")) sj_push(keep, sj_copy(o)); } }
    if ((t = sn_holdtext(sj_s(q, "description", ""), !off, v, &n, file, &nf))) { sj_set(q, "description", sj_str(t)); free(t); }
    { StJ *c = sj_get(q, "clothes"), *o = sj_new(SJ_ARR); const int one = c && c->t == SJ_STR; for (long i = 0; c && i < (one ? 1 : sj_len(c)); i++) { const StJ *x = one ? c : sj_at(c, i); const char *s = x->t == SJ_STR ? x->s : ""; const size_t l = strlen(s); if (!*s) continue; if (strstr(s, " : ") || (l > 4 && !strcasecmp(s + l - 4, ".glb") && !strchr(s, ' ')) || !(t = sn_holdtext(s, 0, v, &n, file, &nf))) { sj_push(o, sj_copy(x)); continue; } if (!sn_blank(t)) sj_push(o, sj_str(t)); free(t); } if (c) sj_set(q, "clothes", o); else sj_free(o); }
    for (long i = 0; h && !off && i < (h->t == SJ_ARR ? sj_len(h) : h->t == SJ_STR); i++) { const StJ *x = h->t == SJ_ARR ? sj_at(h, i) : h; if (x->t != SJ_STR || !*x->s) continue; const int n0 = n; if ((t = sn_holdtext(x->s, 1, v, &n, file, &nf))) free(t); else if (n < HK_MAX) { memset(&v[n], 0, sizeof v[n]); hw_plain(x->s, v[n].what, sizeof v[n].what); for (char *c = v[n].what; *c; c++) *c = (char)tolower((unsigned char)*c); if (nf < HK_MAX && strstr(x->s, ".glb")) { snprintf(file[nf], 1300, "%s", x->s); snprintf(v[n].what, sizeof v[n].what, "file%d", nf++); } v[n++].side = 'R'; } if (n == n0) sn_not(r, "\"%.80s\" does not say what to hold", x->s); }
    /* 2. o que veio do arquivo fica, menos onde o pedido novo poe outra coisa */
    for (long i = 0; i < sj_len(keep) && n < HK_MAX; i++) { const StJ *o = sj_at(keep, i); const char *pl = sj_s(o, "place", ""), sd = *sj_s(o, "side", ""); int busy = 0; for (int k = 0; k < n; k++) busy |= strcmp(pl, "arm") && strcmp(pl, "hand") ? !strcmp(v[k].place, pl) : (!strcmp(v[k].place, "arm") || !strcmp(v[k].place, "hand") || !v[k].place[0]) && (v[k].side == sd || v[k].two || sj_d(o, "two", 0) > 0); if (busy) continue;
        memset(&v[n], 0, sizeof v[n]); snprintf(v[n].what, sizeof v[n].what, "%s", sj_s(o, "what", "")); snprintf(v[n].place, sizeof v[n].place, "%s", pl); v[n].side = sd; v[n].two = sj_d(o, "two", 0) > 0; v[n].said = 1; if (*sj_s(o, "file", "") && nf < HK_MAX) { snprintf(file[nf], 1300, "%s", sj_s(o, "file", "")); snprintf(v[n].what, sizeof v[n].what, "file%d", nf++); } n++; }
    sj_free(keep); StJ *save = sj_new(SJ_ARR); StJ *made = sj_new(SJ_ARR);
    /* 3. de onde vem cada uma */
    for (int i = 0; i < n; i++) {
        HkItem *o = v + i; SnHold *d = H->v + H->n; memset(d, 0, sizeof *d); HdItem *it = &d->it; int fi = -1; char w[200]; snprintf(w, sizeof w, "%s", o->what); it->kind = 'o'; it->side = o->side == 'L' ? 'L' : 'R'; it->two = o->two; if (sscanf(o->what, "file%d", &fi) == 1 && fi >= 0 && fi < nf) { snprintf(d->src, sizeof d->src, "%s", file[fi]); const char *b = strrchr(d->src, '/'); snprintf(w, sizeof w, "%.*s", (int)strcspn(b ? b + 1 : d->src, "."), b ? b + 1 : d->src); if (!sn_size(d->src)) { sn_not(r, "%s is not a file that can be read, so it was not put %s", d->src, sn_where(o->place)); continue; } }
        if (!d->src[0] && hk_term(w, w, "algo|alguma coisa|something|nada|nothing")) { sn_not(r, "the request does not say what goes %s", sn_where(o->place)); continue; }
        char *out = NULL; if (!d->src[0] && sn_verb("life") && !hk_term(w, w, "elmo*|capacete*|helmet*|coroa*|crown*")) {      /* uma arma */
            char tmp[1300]; snprintf(tmp, sizeof tmp, "%.1200s_held%d.glb", base, i); const char *const a[] = {"studio", "life", "weapon", w, "-o", tmp, NULL}; if (sn_run(a, &out) && sn_size(tmp)) { snprintf(d->src, sizeof d->src, "%s", tmp); d->own = 1; int hit = 0; it->kind = 'w'; for (char *p = w; *p && !hit; p++) { if (hk_term(w, p, "escudo*|shield*|broquel")) { it->kind = 's'; hit = 1; } else if (hk_term(w, p, "lanca*|spear*|cajado*|staff|vara|tridente|pique|azagaia|bastao")) { it->kind = 'p'; hit = 1; } else if (hk_term(w, p, "pistola*|pistol*|revolver*|fuzil|rifle*|espingarda*|escopeta*|shotgun*|metralhadora*|machine gun|besta*|crossbow*|balestra")) { it->kind = 'g'; hit = 1; } }
                { char x[200]; snprintf(x, sizeof x, "%s", w); hw_blank(x, HK_ARMS "|medieval|broquel|vara|tridente|gladio|samurai|longa|longo|grande|de madeira|de aco|de ferro|e flecha|and arrow|flecha*|arrow*|" HW_FILL); char left[120] = ""; size_t k = 0; for (char *p = x; *p; p++) if (isalnum((unsigned char)*p) && k + 2 < sizeof left) left[k++] = *p; else if (k && left[k - 1] != ' ' && k + 2 < sizeof left) left[k++] = ' '; left[k] = 0; if (!sn_blank(left)) sn_not(r, "%s: it is the standard weapon; \"%s\" was not applied to it. Another one: StudioMake, then its .glb in hold", w, left); } } free(out); out = NULL; }
        if (!d->src[0]) {      /* uma peca do guarda-roupa */
            const char *const a[] = {"body", "wardrobe", w, NULL}; const int ok = sn_run(a, &out); char pl[60] = ""; if (ok && out) { const char *c = strstr(out, " : "); if (c && (c = strstr(c + 3, " : "))) snprintf(pl, sizeof pl, "%.*s", (int)strcspn(c + 3, ":"), c + 3); } free(out); const int hd = strchr(pl, 'h') != NULL && ok;
            if (ok && (!hd || !strcmp(o->place, "head"))) {      /* no lugar dela mesma, ou de vestir: volta para a roupa */
                if ((!strcmp(o->place, "arm") || !strcmp(o->place, "hand")) && !strchr(pl, 'g')) { sn_not(r, "%s %s: soft clothes and pieces of armor can only be worn; only things for the head can be carried", w, sn_where(o->place)); continue; }
                StJ *c = sj_get(q, "clothes"); if (c && c->t == SJ_ARR) sj_push(c, sj_str(w)); else { char *nw = xalloc(strlen(sj_s(q, "description", "")) + 220, 1); sprintf(nw, "%s, %s", sj_s(q, "description", ""), w); sj_set(q, "description", sj_str(nw)); free(nw); } continue; }
            if (hd) { sj_push(made, sj_str(w)); snprintf(it->tag, sizeof it->tag, "held%ld_", sj_len(made)); if (!o->said) { snprintf(o->place, sizeof o->place, "arm"); it->side = 'L'; for (int k = 0; k < H->n; k++) if (H->v[k].it.side == 'L' && (!strcmp(H->v[k].it.place, "arm") || !strcmp(H->v[k].it.place, "hand"))) it->side = 'R'; } }
            else { char nm[64]; size_t k = 0; for (const char *p = w; *p && k + 1 < sizeof nm; p++) nm[k++] = isalnum((unsigned char)*p) ? *p : '_'; nm[k] = 0; for (int z = 0; z < 2 && !d->src[0]; z++) { if (z) nm[strcspn(nm, "_")] = 0; char f[300]; snprintf(f, sizeof f, "objects/%s/%s.glb", nm, nm); if (sn_size(f)) snprintf(d->src, sizeof d->src, "%s", f); }
                if (!d->src[0]) { sn_not(r, "%s %s: there is no model of it. Make it with StudioMake(request=\"%s\"), then ask for this person again with hold=\"objects/<name>/<name>.glb %s\"", w, sn_where(o->place), w, !strcmp(o->place, "arm") ? "debaixo do braco" : !strcmp(o->place, "waist") ? "na cintura" : !strcmp(o->place, "back") ? "nas costas" : !strcmp(o->place, "shoulder") ? "no ombro" : it->side == 'L' ? "na mao esquerda" : "na mao direita"); continue; } }
        }
        if (d->src[0]) snprintf(it->tag, sizeof it->tag, "held9%d_", i); snprintf(it->what, sizeof it->what, "%.119s", w); snprintf(it->place, sizeof it->place, "%s", o->place[0] ? o->place : "hand");
        StJ *k = sj_new(SJ_OBJ); char sd[2] = {it->side, 0}; sj_set(k, "what", sj_str(it->what)); sj_set(k, "place", sj_str(it->place)); sj_set(k, "side", sj_str(sd)); if (it->two) sj_set(k, "two", sj_num(1)); if (d->src[0] && !d->own) sj_set(k, "file", sj_str(d->src)); sj_push(save, k); H->n++;
    }
    if (!sj_len(save)) { sj_free(save); if (sj_get(q, "hold") && !off) sj_del(q, "hold"); } else sj_set(q, "hold", save); H->made = made;
}
/* depois do esqueleto e das animacoes: cada coisa no lugar. ex: extras.hold */
static void sn_held(SiModel *m, const int *map, SnHolds *H, StB *ex, SnRep *r) {
    for (int i = 0; i < H->n; i++) {
        SnHold *d = H->v + i; char note[500] = "", *raw; CyBuf arm = {0}; g_si_err[0] = 0; int ok = 1; if (d->src[0]) { SiModel a; memset(&a, 0, sizeof a); ok = si_load(d->src, &a); if (ok) hd_join(m, &a, d->it.tag); si_free(&a); if (d->own) unlink(d->src); }
        ok = ok && hd_put(m, map, &d->it, &arm, note, sizeof note); if (!ok) { sn_not(r, "%s %s: %s", d->it.what, sn_where(d->it.place), g_si_err[0] ? g_si_err : "it could not be placed"); int k = 0; for (int t = 0; t < m->nt; t++) if (!hd_isobj(m, m->T[t].obj, d->it.tag)) m->T[k++] = m->T[t]; m->nt = k; cy_free(&arm); continue; }
        cy_put(&arm, 0); raw = (char *)arm.p; sn_say(r, "holding", "%s", note); sb_f(ex, "%s{\"tag\":\"%s\",\"what\":", ex->n ? "," : "", d->it.tag); sj_quote(ex, d->it.what); sb_f(ex, ",\"place\":\"%s\",%s\"arm\":[", d->it.place, d->it.kind != 'o' && !strcmp(d->it.place, "hand") ? "\"weapon\":1," : ""); sb_s(ex, raw); sb_s(ex, "]}"); cy_free(&arm);
    }
}

/* ---- pessoa: o corpo vem do modulo body ---- */
static uint32_t sn_seed(const StJ *q) {      /* o pedido inteiro escolhe o rosto e a roupa: igual, a mesma pessoa; outro nome ou outra palavra, outra */
    if (sj_get(q, "seed")) return (uint32_t)si_clamp(sj_d(q, "seed", 1), 0, 4294967295.0); return hw_hash(sj_s(q, "name", ""), hw_hash(sj_s(q, "description", ""), 2166136261u));
}
/* le os campos soltos e a descricao, completa o que falta e devolve tudo resolvido em q, com a semente */
static void sn_who(StJ *q, SnRep *r) {
    static const char *const OWN[] = {"description", "name", "out", "op", "role", "crowd", "model", "photo", "seed", "fivem", "kind", "triangles", "texture", "relief", "lods", "strands", "wear", "armor", "feathers", "clothes", "hold", NULL};
    HwAsk *a = xalloc(1, sizeof *a); uint32_t seed = sn_seed(q); char t[600];
    for (const StJ *v = q->kid; v; v = v->next) { int own = 0; for (int k = 0; OWN[k]; k++) own |= !strcmp(OWN[k], v->k); if (own) continue; if (v->t == SJ_STR) snprintf(t, sizeof t, "%.590s", v->s); else if (v->t == SJ_NUM) snprintf(t, sizeof t, "%g", v->n); else continue; if (!*t) continue; if (!hw_field(a, v->k, t)) hw_say(a, "\"%.24s\" is not a field of a person: ignored", v->k); else if (!sj_get(q, "seed") && strcmp(v->k, "expression")) seed = hw_hash(t, hw_hash(v->k, seed)); }
    hw_text(a, sj_s(q, "description", ""), 1); if (sj_get(q, "crowd")) hw_crowd(a, seed); hw_fill(a, seed); sj_set(q, "seed", sj_num(seed)); StB s = {0};
    for (int k = 0; k < HW_NK; k++) if (a->v[k].val[0]) { sj_set(q, HW_KEYS[k], strcmp(HW_KEYS[k], "age") ? sj_str(a->v[k].val) : sj_num(atof(a->v[k].val))); if (!a->v[k].said) sb_f(&s, "%s%s %s", s.n ? ", " : "", HW_KEYS[k], a->v[k].val); }
    if (a->note[0]) sn_say(r, "note", "%s", a->note); if (s.n) sn_say(r, "chosen here", "%s", s.p); free(s.p); free(a);
}
static int sn_person(const StJ *q, const SnProfile *P, const char *tmp, const StJ *made, SnRep *r) {
    static const char *const K[] = {"seed", "wear", "armor", "clothes"}; StJ *b = sj_new(SJ_OBJ); StB s = {0}; char *o = NULL;
    if (!sn_has("human")) { fprintf(stderr, "error: not available: the module body, which makes people, is off or not in this katana. Nothing was written\nnext: katana module on body, or give a realistic person of yours in \"model\"\n"); sj_free(b); return 0; }
    for (int k = 0; k < HW_NK; k++) if (sj_get(q, HW_KEYS[k])) sj_set(b, HW_KEYS[k], sj_copy(sj_get(q, HW_KEYS[k]))); for (int i = 0; i < 4; i++) if (sj_get(q, K[i])) sj_set(b, K[i], sj_copy(sj_get(q, K[i])));
    sj_set(b, "texture", sj_num(P->tex)); sj_set(b, "guides", sj_bool(1)); if (sj_len(made)) sj_set(b, "held", sj_copy(made)); if (*sj_s(q, "description", "")) sj_set(b, "description", sj_str(sj_s(q, "description", ""))); sj_write(&s, b, -1); sj_free(b);
    const char *const a[] = {"body", "make", s.p, tmp, NULL}; const int ok = sn_run(a, &o) && sn_size(tmp) > 0;
    if (ok) { char *u = strstr(o, "\nNOT DONE"); if (u) { *u = 0; sb_s(&r->undone, u + 1); } }      /* o que a pessoa e a roupa nao fazem */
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
"          muscle (weak average strong very_strong huge)  proportions (\"arms 1.6, head 0.8, pointed_ears 1\": multipliers, 1 = normal)  shoulders, hips (narrow wide)  legs (short long)  neck (short long thick thin)  hands, head (small big)\n"
"          ancestry (black white mixed indigenous east_asian southeast_asian south_asian arab mediterranean latino pacific; two of them = a mix)  skin (very_light light medium tan brown dark very_dark or #8a5a3c)\n"
"          face (oval round square long heart diamond triangular)  eyes (brown blue green ...)  eye_shape (almond narrow hooded deep big small round)  nose (big small wide narrow hooked flat upturned bulbous straight)  mouth (full thin wide small)\n"
"          hair (straight wavy curly coily braids back crop fade buzz none)  hair_length (short medium long)  hair_color (black dark_brown brown light_brown blonde platinum auburn red gray white)  beard (none stubble short full goatee mustache)\n"
"          outfit (casual elegant sport work urban historical armor)  top  bottom  top_color  bottom_color  pattern  expression (relaxed neutral smile laugh serious angry sad surprised tired)\n"
"          hold (what the person carries and where: \"elmo debaixo do braco\", \"objects/livro/livro.glb na mao direita\"; false = weapons in the description stay out)\n"
"          fivem (true: also the FiveM resource, checked and installed)  kind (for fivem: ped clothes both)  seed (number): the same request and name give the same person; another seed, another\n"
"  expert: triangles [low, high], texture, relief (pixels, 0 = off), lods, strands\n";
static int sn_main(int argc, char **argv) {
    if (argc < 2 || !strcmp(argv[0], "help")) { fputs(SN_HELP, argc ? stdout : stderr); return argc ? 0 : 2; }
    const char *kind = argv[0], *dir = argv[1], *txt = argc > 2 ? argv[2] : ""; char er[200] = "", *own = NULL; size_t tn = strlen(txt); int rc = 1; StJ *q = NULL; SnRep R; memset(&R, 0, sizeof R); SiModel m; memset(&m, 0, sizeof m); int loaded = 0; char *wear = NULL, tmp[1500] = "", hb[1500] = ""; static SnHolds H; memset(&H, 0, sizeof H); StB hx = {0}; const StClass **cls = NULL; g_si_err[0] = g_si_next[0] = 0;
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

    if (person) { sn_holds(q, &H, base, &R); sn_who(q, &R); }

    /* 1. origem */
    const char *model = sj_s(q, "model", "");
    const int model_given = model[0] != 0;
    if (!model[0] && !person) { fprintf(stderr, "error: not available: nothing in this katana makes a realistic %s from a description. Nothing was written\nnext: give a realistic model (.glb .gltf .obj .fbx) in \"model\"; the rest of the chain runs on it\n", kind); goto end; }
    if (!model[0]) { snprintf(tmp, sizeof tmp, "%s_source.glb", base); if (!sn_person(q, &P, tmp, H.made, &R)) goto end; model = tmp; } else sn_say(&R, "source", "%s", model);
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
    if (H.n && man) { const int nm0 = m.nm; sn_held(&m, map, &H, &hx, &R); if (m.nm > nm0) { cls = realloc(cls, ((size_t)m.nm + 1) * sizeof *cls); if (!cls) die("out of memory"); for (int k = nm0; k < m.nm; k++) { cls[k] = sn_class(&m.M[k], 0); if (!m.M[k].part[0]) snprintf(m.M[k].part, sizeof m.M[k].part, "\"class\":\"%s\"", cls[k]->name); } } si_compact(&m); }
    else for (int i = 0; i < H.n; i++) sn_not(&R, "%s %s: the model has no skeleton with known bones", H.v[i].it.what, sn_where(H.v[i].it.place));
    if (!strcmp(kind, "vehicle")) sn_pend(&R, "wheels that turn", "katana studio import vehicle separates them, as another step");
    if (person && m.nmo) { StB s = {0}; for (int k = 0; k < m.nmo; k++) sb_f(&s, "%s%s", k ? " " : "", m.mon[k]); sn_say(&R, "face", "%s; shape keys: %s", model_given ? "the shape keys of the model" : sj_s(q, "expression", "relaxed"), s.p); free(s.p); } else if (person) sn_pend(&R, "face expressions", "the model has no shape keys, and none are made for a model of yours");

    /* 4. cabelo: nasce na pele final; as malhas de guia ficam so no arquivo de trabalho */
    char groom[1500] = "", pic[1500] = "", sheet[1500] = ""; int hair = 0;
    if (person) { snprintf(hb, sizeof hb, "%s_hairbase.glb", base); if (!si_glb_write(&m, name, NULL, hb)) { si_errout(); goto end; } hair = sn_hair(q, &P, hb, base, groom, pic, sizeof groom, &R); if (hair) sn_pend(&R, "hair movement", "the strands do not move with the animation yet"); }
    sn_dropguides(&m); si_compact(&m); sn_mats(&m, cls); sn_images(&m);

    /* 5. arquivos: o inteiro e as copias de distancia */
    { SiV lo, hi; si_box(&m, &lo, &hi); StB x = {0}; sb_f(&x, "{\"kind\":\"%s\",\"role\":\"%s\",\"size\":[%.4f,%.4f,%.4f]", kind, P.role, hi.x - lo.x, hi.y - lo.y, hi.z - lo.z); if (sp[0] > 0) sb_f(&x, ",\"speeds\":{\"walk\":%.4f,\"run\":%.4f}", sp[0], sp[1]); if (person && !model_given && sj_d(q, "age", 0) > 0) sb_f(&x, ",\"body\":{\"age\":%g}", sj_d(q, "age", 0)); if (hair) sb_f(&x, ",\"hair\":{\"technique\":\"curves\",\"file\":\"%s.kgroom\"}", name); if (wear) { sb_s(&x, ",\"wear\":"); sb_s(&x, wear); } if (hx.n) { sb_s(&x, ",\"hold\":["); sb_s(&x, hx.p); sb_s(&x, "]"); } sb_s(&x, "}");
      if (!sn_write(&m, P.tex, name, x.p, glb)) { free(x.p); si_errout(); goto end; }
      StB s = {0}; int side = P.tex; long prev = m.nt; for (int l = 1; l <= P.lods; l++) { SiModel c = si_copy(&m); c.note[0] = 0; si_clean(&c, 0); si_simplify(&c, (int)(m.nt * sn_lodtris(l))); side = side > 512 ? side / 2 : side; char p[1500]; snprintf(p, sizeof p, "%s_lod%d.glb", base, l); if (c.nt > .85 * prev) { si_copyfree(&c); sn_say(&R, "note", "copy %d was not written: the mesh does not reduce below %ld triangles", l, prev); break; } prev = c.nt; const int ok = sn_write(&c, side, name, x.p, p); sb_f(&s, "%s%d triangles (%d px)", s.n ? ", " : "", c.nt, side); si_copyfree(&c); if (!ok) { free(x.p); free(s.p); si_errout(); goto end; } }
      { char ln[600] = ""; if (sn_layers(glb, ln, sizeof ln)) { sn_say(&R, "layers", "%s", ln); for (int l = 1; l <= P.lods; l++) { char p[1500]; snprintf(p, sizeof p, "%s_lod%d.glb", base, l); if (sn_size(p)) sn_layers(p, NULL, 0); } } }
      if (person) sn_say(&R, "sex", "%s", sj_s(q, "sex", "female")); sn_say(&R, "file", "%s, %d triangles, %.1f MB", glb, m.nt, (double)sn_size(glb) / 1048576); if (s.n) sn_say(&R, "distance", "%s", s.p); free(s.p); free(x.p); }

    /* 6. conferencia do que foi gravado */
    { SiRep c = {{0}, 0}; si_check(glb, person ? 'p' : 'm', sp, 0, &c); char *sv = NULL; if (c.o.p) for (char *l = strtok_r((char *)c.o.p, "\n", &sv); l; l = strtok_r(NULL, "\n", &sv)) sb_f(&R.log, "check: %s\n", l); R.bad += c.bad; cy_free(&c.o); }
    if (person && sn_has("human")) { const char *const a[] = {"body", "check", glb, "--no-image", R.log.p && (strstr(R.log.p, "stylized build") || strstr(R.log.p, "cyber_") || strstr(R.log.p, "metal parts")) ? "--stylized" : NULL, NULL};      /* brutamontes foge de proposito das proporcoes de gente */ char *o = NULL; sn_run(a, &o); char *sv = NULL; if (o) for (char *l = strtok_r(o, "\n", &sv); l; l = strtok_r(NULL, "\n", &sv)) if (strstr(l, "ERROR") || strstr(l, "WARN") || !strncmp(l, "result", 6)) { sb_f(&R.log, "body check: %s\n", l); R.bad += strstr(l, "ERROR ") != NULL; } free(o); }

    { size_t n = 0; char *b = stu_slurp(glb, &n); StGlb g; if (!b || !stu_glb_check((const uint8_t *)b, n, 0, &g)) { sb_f(&R.log, "DEFECT: the file is not valid: %s\n", b ? g.err[0] : "cannot read it"); R.bad++; } free(b); }

    /* 7. imagens */
    if (hair) {      /* com cabelo: a folha sai do mesmo desenho do retrato */
        snprintf(sheet, sizeof sheet, "%s_sheet.png", base); const char *const a[] = {"studio", "draw", "--sheet", "1", "--card", "2", "--glb", glb, "--groom", groom, "--size", "1500x1500", "--frames", "8", "--out", sheet, NULL}; char *o = NULL, line[300]; if (!sn_run(a, &o) || !sn_size(sheet)) { sn_line(o, "error", line, sizeof line); sn_say(&R, "DEFECT", "no picture of the views: %s", line); R.bad++; sheet[0] = 0; } free(o);
    } else if (sn_has("sheet")) { StJ *j = sj_new(SJ_OBJ); sj_set(j, "glb", sj_str(glb)); StB s = {0}; sj_write(&s, j, -1); sj_free(j); snprintf(sheet, sizeof sheet, "%s_sheet.png", base); const char *const a[] = {"studio", "part", "sheet", sheet, s.p, NULL}; char *o = NULL, line[300]; if (!sn_run(a, &o)) { sn_line(o, "error", line, sizeof line); sn_say(&R, "DEFECT", "no picture: %s", line); R.bad++; sheet[0] = 0; } free(o); free(s.p); } else sn_pend(&R, "pictures", "the module studio_view is off or not in this katana");

    /* 8. o que a tabela de tecnicas pede e ninguem faz ainda */
    { char need[300] = "", all[300]; for (int k = 0; k < m.nm; k++) { int used = 0; for (int t = 0; t < m.nt && !used; t++) used = m.T[t].mat == k; if (!used) continue; snprintf(all, sizeof all, "%s,%s", cls[k]->main, cls[k]->also); char *sv = NULL; for (char *w = strtok_r(all, ",", &sv); w; w = strtok_r(NULL, ",", &sv)) if (!stu_tech(w) && !strstr(need, w)) { if (need[0]) strcat(need, ", "); strcat(need, w); } }
      if (need[0]) { char t[400]; snprintf(t, sizeof t, "%s: recorded per part in the file, not drawn by this katana yet", need); sn_pend(&R, "techniques", t); } }
    fputs(R.log.p, stdout); if (R.pend.p) fputs(R.pend.p, stdout); if (R.undone.p) fputs(R.undone.p, stdout);
    printf("studio generate: %s\nnext: look at the picture%s%s%s%s\n", R.bad ? "DONE, WITH DEFECTS (above)" : "ok", pic[0] ? " " : "", pic, sheet[0] ? pic[0] ? " and " : " " : "", sheet); rc = 0;
    if (game && R.bad) printf("fivem: not made, because the person above has defects\nnext: fix it, or send the .glb as it is: katana studio ship %s --kind %s\n", glb, strcmp(gk, "clothes") ? "ped" : "clothes"); else if (game) { fflush(stdout); rc = !sn_ship(q, glb, name, gk); }
end:
    if (tmp[0]) unlink(tmp); if (hb[0]) unlink(hb); if (loaded) si_free(&m); free(cls); free(wear); free(own); free(R.log.p); free(R.pend.p); free(R.undone.p); free(hx.p); sj_free(H.made); for (int i = 0; i < H.n; i++) if (H.v[i].own) unlink(H.v[i].src); sj_free(q); return rc;
}
