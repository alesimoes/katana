/* ---------- organizer/organizer.c: ferramenta Organizer, avisos e katana organizer (docs/organizer.md) ----------
 * O assistente pessoal: tarefas, lembretes, agenda, notas, contatos, rotinas e o resumo do dia. Tudo local, no arquivo de store.c. Nada sai da
 * maquina: e-mail e calendario de fora so por um servidor MCP com cartao de conector (uioe/card.c, somente leitura por padrao).
 * Reaproveita: o cron de tools/schedule.c (rotinas), a notificacao de tools/notify.c (avisos) e a entrega com o agente ocioso (ct_idle_line).
 *   og_idle(line, cap)   chamado com a sessao ociosa: mostra os avisos vencidos; 1 = ha uma rotina para entregar ao modelo, em line
 *   og_tick()            katana organizer tick: o mesmo sem sessao (cron ou timer do sistema), so notificacao
 * Campo fired de cada item: ate que instante os avisos dele ja foram dados. Quem avisa grava fired com o arquivo travado, antes de mostrar: duas
 * sessoes nunca avisam a mesma coisa. */
#define OG_LATE (12 * 3600.0)      /* rotina perdida ha mais que isso (sem sessao aberta) espera a proxima vez */
static void js_escape(Buf *b, const char *s, size_t n);      /* app/server.c */
static const char *mem_secret(const char *t);                 /* agent/memory.c */
static void ux_org_note(Buf *b);                              /* uioe/card.c */
static int g_og_ext;               /* o resultado trouxe texto escrito por outra pessoa: grd_note marca a conversa */

/* argumento de texto; lista vira "a, b" */
static char *og_arg(const char *js, const char *end, const char *k) {
    const char *a, *b; if (!ct_find(js, end, k, &a, &b)) return NULL;
    if (*a != '[') return ct_str(js, end, k);
    Buf o = {0}; buf_str(&o, "");
    for (const char *p = a + 1; p < b; ) { while (p < b && (isspace((unsigned char)*p) || *p == ',')) p++; if (p >= b || *p == ']') break; const char *e = ct_skip(p, b); if (!e || e == p) break;
        if (o.n) buf_str(&o, ", ");
        if (*p == '"') { char *s = ct_unquote(p, e, NULL); buf_str(&o, s); free(s); } else buf_add(&o, p, (size_t)(e - p));
        p = e; }
    return o.p;
}
static void og_flat(char *s) { for (; *s; s++) if ((unsigned char)*s < 32) *s = ' '; }
static void og_hm(int sec, char o[8]) { snprintf(o, 8, "%02d:%02d", sec / 3600 % 24, sec / 60 % 60); }
static int og_done(const OgIt *it) { return og_has(it, "done"); }

/* ---- linhas de resultado ---- */
static void og_when_txt(const OgIt *it, const OgOcc *o, char *b, size_t cap) {      /* hora local; compromisso com fim */
    char a[40]; int isd; const int du = og_dur(it, &isd);
    if (o->w.sec < 0) { og_wshow(o->w, a); if (it->kind == 'e' && du > 1) { char c[40]; const OgW l = {o->w.day + du - 1, -1}; snprintf(b, cap, "%s to %s (all day)", a, og_wshow(l, c)); } else snprintf(b, cap, "%s%s", a, it->kind == 'e' ? " (all day)" : ""); return; }
    const OgW s = og_wall(o->s, ""), e = og_wall(o->e, ""); og_wshow(s, a);
    if (it->kind == 'e' && o->e > o->s) { char c[40]; og_wshow(e, c); snprintf(b, cap, "%s-%s", a, e.day == s.day ? c + 15 : c); } else snprintf(b, cap, "%s", a);
}
static void og_item(Buf *b, const OgIt *it, const OgOcc *occ) {      /* uma linha */
    char w[120] = ""; OgOcc o; if (occ) og_when_txt(it, occ, w, sizeof w); else if (it->kind != 'n' && it->kind != 'c' && it->kind != 'u' && og_occ(it, -1e11, 1e11, 1, &o, 1)) og_when_txt(it, &o, w, sizeof w);
    og_pf(b, "%-4s ", it->id); if (it->kind == 't') buf_str(b, og_done(it) ? "[x] " : "[ ] ");
    if (it->kind == 'c') { og_pf(b, "%s", og_get(it, "title")); static const char *const K[] = {"email", "phone", "birthday", NULL}; for (int i = 0; K[i]; i++) if (og_has(it, K[i])) og_pf(b, "  %s: %s", K[i], og_get(it, K[i])); }
    else if (it->kind == 'u') og_pf(b, "cron %s  %s", og_get(it, "cron"), og_get(it, "title"));
    else { if (*w) og_pf(b, "%s%s  ", it->kind == 't' ? "due " : "", w); buf_str(b, og_get(it, "title")); }
    if (og_has(it, "priority") && strcmp(og_get(it, "priority"), "normal")) og_pf(b, "  (%s priority)", og_get(it, "priority"));
    if (og_has(it, "location")) og_pf(b, "  at %s", og_get(it, "location"));
    if (og_has(it, "tags")) og_pf(b, "  #%s", og_get(it, "tags"));
    if (og_has(it, "repeat")) { OgRule r; const char *rp = og_get(it, "repeat"); og_pf(b, "  repeats %s%s", rp, og_rule(rp, &r) && !r.unsup ? "" : " (not expanded: only the first date is shown)"); }
    if (it->kind == 'r' && og_done(it)) buf_str(b, "  (done)");
    if (it->kind != 'n' && og_has(it, "text")) buf_str(b, "  (has text)");
    if (og_has(it, "ext")) { buf_str(b, "  [from outside]"); g_og_ext = 1; }
    buf_str(b, "\n");
}
static void og_show(Buf *b, const OgIt *it, double now) {
    og_item(b, it, NULL); OgOcc o;
    static const char *const K[] = {"people", "remind", "tz", "exdate", "src", "done", NULL}; static const char *const L[] = {"people", "reminds (minutes before)", "time zone", "skipped dates", "imported from", "done", NULL};
    for (int i = 0; K[i]; i++) if (og_has(it, K[i])) og_pf(b, "  %s: %s\n", L[i], og_get(it, K[i]));
    if (og_has(it, "repeat") && og_next(it, now, &o)) { char w[120]; og_when_txt(it, &o, w, sizeof w); og_pf(b, "  next: %s\n", w); }
    if (it->kind == 'u') { CtCron c; char e[300]; memset(&c, 0, sizeof c); if (!ct_sc_parse(og_get(it, "cron"), &c, e, sizeof e)) { char t[48]; ct_sc_fmt(ct_sc_next(&c, now), t, sizeof t); og_pf(b, "  next: %s\n", t); } }
    if (og_has(it, "text")) { buf_str(b, "  ---\n"); buf_str(b, og_get(it, "text")); buf_str(b, "\n"); }
}
typedef struct { OgOcc o; const OgIt *it; } OgAt;
static int og_at_cmp(const void *a, const void *b) { const OgAt *x = a, *y = b; return x->o.s < y->o.s ? -1 : x->o.s > y->o.s ? 1 : (int)(x->it < y->it ? -1 : 1); }
/* tudo o que ha de um tipo em [a, b), em ordem de hora */
static OgAt *og_range(const OgDb *db, char kind, double a, double b, int *n) {
    OgAt *v = NULL; int cap = 0; *n = 0; OgOcc o[400];
    for (int i = 0; i < db->n; i++) { const OgIt *it = &db->it[i]; if (it->kind != kind || (kind != 'e' && og_done(it))) continue;
        const int k = og_occ(it, a, b, kind != 'e', o, 400); if (*n + k > cap) { cap = (*n + k) * 2; v = (OgAt *)realloc(v, sizeof *v * (size_t)cap); }
        for (int j = 0; j < k; j++) { v[*n].o = o[j]; v[(*n)++].it = it; } }
    if (*n) qsort(v, (size_t)*n, sizeof *v, og_at_cmp);
    return v;
}
static double og_day0(int day) { const OgW w = {day, 0}; return og_ep(w, ""); }

/* ---- o resumo do dia ---- */
static void og_sect(Buf *b, const char *t, const OgAt *v, int n, int lim) { if (!n) return; og_pf(b, "%s:\n", t); for (int i = 0; i < n && i < lim; i++) { buf_str(b, "  "); og_item(b, v[i].it, &v[i].o); } if (n > lim) og_pf(b, "  ... %d more\n", n - lim); }
static void og_summary(const OgDb *db, OgW day, double now, Buf *b) {
    const double a = og_day0(day.day), z = og_day0(day.day + 1), z7 = og_day0(day.day + 8); const int today = day.day == og_wall(now, "").day; char d[40], t[24]; OgW dd = day; dd.sec = -1; int n, m, any = 0; OgAt *v;
    og_wshow(dd, d); og_pf(b, "Summary of %s%s", d, today ? " (today" : ""); if (today) og_pf(b, ", now %s)", og_wstr(og_wall(now, ""), t) + 11); buf_str(b, "\n");
    v = og_range(db, 'e', a, z, &n); og_sect(b, "Events", v, n, 40); any += n;
    for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) if (v[i].o.w.sec >= 0 && v[j].o.w.sec >= 0 && v[j].o.s < v[i].o.e) og_pf(b, "  conflict: %s overlaps %s\n", v[i].it->id, v[j].it->id);
    free(v);
    if (today) {      /* atrasadas: a data ja passou (com hora: a hora ja passou) */
        int k = 0; for (int i = 0; i < db->n; i++) { const OgIt *it = &db->it[i]; OgOcc o; if (it->kind != 't' || og_done(it) || !og_occ(it, -1e11, 1e11, 1, &o, 1) || (o.w.sec < 0 ? o.w.day >= day.day : o.s >= now)) continue; if (!k++) buf_str(b, "Overdue tasks:\n"); if (k <= 30) { buf_str(b, "  "); og_item(b, it, &o); } }
        if (k > 30) og_pf(b, "  ... %d more\n", k - 30);
        any += k; }
    v = og_range(db, 't', a, z, &n); m = 0; for (int i = 0; i < n; i++) if (!today || v[i].o.w.sec < 0 || v[i].o.s >= now) v[m++] = v[i];
    og_sect(b, "Tasks due", v, m, 30); any += m; free(v);
    v = og_range(db, 'r', a, z, &n); og_sect(b, "Reminders", v, n, 30); any += n; free(v);
    { int y, mo, da, k = 0; og_civil(day.day, &y, &mo, &da); char md[8]; snprintf(md, sizeof md, "%02d-%02d", mo, da); for (int i = 0; i < db->n; i++) { const char *bd = og_get(&db->it[i], "birthday"); const size_t l = strlen(bd); if (db->it[i].kind == 'c' && l >= 5 && !strcmp(bd + l - 5, md)) { if (!k++) buf_str(b, "Birthdays:\n"); og_pf(b, "  %-4s %s", db->it[i].id, og_get(&db->it[i], "title")); if (l == 10) og_pf(b, " (%d years)", y - atoi(bd)); buf_str(b, "\n"); if (og_has(&db->it[i], "ext")) g_og_ext = 1; } } any += k; }
    if (!any) buf_str(b, "Nothing scheduled for this day.\n");
    if (today) { int k = 0, open = 0; for (int i = 0; i < db->n; i++) { const OgIt *it = &db->it[i]; if (it->kind != 't' || og_done(it)) continue; if (og_has(it, "start")) continue; if (strcmp(og_get(it, "priority"), "high")) { open++; continue; } if (!k++) buf_str(b, "High priority, no date:\n"); if (k <= 15) { buf_str(b, "  "); og_item(b, it, NULL); } } if (open) og_pf(b, "Other open tasks without a date: %d\n", open); }
    v = og_range(db, 'e', z, z7, &n); og_sect(b, "Next 7 days", v, n, 10); free(v);
    v = og_range(db, 't', z, z7, &n); og_sect(b, "Tasks due in the next 7 days", v, n, 10); free(v);
    ux_org_note(b);
}

/* ---- avisos ---- */
/* o ultimo aviso do item em (from, to]: o instante em que devia sair, 0 = nenhum. o = a ocorrencia */
static double og_alarm_in(const OgIt *it, double from, double to, OgOcc *oc) {
    if (og_done(it)) return 0;
    char rm[200]; snprintf(rm, sizeof rm, "%s", it->kind == 'r' ? "0" : og_get(it, "remind")); double best = 0; static OgOcc o[512];
    for (char *sv = NULL, *q = strtok_r(rm, ",", &sv); q; q = strtok_r(NULL, ",", &sv)) {
        if (*q == '@') { OgW w; if (!og_wparse(q + 1, &w)) continue; const double t = og_ep(w, ""); if (t > from && t <= to && t > best && og_occ(it, -1e11, 1e11, 1, oc, 1)) best = t; continue; }
        const double off = atof(q) * 60; double a = from + off; const double b = to + off; if (og_has(it, "repeat") && a < b - 370 * 86400.0) a = b - 370 * 86400.0;
        const int n = og_occ(it, a + 1, b + 1, 1, o, 512); if (n && o[n - 1].s - off > best) { best = o[n - 1].s - off; *oc = o[n - 1]; } }
    return best;
}
static double og_alarm_next(const OgIt *it, double now) {      /* o proximo aviso depois de now, 0 = nenhum */
    if (it->kind == 'u') { CtCron c; char e[300]; memset(&c, 0, sizeof c); return ct_sc_parse(og_get(it, "cron"), &c, e, sizeof e) ? 0 : ct_sc_next(&c, now); }
    if ((it->kind != 'r' && it->kind != 'e' && it->kind != 't') || og_done(it)) return 0;
    char rm[200]; snprintf(rm, sizeof rm, "%s", it->kind == 'r' ? "0" : og_get(it, "remind")); double best = 0; OgOcc o;
    for (char *sv = NULL, *q = strtok_r(rm, ",", &sv); q; q = strtok_r(NULL, ",", &sv)) { double t = 0; OgW w; if (*q == '@') { if (og_wparse(q + 1, &w)) t = og_ep(w, ""); } else if (og_next(it, now + atof(q) * 60, &o)) t = o.s - atof(q) * 60; if (t > now && (!best || t < best)) best = t; }
    return best;
}
typedef struct { char id[14], title[100], msg[320]; double old; int ext; } OgFire;
static void og_fire_text(const OgIt *it, const OgOcc *o, double at, double now, OgFire *f) {
    char w[120]; og_when_txt(it, o, w, sizeof w); snprintf(f->id, sizeof f->id, "%s", it->id); f->old = atof(og_get(it, "fired")); f->ext = og_has(it, "ext");
    snprintf(f->title, sizeof f->title, "%s%s", it->kind == 'r' ? "Reminder" : it->kind == 't' ? "Task due" : "Event", now - at > 300 ? " (late)" : "");
    char tt[180]; snprintf(tt, sizeof tt, "%.*s", (int)og_u8cut(og_get(it, "title"), strlen(og_get(it, "title")) < 120 ? strlen(og_get(it, "title")) : 120), og_get(it, "title"));
    snprintf(f->msg, sizeof f->msg, "%s: %s%s%.60s", w, tt, og_has(it, "location") ? ", at " : "", og_get(it, "location")); og_flat(f->msg); f->msg[og_u8cut(f->msg, strlen(f->msg))] = 0;
}
/* rotina que venceu em (fired, now], ha no maximo OG_LATE */
static int og_routine_due(const OgIt *it, const char *mark, double now) {
    CtCron c; char e[300]; memset(&c, 0, sizeof c); if (it->kind != 'u' || ct_sc_parse(og_get(it, "cron"), &c, e, sizeof e)) return 0;
    double from = atof(og_get(it, mark)); if (from < now - OG_LATE) from = now - OG_LATE;
    const double t = ct_sc_next(&c, from); return t > 0 && t <= now;
}
/* recolhe e marca o que venceu. line != NULL: tambem uma rotina, pronta para o modelo. next = quando olhar de novo. Devolve quantos avisos */
static int og_claim(double now, OgFire *f, int max, char *line, size_t cap, int *routine, double *next) {
    OgDb db; char err[400]; int n = 0, due = 0; OgOcc o; *routine = 0; *next = 0;
    if (!og_open(&db, 0, err, sizeof err)) return 0;      /* sem trava: quase sempre nao ha nada */
    for (int i = 0; i < db.n && !due; i++) { const OgIt *it = &db.it[i]; if (it->kind == 'r' || it->kind == 'e' || it->kind == 't') due = og_alarm_in(it, atof(og_get(it, "fired")), now, &o) > 0; else due = og_routine_due(it, line ? "fired" : "told", now); }
    if (due) {
        og_free(&db); if (!og_open(&db, 1, err, sizeof err)) return 0;
        for (int i = 0; i < db.n; i++) { OgIt *it = &db.it[i];
            if (it->kind == 'u') { if (line ? *routine : n >= max) continue; if (!og_routine_due(it, line ? "fired" : "told", now)) continue;
                if (line) { *routine = 1; snprintf(line, cap, "[scheduled task (routine %s \"%s\"): the user set up this routine earlier; the user is not typing now]\n%s", it->id, og_get(it, "title"), og_get(it, "text")); og_setn(it, "fired", now); }
                else { memset(&f[n], 0, sizeof *f); snprintf(f[n].id, sizeof f->id, "%s", it->id); f[n].old = atof(og_get(it, "told")); snprintf(f[n].title, sizeof f->title, "Routine due"); snprintf(f[n].msg, sizeof f->msg, "%.200s (runs when a katana conversation is open)", og_get(it, "title")); og_setn(it, "told", now); n++; }
                continue; }
            if ((it->kind != 'r' && it->kind != 'e' && it->kind != 't') || n >= max) continue;
            const double at = og_alarm_in(it, atof(og_get(it, "fired")), now, &o); if (at > 0) { og_fire_text(it, &o, at, now, &f[n++]); og_setn(it, "fired", now); if (it->kind == 'r' && !og_next(it, now, &o)) { char d[24]; OgW w = og_wall(now, ""); w.sec = -1; og_set(it, "done", og_wstr(w, d)); } } }
        if ((n || *routine) && !og_save(&db, err, sizeof err)) { fprintf(stderr, "organizer: %s\n", err); n = 0; *routine = 0; }      /* sem gravar nao avisa: repetiria para sempre */
    }
    for (int i = 0; i < db.n; i++) { const double t = og_alarm_next(&db.it[i], now); if (t > 0 && (!*next || t < *next)) *next = t; }
    og_free(&db); return n;
}
static void og_unclaim(const OgFire *f) {      /* a notificacao falhou: o aviso continua pendente */
    OgDb db; char err[400]; if (!og_open(&db, 1, err, sizeof err)) return;
    OgIt *it = og_byid(&db, f->id); if (it) { og_setn(it, it->kind == 'u' ? "told" : "fired", f->old); if (it->kind == 'r') og_set(it, "done", NULL); og_save(&db, err, sizeof err); }
    og_free(&db);
}
static int og_idle(char *line, size_t cap) {
    static double next = -1; static long long sz = -1, mt = -1; static OgFire f[20];
    if (g_hl || (!getenv("KATANA_UI") && !K_ISATTY(0) && !getenv("KATANA_ORGANIZER_IDLE"))) return 0;      /* so com alguem na conversa: headless, testes e geracao de dados ficam fora */
    char p[1200]; struct stat st; og_path(p, sizeof p); if (stat(p, &st) != 0) return 0;
    const double now = ct_sched_now(); const long long m = (long long)st.st_mtime;
    if (next >= 0 && sz == (long long)st.st_size && mt == m && (next == 0 || now < next)) return 0;
    int rt; const int n = og_claim(now, f, 20, line, cap, &rt, &next);
    if (n >= 20 || rt) next = now;      /* pode haver mais */
    if (stat(p, &st) == 0) { sz = (long long)st.st_size; mt = time(NULL) - st.st_mtime < 2 ? -1 : (long long)st.st_mtime; }      /* gravado agora: a data de 1 s nao distingue outra gravacao */
    for (int i = 0; i < n; i++) { int s, u; char t[120]; snprintf(t, sizeof t, "katana: %s", f[i].title); ct_nt_show(t, f[i].msg, &s, &u); if (!u) fprintf(stderr, "\n%s[%s] %s%s\n", CE(C_CYAN), f[i].title, f[i].msg, CE(C_RESET)); }
    return rt;
}
static int og_tick(void) {
    static OgFire f[50]; double next; int rt, bad = 0;
    if (!ct_nt_channel()) { fprintf(stderr, "organizer tick: no way to show a notification here (notify-send not found, or KATANA_NO_NOTIFY is set); nothing was marked as shown\n"); return 1; }
    const int n = og_claim(ct_sched_now(), f, 50, NULL, 0, &rt, &next);
    for (int i = 0; i < n; i++) { int s, u; char t[120]; snprintf(t, sizeof t, "katana: %s", f[i].title); ct_nt_show(t, f[i].msg, &s, &u); if (!s && !u) { og_unclaim(&f[i]); bad = 1; } else printf("%s  %s: %s\n", f[i].id, f[i].title, f[i].msg); }
    if (bad) fprintf(stderr, "organizer tick: a notification failed; it stays pending\n");
    return bad;
}

/* ---- a ferramenta ---- */
static const char CT_ORGANIZER_DESC[] =
    "The user's personal organizer on this machine: tasks, reminders, calendar events, notes, contacts and routines, kept across sessions. "
    "Use it when the user asks what they have to do, to schedule or remember something for a date, or for a summary of the day; not for your own plan (TodoWrite). "
    "action: summary (the day: events, tasks, reminders, birthdays, conflicts), add, list, show, search, update, done, reopen, delete (with `when` on a repeating item: only that date), "
    "restore, import and export (iCalendar .ics files). kind: task (when = due date), reminder (when = time of the notification), event (when, end, location, people), note, contact, "
    "routine (a prompt in `text` given to you on a schedule, with `cron`). Dates are local. Reminders are shown while a katana conversation is open. "
    "Nothing is sent to anyone: people of an event are only written down. External mail and calendars are MCP servers.";
static const char CT_ORGANIZER_PROPS[] =
    "\"action\": {\"type\": \"string\", \"description\": \"summary, add, list, show, search, update, done, reopen, delete, restore, import or export.\"}, "
    "\"kind\": {\"type\": \"string\", \"description\": \"task, reminder, event, note, contact or routine (add, list, export).\"}, "
    "\"id\": {\"type\": \"string\", \"description\": \"The item, as listed: t12, e3.\"}, "
    "\"title\": {\"type\": \"string\", \"description\": \"What it is, or the contact's name.\"}, "
    "\"text\": {\"type\": \"string\", \"description\": \"Body of a note, details, or the prompt of a routine.\"}, "
    "\"when\": {\"type\": \"string\", \"description\": \"YYYY-MM-DD, YYYY-MM-DD HH:MM, HH:MM, tomorrow 09:00, friday 14:00, +30m, +3d.\"}, "
    "\"end\": {\"type\": \"string\", \"description\": \"End of an event: a time, a date (last day of an all-day event), or +90m.\"}, "
    "\"repeat\": {\"type\": \"string\", \"description\": \"daily, weekdays, weekly, biweekly, monthly, yearly, none, or an RRULE.\"}, "
    "\"until\": {\"type\": \"string\", \"description\": \"Last day of the repetition.\"}, "
    "\"remind\": {\"type\": \"string\", \"description\": \"Minutes before (15, or 1440,15), or a date and time, for an event or task.\"}, "
    "\"location\": {\"type\": \"string\"}, \"people\": {\"type\": \"string\"}, "
    "\"priority\": {\"type\": \"string\", \"description\": \"high, normal or low.\"}, \"tags\": {\"type\": \"string\"}, "
    "\"email\": {\"type\": \"string\"}, \"phone\": {\"type\": \"string\"}, \"birthday\": {\"type\": \"string\", \"description\": \"YYYY-MM-DD or MM-DD.\"}, "
    "\"cron\": {\"type\": \"string\", \"description\": \"Routine: minute hour day month weekday, e.g. 0 8 * * 1-5.\"}, "
    "\"query\": {\"type\": \"string\", \"description\": \"Words to search.\"}, "
    "\"from\": {\"type\": \"string\", \"description\": \"First day of a list (default today for events).\"}, "
    "\"to\": {\"type\": \"string\", \"description\": \"Last day of a list (default 7 days on).\"}, "
    "\"file_path\": {\"type\": \"string\", \"description\": \"The .ics file to import or export.\"}, "
    "\"limit\": {\"type\": \"integer\", \"description\": \"Most lines to list (default 50).\"}";
static const char CT_ORGANIZER_REQ[] = "\"action\"";

static char og_kind(const char *s) {
    if (!s) return 0;
    static const struct { const char *n; char k; } K[] = {{"task", 't'}, {"todo", 't'}, {"reminder", 'r'}, {"event", 'e'}, {"appointment", 'e'}, {"meeting", 'e'}, {"calendar", 'e'}, {"agenda", 'e'}, {"note", 'n'}, {"contact", 'c'}, {"routine", 'u'}, {NULL, 0}};
    for (int i = 0; K[i].n; i++) { const size_t l = strlen(K[i].n); if (!strncasecmp(s, K[i].n, l) && (!s[l] || !strcasecmp(s + l, "s"))) return K[i].k; }
    return '?';
}
#define OG_FAIL(...) do { snprintf(err, ecap, __VA_ARGS__); return 0; } while (0)
/* poe no item os campos da chamada (add e update). 0 = erro, em err */
static int og_fields(OgIt *it, const char *js, const char *end, double now, char *err, size_t ecap) {
    static const struct { const char *k; size_t max; const char *kinds; } T[] = {{"title", 300, "trencu"}, {"text", 8000, "trencu"}, {"location", 300, "e"}, {"people", 1000, "e"}, {"tags", 200, "trencu"}, {"email", 300, "c"}, {"phone", 200, "c"}, {NULL, 0, NULL}};
    for (int i = 0; T[i].k; i++) {
        char *v = og_arg(js, end, T[i].k); if (!v && i == 1 && it->kind == 'u') v = og_arg(js, end, "prompt"); if (!v && i == 0) v = og_arg(js, end, "name");
        if (!v) continue;
        const char *sec = mem_secret(v); const size_t l = strlen(v); const int kd = strchr(T[i].kinds, it->kind) != NULL; if (i != 1) og_flat(v);
        if (kd && !sec && l <= T[i].max) og_set(it, T[i].k, v + strspn(v, " \n"));
        free(v);
        if (!kd) OG_FAIL("a %s has no %s", og_kname(it->kind), T[i].k);
        if (sec) OG_FAIL("not saved: %s looks like %s; katana does not store secrets in the organizer", T[i].k, sec);
        if (l > T[i].max) OG_FAIL("%s is too long (%zu bytes, maximum %zu); keep long text in a file and note its path", T[i].k, l, T[i].max); }
    char *v; OgW w, s = {0, -1}; char b[24]; const int timed = it->kind == 't' || it->kind == 'r' || it->kind == 'e';
    char *rep = og_arg(js, end, "repeat"), *unt = og_arg(js, end, "until"), *cron = og_arg(js, end, "cron"), *wh = og_arg(js, end, "when"); if (!wh) wh = og_arg(js, end, "start"); if (!wh) wh = og_arg(js, end, "due");
    int ok = 1; char rr[520] = "";
#define OG_BAD(...) do { snprintf(err, ecap, __VA_ARGS__); ok = 0; goto out; } while (0)
    if (it->kind == 'u') {      /* rotina: cron, ou hora + daily/weekdays/weekly */
        char cr[340] = ""; if (cron && *cron) snprintf(cr, sizeof cr, "%s", cron);
        else if (wh && *wh) { if (!og_when(wh, now, NULL, &w) || w.sec < 0) OG_BAD("a routine needs `cron` (0 8 * * 1-5), or `when` with a time and `repeat`");
            const char *r = rep ? rep : "daily"; char dw[8]; if (!strcasecmp(r, "daily")) snprintf(dw, sizeof dw, "*"); else if (!strcasecmp(r, "weekdays")) snprintf(dw, sizeof dw, "1-5"); else if (!strcasecmp(r, "weekly")) snprintf(dw, sizeof dw, "%d", og_wday(w.day)); else OG_BAD("a routine repeats daily, weekdays or weekly; for anything else give `cron`");
            snprintf(cr, sizeof cr, "%d %d * * %s", w.sec / 60 % 60, w.sec / 3600, dw); }
        if (*cr) { CtCron c; memset(&c, 0, sizeof c); char ce[400]; if (ct_sc_parse(cr, &c, ce, sizeof ce)) OG_BAD("%s", ce + (strncmp(ce, "error: ", 7) ? 0 : 7)); if (ct_sc_next(&c, now) <= 0) OG_BAD("the cron expression '%s' never matches a date", cr); og_set(it, "cron", c.expr); }
        goto out; }
    if (cron && *cron) OG_BAD("only a routine has cron; use when and repeat");
    if (!timed && ((wh && *wh) || (rep && *rep))) OG_BAD("a %s has no date; use a task, reminder or event", og_kname(it->kind));
    if (timed) {
        if (wh && !*wh && it->kind == 't') { og_set(it, "start", NULL); og_set(it, "tz", NULL); og_set(it, "repeat", NULL); og_set(it, "remind", NULL); }
        else if (wh) {
            if (!og_when(wh, now, NULL, &w)) OG_BAD("could not read when '%s': " OG_WHEN_HELP, wh);
            if (it->kind == 'r' && w.sec < 0) w.sec = 9 * 3600;      /* lembrete so com a data: 9h */
            if (it->kind == 'e') { int isd; const int du = og_dur(it, &isd); if (w.sec < 0 && !(isd && du)) og_set(it, "dur", "1d"); else if (w.sec >= 0 && (isd || !og_has(it, "dur"))) og_set(it, "dur", "3600"); }
            og_set(it, "start", og_wstr(w, b)); og_set(it, "tz", NULL); og_setn(it, "fired", now); }
        og_wparse(og_get(it, "start"), &s);
        if (rep) { if (!og_repeat(rep, unt, now, rr, sizeof rr, err, ecap)) { ok = 0; goto out; } if (*rr && !og_has(it, "start")) OG_BAD("repeat needs `when`"); og_set(it, "repeat", rr); }
        else if (unt && *unt) OG_BAD("until needs `repeat`"); }
    if ((v = og_arg(js, end, "end"))) {
        int bad = it->kind != 'e' || !og_has(it, "start") || !og_when(v, now, &s, &w), neg = 0;
        if (!bad) { if (s.sec < 0) { neg = w.day < s.day; snprintf(b, sizeof b, "%dd", w.day - s.day + 1); } else if (w.sec < 0) bad = 1; else { const char *tz = og_get(it, "tz"); const double du = og_ep(w, tz) - og_ep(s, tz); neg = du < 0; snprintf(b, sizeof b, "%.0f", du); } if (!bad && !neg) og_set(it, "dur", b); }
        free(v); if (neg) OG_BAD("the end is before the start"); if (bad) OG_BAD("bad end: an event with a time ends at a time (10:30, 2026-12-28 10:30) or after a while (+90m); an all-day event ends on a date"); }
    if ((v = og_arg(js, end, "remind"))) {
        char o[120] = ""; int bad = it->kind != 't' && it->kind != 'e'; size_t n = 0; char *p = v; while (*p == ' ') p++;
        if (!bad && *p && strcasecmp(p, "none")) { if (!og_has(it, "start")) { free(v); OG_BAD("remind needs `when`"); }
            if (strspn(p, "0123456789, ") == strlen(p)) { for (char *sv = NULL, *q = strtok_r(p, ", ", &sv); q && n < 60; q = strtok_r(NULL, ", ", &sv)) { const long m = atol(q); if (m > 60 * 1440) bad = 1; n += (size_t)snprintf(o + n, sizeof o - n, "%s%ld", n ? "," : "", m); } }
            else if (og_has(it, "repeat") || !og_when(p, now, NULL, &w)) bad = 1;
            else { if (w.sec < 0) w.sec = 9 * 3600; snprintf(o, sizeof o, "@%s", og_wstr(w, b)); } }
        free(v); if (bad) OG_BAD("bad remind: minutes before (15, or 1440,15; at most 60 days), or a date and time for an item that does not repeat; only tasks and events have it"); og_set(it, "remind", o); og_setn(it, "fired", now); }
    if ((v = og_arg(js, end, "priority"))) { const int hi = !strcasecmp(v, "high"), lo = !strcasecmp(v, "low"), no = !*v || !strcasecmp(v, "normal"); free(v); if (it->kind != 't' && !no) OG_BAD("only a task has a priority"); if (!hi && !lo && !no) OG_BAD("priority is high, normal or low"); og_set(it, "priority", hi ? "high" : lo ? "low" : NULL); }
    if ((v = og_arg(js, end, "birthday"))) { int y = 2000, m = 0, d = 0; const int full = sscanf(v, "%4d-%2d-%2d", &y, &m, &d) == 3; if (!full) { y = 2000; m = d = 0; sscanf(v, "%2d-%2d", &m, &d); } const int bad = it->kind != 'c' || (*v && !og_date_ok(y, m, d)); char bd[24] = ""; if (*v) { if (full) snprintf(bd, sizeof bd, "%04d-%02d-%02d", y, m, d); else snprintf(bd, sizeof bd, "%02d-%02d", m, d); } free(v); if (bad) OG_BAD("birthday is YYYY-MM-DD or MM-DD, for a contact"); og_set(it, "birthday", bd); }
out:
    free(rep); free(unt); free(cron); free(wh); return ok;
#undef OG_BAD
}
static int og_match(const OgIt *it, const char *q, int any) {      /* todas as palavras (ou alguma) no texto do item, sem acento nem maiuscula */
    static char t[12000], f[12000], qf[400]; static const char *const K[] = {"title", "text", "location", "people", "tags", "email", "phone", NULL}; size_t n = 0; t[0] = 0;
    for (int i = 0; K[i] && n + 1 < sizeof t; i++) { n += (size_t)snprintf(t + n, sizeof t - n, "%s ", og_get(it, K[i])); if (n >= sizeof t) n = sizeof t - 1; }
    fl_fold(t, f, sizeof f); fl_fold(q, qf, sizeof qf); int hit = 0, w = 0;
    for (char *sv = NULL, *p = strtok_r(qf, " ,;\t\n", &sv); p; p = strtok_r(NULL, " ,;\t\n", &sv)) { if (any && strlen(p) < 3) continue; w++; if (strstr(f, p)) hit++; }
    return w && (any ? hit > 0 : hit == w);
}
static void og_conflicts(const OgDb *db, const OgIt *it, double now, Buf *b) {      /* o compromisso bate com outro? */
    OgOcc o[60], p; if (it->kind != 'e') return;
    const int n = og_occ(it, now, now + 366 * 86400.0, 0, o, 60); int said = 0;
    for (int i = 0; i < db->n && said < 5; i++) { const OgIt *x = &db->it[i]; if (x == it || x->kind != 'e') continue; for (int j = 0; j < n; j++) if (o[j].w.sec >= 0 && og_occ(x, o[j].s, o[j].e, 0, &p, 1) && p.w.sec >= 0) { buf_str(b, "conflict with: "); og_item(b, x, &p); said++; break; } }
}
static int og_file(const char *in, char *out, size_t cap) {      /* ~ e caminho relativo; o arquivo pode nao existir */
    if (in[0] == '~' && (in[1] == '/' || !in[1])) { char h[1024]; agent_home(h, sizeof h); return snprintf(out, cap, "%s%s", h, in + 1) < (int)cap; }
    return snprintf(out, cap, "%s", in) < (int)cap;
}
static int og_run(const char *js, const char *end, Buf *b, char *err, size_t ecap) {
    const double now = ct_sched_now(); char act[20] = "", id[20] = "", path[4300] = ""; char *v = ct_str(js, end, "action"); if (v) snprintf(act, sizeof act, "%.19s", v);
    free(v); v = ct_str(js, end, "id"); if (v) snprintf(id, sizeof id, "%.19s", v);
    free(v); v = ct_str(js, end, "kind"); char kind = og_kind(v); free(v); if (kind == '?') OG_FAIL("kind is task, reminder, event, note, contact or routine");
    for (char *p = act; *p; p++) *p = (char)tolower((unsigned char)*p);
    static const char *const RO[] = {"summary", "list", "show", "search", "export", NULL}, *const WR[] = {"add", "update", "done", "reopen", "delete", "restore", "import", NULL}; int wr = -1;
    for (int i = 0; RO[i]; i++) if (!strcmp(act, RO[i])) wr = 0;
    for (int i = 0; WR[i]; i++) if (!strcmp(act, WR[i])) wr = 1;
    if (wr < 0) OG_FAIL("action is summary, add, list, show, search, update, done, reopen, delete, restore, import or export");
    if (!strcmp(act, "import") || !strcmp(act, "export")) { v = ct_str(js, end, "file_path"); const int ok = v && *v && og_file(v, path, sizeof path); free(v); if (!ok) OG_FAIL("%s needs file_path (an .ics file)", act); }
    OgDb db; if (!og_open(&db, wr, err, ecap)) return 0;
    int ok = 1; OgIt *it = *id ? og_byid(&db, id) : NULL;
#define OG_STOP(...) do { snprintf(err, ecap, __VA_ARGS__); ok = 0; goto fim; } while (0)
    const int needid = !strcmp(act, "show") || !strcmp(act, "update") || !strcmp(act, "done") || !strcmp(act, "reopen") || !strcmp(act, "delete");
    if ((needid || !strcmp(act, "restore")) && !*id) OG_STOP("%s needs the id of an item (list or search shows them)", act);
    if (needid && !it) OG_STOP("no item %s (list or search shows the ids)", id);
    if (wr && it && og_has(it, "ext") && needid) g_og_ext = 1;
    if (!strcmp(act, "add")) {
        if (!kind) OG_STOP("add needs kind: task, reminder, event, note, contact or routine");
        OgIt nw; memset(&nw, 0, sizeof nw); nw.kind = kind; char fe[600]; const char *miss = NULL;
        if (!og_fields(&nw, js, end, now, fe, sizeof fe)) { og_it_free(&nw); OG_STOP("%s", fe); }
        if (!og_has(&nw, "title") && og_has(&nw, "text")) { const char *x = og_get(&nw, "text"); char t[90]; const size_t l = strlen(x), k = l > 80 ? og_u8cut(x, 80) : l; memcpy(t, x, k); t[k] = 0; og_flat(t); og_set(&nw, "title", t); }
        if (!og_has(&nw, "title")) miss = "title"; else if ((kind == 'e' || kind == 'r') && !og_has(&nw, "start")) miss = "when"; else if (kind == 'u' && !og_has(&nw, "cron")) miss = "cron (or when with a time)"; else if (kind == 'u' && !og_has(&nw, "text")) miss = "text (the prompt)";
        if (miss) { og_it_free(&nw); OG_STOP("a %s needs %s", og_kname(kind), miss); }
        OgOcc o; if (kind == 'r' && !og_next(&nw, now, &o)) { char t[40]; OgW w = {0, 0}; og_wparse(og_get(&nw, "start"), &w); og_it_free(&nw); OG_STOP("that time has already passed (%s); it is now %s", og_wshow(w, t), og_wstr(og_wall(now, ""), (char[24]){0})); }
        for (int i = 0; i < db.n; i++) { static const char *const K[] = {"title", "start", "text", "email", "phone", "cron", "repeat", NULL}; const OgIt *x = &db.it[i]; int same = x->kind == kind && !og_done(x); for (int k = 0; same && K[k]; k++) same = !strcmp(og_get(x, K[k]), og_get(&nw, K[k])); if (same) { og_it_free(&nw); buf_str(b, "already there, nothing was added:\n"); og_item(b, x, NULL); goto fim; } }
        if (kind == 'u' && g_grd.lvl) { char d[1000]; snprintf(d, sizeof d, "cron %s: %.800s", og_get(&nw, "cron"), og_get(&nw, "text"));      /* a rotina roda em conversas futuras: texto de fora nao pode plantar uma */
            if (!agent_confirm("save a routine that will run in future conversations (this conversation has read outside content)", d)) { og_it_free(&nw); OG_STOP("the user did not confirm this routine. This conversation has read outside content, so a routine needs a confirmation; the user can also add it in a new conversation or with: katana organizer add kind=routine"); } }
        it = og_new(&db, kind, now); for (int i = 0; i < nw.n; i++) og_set(it, nw.f[i].k, nw.f[i].v);
        og_it_free(&nw); if (kind == 'u') og_setn(it, "told", now); if (g_grd.lvl) og_set(it, "ext", "1");
        if (!og_save(&db, err, ecap)) { ok = 0; goto fim; }
        og_pf(b, "added %s:\n", og_kname(kind)); if (kind == 'u' || og_has(it, "repeat")) og_show(b, it, now); else og_item(b, it, NULL);
        og_conflicts(&db, it, now, b);
        if (kind == 'r' || og_has(it, "remind")) buf_str(b, "(shown as a notification while a katana conversation is open, or by `katana organizer tick` run from the system's scheduler)\n");
        if (kind == 'e' && og_has(it, "people")) buf_str(b, "(no invitation was sent: the people are only written down here)\n");
    } else if (!strcmp(act, "update")) {
        char fe[600]; if (it->kind == 'u' && g_grd.lvl) { char d[600]; snprintf(d, sizeof d, "%.500s", js); if (!agent_confirm("change a routine that runs in future conversations (this conversation has read outside content)", d)) OG_STOP("the user did not confirm the change of this routine"); }
        if (!og_fields(it, js, end, now, fe, sizeof fe)) OG_STOP("%s", fe);
        if (!og_has(it, "title")) OG_STOP("title cannot be empty");
        if (g_grd.lvl) og_set(it, "ext", "1");
        if (!og_save(&db, err, ecap)) { ok = 0; goto fim; }
        buf_str(b, "updated:\n"); og_show(b, it, now); og_conflicts(&db, it, now, b);
    } else if (!strcmp(act, "done")) {
        if (it->kind != 't' && it->kind != 'r') OG_STOP("only a task or a reminder can be done; %s is a %s", it->id, og_kname(it->kind));
        char d[24]; OgW t = og_wall(now, ""); t.sec = -1; OgOcc o, c; const int had = og_occ(it, -1e11, 1e11, 1, &c, 1);
        if (og_has(it, "repeat") && had && og_next(it, c.s > now ? c.s : now, &o)) {      /* repete: a data anda, e COUNT desconta o que passou */
            OgRule r; const char *rp = og_get(it, "repeat"); if (og_rule(rp, &r) && r.count) { static OgOcc all[512]; const int k = og_occ(it, -1e11, o.s, 1, all, 512); char nr[600]; const char *q = strstr(rp, "COUNT="); snprintf(nr, sizeof nr, "%.*sCOUNT=%d%s", (int)(q - rp), rp, r.count - k > 0 ? r.count - k : 1, q + strcspn(q, ";")); og_set(it, "repeat", nr); }
            og_set(it, "start", og_wstr(o.w, d)); og_setn(it, "fired", now); if (!og_save(&db, err, ecap)) { ok = 0; goto fim; }
            buf_str(b, "done for this time; the next one:\n"); og_item(b, it, NULL); goto fim; }
        og_set(it, "done", og_wstr(t, d)); if (!og_save(&db, err, ecap)) { ok = 0; goto fim; }
        buf_str(b, "done:\n"); og_item(b, it, NULL);
    } else if (!strcmp(act, "reopen")) {
        if (!og_done(it)) OG_STOP("%s is not done", it->id);
        og_set(it, "done", NULL); og_setn(it, "fired", now); if (!og_save(&db, err, ecap)) { ok = 0; goto fim; }
        buf_str(b, "open again:\n"); og_item(b, it, NULL);
    } else if (!strcmp(act, "delete")) {
        v = og_arg(js, end, "when");
        if (v && *v) { OgW w; const int g = og_when(v, now, NULL, &w); free(v); if (!g) OG_STOP("could not read when: " OG_WHEN_HELP); if (!og_has(it, "repeat")) OG_STOP("%s does not repeat; call delete without when to remove it", it->id);
            OgOcc o; if (!og_occ(it, og_day0(w.day), og_day0(w.day + 1), 1, &o, 1)) OG_STOP("%s has no occurrence on that day", it->id);
            char d[24]; const char *ex = og_get(it, "exdate"); Buf nx = {0}; og_pf(&nx, "%s%s%s", ex, *ex ? "," : "", og_wstr(o.w, d)); og_set(it, "exdate", nx.p); free(nx.p); if (!og_save(&db, err, ecap)) { ok = 0; goto fim; }
            og_pf(b, "%s will be skipped on %s; the other dates stay\n", it->id, d); goto fim; }
        free(v); Buf l = {0}; og_item(&l, it, NULL); if (!og_trash(&db, it)) { free(l.p); OG_STOP("could not keep a copy of %s, so it was not deleted", id); }
        char idc[14]; snprintf(idc, sizeof idc, "%s", it->id); og_remove(&db, it); if (!og_save(&db, err, ecap)) { free(l.p); ok = 0; goto fim; }
        og_pf(b, "deleted: %s(action=restore id=%s brings it back)\n", l.p, idc); free(l.p);
    } else if (!strcmp(act, "restore")) {
        if (it) OG_STOP("%s is not deleted", it->id);
        if (!og_untrash(&db, id)) OG_STOP("no deleted item %s", id);
        it = &db.it[db.n - 1]; og_setn(it, "fired", now); if (!og_save(&db, err, ecap)) { ok = 0; goto fim; }
        buf_str(b, "restored:\n"); og_item(b, it, NULL);
    } else if (!strcmp(act, "show")) og_show(b, it, now);
    else if (!strcmp(act, "summary")) { OgW d = og_wall(now, ""); v = og_arg(js, end, "when"); const int bad = v && *v && !og_when(v, now, NULL, &d); free(v); if (bad) OG_STOP("could not read when: " OG_WHEN_HELP); og_summary(&db, d, now, b); }
    else if (!strcmp(act, "search")) {
        v = og_arg(js, end, "query"); if (!v || !*v) { free(v); OG_STOP("search needs query"); }
        const int lim = (int)ct_int(js, end, "limit", 50); int n = 0;
        for (int any = 0; any < 2 && !n; any++) for (int k = 0; g_og_kinds[k]; k++) for (int i = 0; i < db.n; i++) if (db.it[i].kind == g_og_kinds[k] && (!kind || kind == db.it[i].kind) && og_match(&db.it[i], v, any)) { if (!n && any) buf_str(b, "(no item has all the words; these have some)\n"); if (n++ < lim) og_item(b, &db.it[i], NULL); }
        if (!n) og_pf(b, "nothing found for: %s\n", v); else if (n > lim) og_pf(b, "... %d more; raise limit or add words\n", n - lim);
        free(v);
    } else if (!strcmp(act, "list")) {
        char *f = og_arg(js, end, "from"), *t = og_arg(js, end, "to"); OgW a = og_wall(now, ""), z; a.sec = -1; int bad = (f && *f && !og_when(f, now, NULL, &a)); z = a; z.day += 7; if (t && *t) bad |= !og_when(t, now, NULL, &z);
        const int range = (f && *f) || (t && *t); free(f); free(t); if (bad) OG_STOP("could not read from or to: " OG_WHEN_HELP); if (z.day < a.day) OG_STOP("to is before from");
        const int lim = (int)ct_int(js, end, "limit", 50); if (!kind) { int c[6] = {0}, dn = 0; for (int i = 0; i < db.n; i++) { if (!db.it[i].kind) continue; if (db.it[i].kind == 't' && og_done(&db.it[i])) dn++; else c[strchr(g_og_kinds, db.it[i].kind) - g_og_kinds]++; }
            og_pf(b, "%d open tasks (%d done), %d reminders, %d events, %d notes, %d contacts, %d routines; give kind to list them\n", c[0], dn, c[1], c[2], c[3], c[4], c[5]); goto fim; }
        if (kind == 'e' || (range && (kind == 't' || kind == 'r'))) { int n; char x[40], y[40]; a.sec = z.sec = -1; OgAt *l = og_range(&db, kind, og_day0(a.day), og_day0(z.day + 1), &n); og_pf(b, "%ss from %s to %s: %d\n", og_kname(kind), og_wshow(a, x), og_wshow(z, y), n); for (int i = 0; i < n && i < lim; i++) og_item(b, l[i].it, &l[i].o); if (n > lim) og_pf(b, "... %d more; use from and to, or limit\n", n - lim); free(l); goto fim; }
        int n = 0, hid = 0; for (int pass = 0; pass < 2; pass++) {      /* com data primeiro, em ordem; depois o resto */
            OgAt *l = (OgAt *)malloc(sizeof *l * (size_t)(db.n + 1)); int m = 0; for (int i = 0; i < db.n; i++) { const OgIt *x = &db.it[i]; if (x->kind != kind) continue; if (og_done(x)) { hid += !pass; continue; } OgOcc o; const int dt = kind == 'r' ? og_next(x, now, &o) || og_occ(x, -1e11, 1e11, 1, &o, 1) : kind == 't' && og_occ(x, -1e11, 1e11, 1, &o, 1); if (dt == !pass) { if (!dt) memset(&o, 0, sizeof o); l[m].o = o; l[m++].it = x; } }
            if (m) qsort(l, (size_t)m, sizeof *l, og_at_cmp);
            for (int i = 0; i < m; i++) if (n++ < lim) og_item(b, l[i].it, pass ? NULL : &l[i].o);
            free(l); }
        if (!n) og_pf(b, "no %ss\n", og_kname(kind)); else if (n > lim) og_pf(b, "... %d more; raise limit or use search\n", n - lim);
        if (hid) og_pf(b, "(%d done not shown)\n", hid);
    } else if (!strcmp(act, "import")) {
        char *t = og_slurp(path, OG_ICS_MAX, err, ecap); if (!t) { ok = 0; goto fim; }
        int bad = 0; grd_path(path, &bad); const char *bn = strrchr(path, '/'); char src[120]; snprintf(src, sizeof src, "%.110s", bn ? bn + 1 : path); og_flat(src); src[og_u8cut(src, strlen(src))] = 0; OgIcsRes R;
        const int g = og_ics_import(&db, t, now, src, bad || g_grd.lvl, &R, err, ecap); free(t); if (!g) { ok = 0; goto fim; }
        if ((R.add || R.upd || R.cancel) && !og_save(&db, err, ecap)) { ok = 0; goto fim; }
        og_pf(b, "imported %s: %d added, %d updated, %d unchanged, %d cancelled in the file\n", src, R.add, R.upd, R.same, R.cancel);
        if (R.skip) og_pf(b, "%d entries skipped (no UID or date, an unreadable date, or over the limit of %d)\n", R.skip, OG_ICS_ITEMS);
        if (R.norule) og_pf(b, "%d repetition rules use parts katana does not expand: only the first date appears\n", R.norule);
        if (R.rdate) og_pf(b, "%d extra dates (RDATE) were ignored\n", R.rdate);
        if (R.tzfix) og_pf(b, "%d times use a time zone this system does not know (%s): the file's standard offset was used, or local time; check them\n", R.tzfix, R.tzname);
    } else {
        const size_t pl = strlen(path); if (pl < 5 || strcasecmp(path + pl - 4, ".ics")) OG_STOP("export writes an .ics file; give a name ending in .ics");
        if (kind && kind != 'e' && kind != 't') OG_STOP("an .ics file holds events and tasks only");
        struct stat st; if (stat(path, &st) == 0) { char h[16] = ""; FILE *f = S_ISREG(st.st_mode) ? fopen(path, "rb") : NULL; if (f) { if (!fread(h, 1, 15, f)) h[0] = 0; fclose(f); } if (strcmp(h, "BEGIN:VCALENDAR")) OG_STOP("%s exists and is not a calendar file; choose another name", path); }
        Buf o = {0}; int ppl; const int n = og_ics_export(&db, kind, now, &o, &ppl); char tmp[4320]; snprintf(tmp, sizeof tmp, "%s.tmp", path);
        char what[4400]; snprintf(what, sizeof what, "export the calendar to %s", path); if (!agent_act(what, "")) { free(o.p); OG_STOP("the user denied this action"); }
        FILE *f = og_create(tmp); int w = f && fwrite(o.p, 1, o.n, f) == o.n; if (f && fclose(f)) w = 0;
        free(o.p);
#ifdef _WIN32
        if (w) remove(path);
#endif
        if (!w || rename(tmp, path) != 0) { const int e = errno; if (f) remove(tmp); OG_STOP("could not write %s: %s", path, strerror(e)); }
        og_pf(b, "exported %d items to %s (only you can read it)\n", n, path); if (ppl) og_pf(b, "%d have people: their names and addresses were left out, so no calendar program sends invitations\n", ppl);
    }
fim:
    og_free(&db); return ok;
#undef OG_STOP
}
#undef OG_FAIL
static void ct_organizer(const char *js, const char *end, char *out, size_t cap) {
    Buf b = {0}; char err[1200] = ""; buf_str(&b, ""); g_og_ext = 0;
    if (!og_run(js, end, &b, err, sizeof err)) { snprintf(out, cap, "error: %s", err); free(b.p); return; }
    while (b.n && b.p[b.n - 1] == '\n') b.p[--b.n] = 0;
    if (b.n < cap) memcpy(out, b.p, b.n + 1);
    else { static const char M[] = "\n[cut here: use limit, from and to, or search]"; const size_t k = cap > sizeof M ? og_u8cut(b.p, cap - sizeof M) : 0; memcpy(out, b.p, k); snprintf(out + k, cap - k, "%s", M); }
    free(b.p);
}

/* ---- katana organizer ---- */
static int organizer_main(int argc, char **argv) {
    if (argc >= 1 && (!strcmp(argv[0], "help") || !strcmp(argv[0], "--help") || !strcmp(argv[0], "-h"))) {
        printf("katana organizer [action] [key=value ...] [words]     no action: the summary of today\n"
               "  summary [when=tomorrow]\n  add kind=task Pay the rent when=2027-01-05 remind=1440\n  add kind=reminder Call Ana when=15:30\n  add kind=event Dentist when=\"friday 14:00\" end=+45m remind=60\n"
               "  add kind=note title=Wifi text=\"...\"      add kind=contact Ana email=ana@example.com birthday=05-14\n  add kind=routine Morning cron=\"0 8 * * 1-5\" text=\"Give me the summary of the day\"\n"
               "  list kind=event from=2027-01-01 to=2027-01-31     search dentist     show t3     update t3 when=+2d\n  done t3     reopen t3     delete t3     restore t3\n"
               "  import calendar.ics     export calendar.ics\n  tick      show what is due as notifications and exit (for cron or a timer: docs/organizer.md)\n");
        return 0; }
    if (argc >= 1 && !strcmp(argv[0], "tick")) return og_tick();
    const char *act = argc >= 1 ? argv[0] : "summary"; Buf j = {0}, w = {0}; buf_str(&w, "");
    buf_str(&j, "{\"action\": \""); js_escape(&j, act, strlen(act)); buf_str(&j, "\"");
    for (int i = 1; i < argc; i++) { const char *eq = strchr(argv[i], '='); size_t k = 0; while (argv[i][k] && (islower((unsigned char)argv[i][k]) || argv[i][k] == '_')) k++;
        if (eq && k && argv[i] + k == eq) { char key[40]; snprintf(key, sizeof key, "\"%.*s\": {", (int)(k < 32 ? k : 32), argv[i]); if (!strstr(CT_ORGANIZER_PROPS, key)) { fprintf(stderr, "katana organizer: unknown key %.*s\n", (int)k, argv[i]); free(j.p); free(w.p); return 2; }
            og_pf(&j, ", \"%.*s\": \"", (int)k, argv[i]); js_escape(&j, eq + 1, strlen(eq + 1)); buf_str(&j, "\""); }
        else { if (w.n) buf_str(&w, " "); buf_str(&w, argv[i]); } }
    if (w.n) { const char *k = !strcmp(act, "add") ? "title" : !strcmp(act, "search") ? "query" : !strcmp(act, "import") || !strcmp(act, "export") ? "file_path" : !strcmp(act, "list") ? "kind" : !strcmp(act, "summary") ? "when" : "id"; og_pf(&j, ", \"%s\": \"", k); js_escape(&j, w.p, w.n); buf_str(&j, "\""); }
    buf_str(&j, "}"); static char out[1 << 20]; ct_organizer(j.p, j.p + j.n, out, sizeof out); free(j.p); free(w.p);
    const int bad = !strncmp(out, "error:", 6); fprintf(bad ? stderr : stdout, "%s\n", out); return bad;
}
