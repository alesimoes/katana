/* ---------- uioe/conn_local.c: session.facts, history.search, skill.match e howto.recipes (docs/uioe.md 3.8.2, fase U8) ----------
 * Tudo da maquina e so de leitura. Cada item e um no UN_FACT:
 *   session.facts   o caderno do laco (agent/facts.c): a ultima falha, os comandos com o codigo de saida, os arquivos mudados e lidos. Exato: confianca 95.
 *   history.search  as notas das sessoes anteriores (`katana knowledge build`), por episodio (pedido e desfecho). Datadas, confianca 45 caindo ate 25, nunca
 *                   verificadas. Precisa casar pelo menos 2 termos do pedido (3 quando a nota e de outro projeto): uma nota velha errada e pior que nenhuma.
 *   skill.match     as skills instaladas cujo nome ou descricao casam com o pedido; a resposta e carregar a skill, nao o texto dela.
 *   howto.recipes   a receita embutida do assunto (agent/howto.c). */
static int cl_facts(UioeCtx *cx, const UioeCall *q, UioeResult *r) {
    (void)cx; (void)q; snprintf(r->source, sizeof r->source, "session.facts");
#define FN(nm) (x = ur_node(r), x ? (x->kind = UN_FACT, x->line0 = r->nnode, x->conf = 95, x->tier = 1, x->step = 1, x->ver = UV_NONE, x->relevance = 90 - r->nnode, snprintf(x->cls, sizeof x->cls, "session"), snprintf(x->name, sizeof x->name, nm), snprintf(x->how, sizeof x->how, "the record the agent keeps of this session"), 1) : 0)
    UioeNode *x; char t[1400];
    for (int k = 1; k >= 0; k--) {
        size_t n = 0; int total = 0, shown = 0; t[0] = 0;
        for (int last = 1 << 30;;) { int b = -1; for (int i = 0; i < g_fc_nf; i++) if ((g_fc_f[i].edits > 0) == k && g_fc_f[i].seq < last && (b < 0 || g_fc_f[i].seq > g_fc_f[b].seq)) b = i;
            if (b < 0) break;
            last = g_fc_f[b].seq; total++; const char *p = g_fc_f[b].path; const size_t rl = strlen(cx->root); if (rl > 1 && !strncmp(p, cx->root, rl) && p[rl] == '/') p += rl + 1;
            if (n + strlen(p) + 3 < 150) { n += (size_t)snprintf(t + n, sizeof t - n, "%s%s", n ? ", " : "", p); shown++; } }
        if (total && FN("")) { snprintf(x->name, sizeof x->name, k ? "files changed" : "files only read"); char u[1460]; if (total > shown) snprintf(u, sizeof u, "%s (and %d more)", t, total - shown); else snprintf(u, sizeof u, "%s", t); ur_set_text(x, u); } }
    for (int last = 1 << 30, k = 0; k < 4; k++) { int b = -1; for (int i = 0; i < g_fc_nc; i++) if (g_fc_c[i].seq < last && (b < 0 || g_fc_c[i].seq > g_fc_c[b].seq)) b = i;
        if (b < 0) break;
        last = g_fc_c[b].seq; if (FN("")) { snprintf(x->name, sizeof x->name, g_fc_c[b].rc ? "command that failed (exit %d)" : "command (exit %d)", g_fc_c[b].rc); ur_set_text(x, g_fc_c[b].cmd); } }
    if (g_fc_fail[0] && FN("output of the last failure")) { const char *p = strchr(g_fc_fail, '\n'); p = p ? p + 1 : g_fc_fail; const size_t l = strlen(p); fc_cut(t, sizeof t, l > 180 ? p + l - 180 : p); const char *u = t; if (!strncmp(u, "Exit code ", 10) && strlen(u) < 16) u = "(no output)"; while (((unsigned char)*u & 0xC0) == 0x80) u++; ur_set_text(x, u); }
#undef FN
    r->total = r->nnode; r->status = r->nnode ? UR_OK : UR_EMPTY; if (!r->nnode) snprintf(r->notfound, sizeof r->notfound, "no tool ran in this session yet");
    return r->status;
}
static void kn_base(char *out, size_t cap);      /* app/knowledge.c, mais adiante na unidade */
static void kn_mask(const char *s, Buf *out);
static int cl_generic(const char *f) {      /* palavra que so diz "uma conversa anterior", sem assunto (ja sem acento) */
    static const char *const gen[] = {"sessao", "sessoes", "session", "conversa", "ontem", "passad", "semana", "ultima", "ultimo", "ante", "decid", "combin", "resolv", "projet", "project", "katana", "pedido", "fizemos", "fazer", "feito", "paramos", "yesterday", "last", NULL};
    for (int j = 0; gen[j]; j++) if (!strncmp(f, gen[j], strlen(gen[j]))) return 1;
    return 0;
}
/* termos do pedido, sem acento, com o radical (corta 2 letras das palavras longas) */
static int cl_terms(const UioeAsk *a, char o[24][48]) {
    int n = 0; const char *base = strrchr(a->root, '/'); base = base ? base + 1 : a->root;
    for (int i = 0; i < a->nterms && n < 24; i++) { char f[60]; fl_fold(a->terms[i], f, sizeof f); size_t l = strlen(f); if (l < 3 || cl_generic(f) || !strcasecmp(f, base)) continue;
        if (l > 6) f[l - 2] = 0;
        int dup = 0; for (int j = 0; j < n; j++) if (!strcmp(o[j], f)) dup = 1;
        if (!dup) snprintf(o[n++], 48, "%.47s", f); }
    return n;
}
static int cl_has(const char *h, size_t hl, const char *w) {      /* no comeco de uma palavra */
    const size_t l = strlen(w);
    for (const char *p = h; (p = (const char *)memmem(p, hl - (size_t)(p - h), w, l)) != NULL; p++) if (p == h || !isalnum((unsigned char)p[-1])) return 1;
    return 0;
}
typedef struct { double s; char file[600], proj[80], date[16]; char *req, *out; int ep; } ClHit;
static char *cl_quote(const char *b, const char *e, const char *head) {      /* o texto citado (> ...) depois de um titulo */
    const char *p = (const char *)memmem(b, (size_t)(e - b), head, strlen(head)); if (!p) return strdup("");
    char t[420]; size_t n = 0; p += strlen(head);
    while (p < e && *p == '\n') p++;
    while (p < e && *p == '>' && n + 2 < sizeof t) { p++; while (p < e && *p == ' ') p++; while (p < e && *p != '\n' && n + 2 < sizeof t) t[n++] = *p++; t[n++] = ' '; if (p < e) p++; }
    while (n && ((unsigned char)t[n - 1] & 0xC0) == 0x80) n--;
    if (n && (unsigned char)t[n - 1] >= 0xC0) n--;
    t[n] = 0; Buf m = {0}; kn_mask(t, &m); return m.p ? m.p : strdup(t);
}
static int cl_history(UioeCtx *cx, const UioeCall *q, UioeResult *r) {
    snprintf(r->source, sizeof r->source, "history.search");
#ifndef _WIN32
    const UioeAsk *a = &cx->s->cur->ask; const int resume = cx->s->cur->cls.sesscue == 2; char tm[24][48]; const int nt = cl_terms(a, tm);
    if (!nt && !resume) { r->status = UR_EMPTY; snprintf(r->notfound, sizeof r->notfound, "the request has no informative term to look up in the notes of earlier sessions"); return r->status; }
    char base[1300]; kn_base(base, sizeof base); const char *here = strrchr(cx->root, '/'); here = here && here[1] ? here + 1 : cx->root;
    ClHit H[3]; int nh = 0; memset(H, 0, sizeof H); const double t0 = now_sec(); int nf = 0, cut = 0; const long today = (long)(time(NULL) / 86400);
    struct dirent **pv = NULL; const int np = scandir(base, &pv, NULL, alphasort);
    for (int i = 0; i < np; i++) {
        char pd[1600]; snprintf(pd, sizeof pd, "%.1290s/%.255s", base, pv[i]->d_name); struct dirent **fv = NULL; const int n = pv[i]->d_name[0] == '.' || cut ? 0 : scandir(pd, &fv, NULL, alphasort);
        for (int j = n - 1; j >= 0; j--) {      /* da mais nova para a mais velha */
            const char *fnm = fv[j]->d_name; const size_t fl = strlen(fnm);
            if (!cut && fl > 13 && !strcmp(fnm + fl - 3, ".md") && fnm[4] == '-') {
                char fp[1900]; snprintf(fp, sizeof fp, "%s/%s", pd, fnm); size_t len = 0; char *t = mcp_slurp(fp, &len), *f = t ? (char *)malloc(len + 3) : NULL; nf++;
                if (f) {
                    char proj[80] = ""; const char *pl = strstr(t, "\nProject:"); if (pl) { char ln[500]; snprintf(ln, sizeof ln, "%.*s", (int)strcspn(pl + 9, "\n"), pl + 9); char *x = ux_trim(ln); size_t xl = strlen(x); while (xl > 1 && x[xl - 1] == '/') x[--xl] = 0; const char *b = strrchr(x, '/'); snprintf(proj, sizeof proj, "%.79s", b && b[1] ? b + 1 : x); }
                    const int mine = !strcmp(proj, here); const long dd = mem_days(fnm); const long age = dd >= 0 && today > dd ? today - dd : 0; int ep = 0;
                    for (char *b = strstr(t, "## Episode "); b && !(resume && !mine); ) {
                        char *e = strstr(b + 5, "\n## Episode "); const char *end = e ? e : t + len; ep++; const char *cm = strstr(b, "\n**Commands**"); const char *lim = cm && cm < end ? cm : end;
                        const char sv = *lim; *(char *)lim = 0; fl_fold(b, f, len + 3); *(char *)lim = sv; const size_t hl = strlen(f); int hit = 0; for (int k = 0; k < nt; k++) hit += cl_has(f, hl, tm[k]);
                        const int need = nt < 2 ? 1 : mine ? 2 : 3 > nt ? nt : 3;
                        if (resume ? mine : (hit >= need && (nt >= 2 || mine))) { const double s = resume && !hit ? 1.0 / (1 + age) + ep * 1e-6 : hit * (mine ? 1.5 : 1.0) + 1.0 / (1 + age / 30.0);
                            int at = nh < 3 ? nh : (s > H[2].s ? 2 : -1);
                            if (at >= 0) { if (nh < 3) nh++; else { free(H[2].req); free(H[2].out); } ClHit *x = &H[at]; x->s = s; x->ep = ep; snprintf(x->file, sizeof x->file, "%.300s/%.255s", pv[i]->d_name, fnm); snprintf(x->proj, sizeof x->proj, "%s", proj); snprintf(x->date, sizeof x->date, "%.10s", fnm); x->req = cl_quote(b, lim, "**Request**"); x->out = cl_quote(b, lim, "**Outcome**");
                                for (int k = at; k > 0 && H[k].s > H[k - 1].s; k--) { ClHit z = H[k]; H[k] = H[k - 1]; H[k - 1] = z; } } }
                        b = e ? e + 1 : NULL; } }
                free(t); free(f); if (!cx->det && (now_sec() - t0) * 1000 > q->deadline_ms) cut = 1; }
            free(fv[j]); }
        free(fv); free(pv[i]); }
    free(pv);
    for (int i = 0; i < nh; i++) { ClHit *h = &H[i]; UioeNode *x = i < 2 ? ur_node(r) : NULL;
        if (x) { const long dd = mem_days(h->date), age = dd >= 0 && today > dd ? today - dd : 0; x->kind = UN_FACT; x->line0 = h->ep; snprintf(x->cls, sizeof x->cls, "history"); snprintf(x->name, sizeof x->name, "%s", h->proj[0] ? h->proj : "?"); snprintf(x->vkey, sizeof x->vkey, "%s", h->date);
            snprintf(x->sig, sizeof x->sig, "%.155s", h->req); ur_set_text(x, h->out[0] ? h->out : "(no outcome recorded)"); x->conf = (int)(45 - age / 30); if (x->conf < 25) x->conf = 25;
            x->tier = 4; x->step = 3; x->relevance = 28 - i; x->ver = UV_NONE; snprintf(x->how, sizeof x->how, "session note %.150s", h->file); }
        free(h->req); free(h->out); }
    if (cut) snprintf(r->limits, sizeof r->limits, "history.search: only the %d newest notes were read (time)", nf);
    r->total = nh; r->status = !r->nnode ? UR_EMPTY : cut ? UR_PARTIAL : UR_OK; if (!r->nnode) snprintf(r->notfound, sizeof r->notfound, "no note of an earlier session matches the request");
#else
    (void)cx; (void)q; r->status = UR_UNAVAILABLE; snprintf(r->note, sizeof r->note, "session notes are not built on this platform");
#endif
    return r->status;
}
/* quantos termos do pedido estao no nome (vale 2) ou na descricao de uma skill */
static int cl_skill_score(const UioeAsk *a, const SkInfo *s) {
    char tm[24][48], nm[100], ds[320]; const int nt = cl_terms(a, tm); fl_fold(s->name, nm, sizeof nm); fl_fold(s->desc, ds, sizeof ds); int v = 0;
    for (int i = 0; i < nt; i++) v += cl_has(nm, strlen(nm), tm[i]) ? 2 : cl_has(ds, strlen(ds), tm[i]);
    return v;
}
static int cl_skill(UioeCtx *cx, const UioeCall *q, UioeResult *r) {
    (void)q; snprintf(r->source, sizeof r->source, "skill.match"); SkInfo *v = (SkInfo *)malloc(100 * sizeof *v); const int n = v ? sk_collect(v, 100) : 0; int used[2] = {-1, -1};
    for (int k = 0; k < 2; k++) { int b = -1, bs = 1; for (int i = 0; i < n; i++) { const int s = i == used[0] ? 0 : cl_skill_score(&cx->s->cur->ask, &v[i]); if (s > bs) { bs = s; b = i; } }
        if (b < 0) break;
        used[k] = b; UioeNode *x = ur_node(r); if (!x) break;
        x->kind = UN_FACT; x->line0 = k + 1; snprintf(x->cls, sizeof x->cls, "skill"); snprintf(x->name, sizeof x->name, "%s", v[b].name); ur_set_text(x, v[b].desc); x->conf = bs > 3 ? 70 : 55; x->tier = 3; x->step = 2; x->relevance = 50 - k; x->ver = UV_NONE; snprintf(x->how, sizeof x->how, "installed skill (%s)", v[b].origin ? "personal" : "of the project"); }
    free(v); r->total = r->nnode; r->status = r->nnode ? UR_OK : UR_EMPTY; if (!r->nnode) snprintf(r->notfound, sizeof r->notfound, "no installed skill matches the request");
    return r->status;
}
static int cl_recipes(UioeCtx *cx, const UioeCall *q, UioeResult *r) {
    (void)q; snprintf(r->source, sizeof r->source, "howto.recipes");
    static const struct { const char *t, *w; } K[] = {{"packages", "instalar install pacote pacotes package packages apt pip npm"}, {"logs", "log logs journalctl"}, {"sudo", "sudo root permissao permission"}, {"script", "script scripts shell"}, {"linux", "disco memoria processo processos porta disk memory process port linux"}, {"files", "copiar mover renomear compactar copy move rename zip"}};
    char ft[2100]; fl_fold(cx->s->cur->ask.text, ft, sizeof ft); int b = -1, bs = 0;
    for (size_t i = 0; i < sizeof K / sizeof *K; i++) { char w[200]; snprintf(w, sizeof w, "%s", K[i].w); int s = 0; for (char *sv = NULL, *t = strtok_r(w, " ", &sv); t; t = strtok_r(NULL, " ", &sv)) if (cl_has(ft, strlen(ft), t)) s++; if (s > bs) { bs = s; b = (int)i; } }
    for (size_t i = 0; b >= 0 && i < sizeof g_howto / sizeof *g_howto; i++) if (!strcmp(g_howto[i].t, K[b].t)) { UioeNode *x = ur_node(r); if (!x) break;
        x->kind = UN_FACT; snprintf(x->cls, sizeof x->cls, "recipe"); snprintf(x->name, sizeof x->name, "%s", K[b].t); const char *p = strstr(g_howto[i].s, ": "); ur_set_text(x, p ? p + 2 : g_howto[i].s); x->conf = 50; x->tier = 4; x->step = 3; x->relevance = 20; x->ver = UV_NONE; snprintf(x->how, sizeof x->how, "built-in recipe"); }
    r->total = r->nnode; r->status = r->nnode ? UR_OK : UR_EMPTY; if (!r->nnode) snprintf(r->notfound, sizeof r->notfound, "no built-in recipe for this subject"); return r->status;
}
