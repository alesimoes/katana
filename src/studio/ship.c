/* ---------- studio/ship.c: do modelo pronto ao recurso no servidor, num passo so (docs/studio/fivem.md) ----------
 * Quem gera (StudioVehicle, StudioWorld, StudioFinish, StudioCharacter) pede com `fivem`: escolhe o nome, chama `studio fivem make` e `check`,
 * e, se a pasta de resources do servidor esta configurada, instala la. Um recurso leva no manifesto a marca SH_MARK com a soma do que foi
 * gravado: so se troca uma pasta com a marca e com a soma ainda igual; a de outra pessoa, ou a que alguem editou, fica e o nome novo ganha _2. */
#define SH_MARK "\nkatana_made '"
static int ex_rmtree(const char *p);
/* letras sem acento e minusculas; o que nao e letra nem numero vira espaco, menos os de keep. o precisa de strlen(s) + 1 */
static void sh_fold(const char *s, char *o, const char *keep) {
    static const char L[] = "aaaaaaaceeeeiiiidnooooo ouuuuypsaaaaaaaceeeeiiiidnooooo ouuuuypy";
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (*p == 0xC3 && p[1] >= 0x80 && p[1] <= 0xBF) *o++ = L[*++p - 0x80];
        else if ((*p == 0xCC || *p == 0xCD) && p[1] >= 0x80) p++;      /* acento solto, de quem escreve letra e acento separados */
        else if (*p < 128 && isalnum(*p)) *o++ = (char)tolower(*p); else *o++ = *p < 128 && strchr(keep, *p) ? (char)*p : ' ';
    }
    *o = 0;
}
/* nome de recurso e de spawn: a-z 0-9 _, ate max, comeca com letra; corta em palavra inteira */
static void sh_name(const char *want, char *o, size_t max) {
    char *f = malloc(strlen(want) + 1), *sv = NULL; if (!f) abort(); sh_fold(want, f, ""); size_t n = 0; o[0] = 0;
    for (char *w = strtok_r(f, " ", &sv); w; w = strtok_r(NULL, " ", &sv)) { if (!n && isdigit((unsigned char)*w)) { memcpy(o, "x", 2); n = 1; } const size_t l = strlen(w), u = n > 1 || (n && o[0] != 'x'); if (n + u + l > max) { if (!n) { memcpy(o, w, max); o[max] = 0; } break; } if (u) o[n++] = '_'; memcpy(o + n, w, l + 1); n += l; }
    if (!o[0]) snprintf(o, max + 1, "katana"); free(f);
}
static int sh_true(const StJ *v) { return v && ((v->t == SJ_BOOL && v->n != 0) || (v->t == SJ_NUM && v->n != 0) || (v->t == SJ_STR && v->s[0] && strcasecmp(v->s, "false") && strcasecmp(v->s, "no") && strcasecmp(v->s, "nao") && strcmp(v->s, "0"))); }
static int sh_isdir(const char *p) { struct stat st; return !stat(p, &st) && S_ISDIR(st.st_mode); }
/* soma de todos os arquivos da pasta, fora o manifesto; a ordem do disco nao conta. -1 em *bad se algum nao pode ser lido */
static uint64_t sh_sum(const char *dir, const char *rel, int depth, int *bad) {
    uint64_t h = 0; DIR *d = opendir(dir); if (!d || depth > 6) { if (d) closedir(d); *bad = 1; return 0; }
    for (struct dirent *e; (e = readdir(d)); ) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue; char p[4500], r[700]; snprintf(p, sizeof p, "%.4000s/%.400s", dir, e->d_name); snprintf(r, sizeof r, "%.300s/%.300s", rel, e->d_name);
        if (sh_isdir(p)) { h += sh_sum(p, r, depth + 1, bad); continue; } if (!strcmp(r, "/fxmanifest.lua")) continue;
        size_t n; char *b = stu_slurp(p, &n); if (!b) { *bad = 1; continue; } h += stu_hash(r, strlen(r)) ^ stu_hash(b, n) * 31; free(b);
    }
    closedir(d); return h;
}
static uint64_t sh_text(const char *m, size_t n) { return stu_hash(m, n); }      /* o proprio manifesto, ate a marca */
static int sh_stamp(const char *dir) {
    size_t n; char f[4500]; snprintf(f, sizeof f, "%.4000s/fxmanifest.lua", dir); char *m = stu_slurp(f, &n); int bad = 0; const uint64_t h = sh_sum(dir, "", 0, &bad); if (!m || bad) { free(m); return 0; }
    StB b = {0}; sb_add(&b, m, n); sb_f(&b, SH_MARK "%016llx'\n", (unsigned long long)(h ^ sh_text(m, n))); const int ok = stu_save(f, b.p, b.n); free(b.p); free(m); return ok;
}
/* 0: nao existe; 1: a katana fez e ninguem mexeu; 2: de outra pessoa; 3: a katana fez e alguem mudou */
static int sh_owner(const char *dir) {
    struct stat st; if (lstat(dir, &st)) return 0; if (!S_ISDIR(st.st_mode)) return 2;
    size_t n; char f[4500]; snprintf(f, sizeof f, "%.4000s/fxmanifest.lua", dir); char *m = stu_slurp(f, &n), *k = m ? strstr(m, SH_MARK) : NULL; int r = 2;
    if (k) { char want[40]; int bad = 0; const uint64_t h = sh_sum(dir, "", 0, &bad); snprintf(want, sizeof want, SH_MARK "%016llx'\n", (unsigned long long)(h ^ sh_text(m, (size_t)(k - m)))); r = !bad && !strcmp(k, want) ? 1 : 3; }
    free(m); return r;
}
/* a pasta de resources do servidor: KATANA_FIVEM_RESOURCES, ou fivem-resources=PASTA em ~/.katana/katana.cfg (so o do usuario: o da pasta de trabalho
 * pode ter vindo de fora). 0: nao configurada */
static int sh_root(char *o, size_t cap) {
    const char *e = getenv("KATANA_FIVEM_RESOURCES"); char h[1100], v[2100] = ""; agent_home(h, sizeof h);
    if (e && *e) snprintf(v, sizeof v, "%s", e);
    else { char p[1200]; snprintf(p, sizeof p, "%s/.katana/katana.cfg", h); size_t n; char *b = stu_slurp(p, &n), *sv = NULL; if (b) for (char *l = strtok_r(b, "\r\n", &sv); l; l = strtok_r(NULL, "\r\n", &sv)) { while (*l == ' ' || *l == '\t') l++; if (!strncmp(l, "fivem-resources=", 16)) { l += 16; while (*l == ' ' || *l == '"') l++; snprintf(v, sizeof v, "%s", l); } } free(b); }
    size_t n = strlen(v); while (n > 1 && (v[n - 1] == '/' || v[n - 1] == ' ' || v[n - 1] == '"')) v[--n] = 0; if (!n) return 0;
    if (v[0] == '~' && (v[1] == '/' || !v[1])) snprintf(o, cap, "%s%s", h, v + 1); else snprintf(o, cap, "%s", v);
    char in[4500]; snprintf(in, sizeof in, "%s/resources", o); if (sh_isdir(in)) snprintf(o, cap, "%s", in);      /* deram a pasta do servidor */
    return 1;
}
/* o servidor ve um recurso pelo nome, em qualquer pasta [categoria] */
static int sh_find(const char *root, const char *name, char *o, size_t cap, int depth) {
    DIR *d = opendir(root); int hit = 0; if (!d) return 0;
    for (struct dirent *e; !hit && (e = readdir(d)); ) {
        char p[4500]; snprintf(p, sizeof p, "%.4000s/%.400s", root, e->d_name);
        if (!strcasecmp(e->d_name, name)) { snprintf(o, cap, "%s", p); hit = 1; } else if (e->d_name[0] == '[' && depth < 6 && sh_isdir(p)) hit = sh_find(p, name, o, cap, depth + 1);
    }
    closedir(d); return hit;
}
typedef struct { const char *kind, *out, *label; char name[24], note[400], dir[4500], root[4300], at[4500]; } Ship;      /* dir: o recurso; root: a do servidor, ou vazia; at: onde fica nela */
/* antes do trabalho demorado: ha exportador? que nome e livre? 0: o erro ja foi escrito */
static int sh_begin(Ship *s, const char *kind, const char *out, const char *want) {
    memset(s, 0, sizeof *s); s->kind = kind; s->out = out; int on = 0; for (int i = 0; stu_part_at(i); i++) on |= stu_part_at(i)->verb && !strcmp(stu_part_at(i)->verb, "fivem");
    if (!on) { fprintf(stderr, "error: the FiveM exporter is off, so nothing was made\nnext: katana module on studio_fivem\n"); return 0; }
    char base[24], abs[4200]; sh_name(want, base, 20); mkdir_parents(stu_path(out, "fivem/x")); if (!realpath(out, abs)) { fprintf(stderr, "error: cannot write in %s\nnext: choose another folder in out\n", out); return 0; }
    if (sh_root(s->root, sizeof s->root) && !sh_isdir(s->root)) { snprintf(s->note, sizeof s->note, "the server folder %.250s does not exist, so it was not installed", s->root); s->root[0] = 0; }
    for (int k = 1; k < 100; k++) {
        if (k == 1) snprintf(s->name, sizeof s->name, "%s", base); else { char t[8]; const int l = snprintf(t, sizeof t, "_%d", k); snprintf(s->name, sizeof s->name, "%.*s%s", 20 - l, base, t); }
        snprintf(s->dir, sizeof s->dir, "%s/fivem/%s", abs, s->name); int a = sh_owner(s->dir), b = 0; s->at[0] = 0;
        if (s->root[0]) { if (sh_find(s->root, s->name, s->at, sizeof s->at, 0)) b = sh_owner(s->at); else snprintf(s->at, sizeof s->at, "%.4200s/[katana]/%s", s->root, s->name); }
        if (a < 2 && b < 2) { if (k > 1) snprintf(s->note, sizeof s->note, "the name %s is taken by a resource katana did not make, or that was edited; it was kept, and this one is %s", base, s->name); return 1; }
    }
    fprintf(stderr, "error: the names %s to %s are all taken\nnext: give another name\n", base, s->name); return 0;
}
static char *sh_run(const char *const *a, int *rc) {      /* o proprio binario, com estes argumentos */
    char self[1100]; const ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1); StB c = {0}; *rc = -1; if (n <= 0) return NULL; self[n] = 0;
    for (int i = -1; i < 0 || a[i]; i++) { const char *w = i < 0 ? self : a[i]; const size_t l = strlen(w) * 4 + 8; char *q = malloc(l); if (!q || !shq(w, q, l)) { free(q); free(c.p); return NULL; } sb_f(&c, "%s%s", c.n ? " " : "", q); free(q); }
    sb_s(&c, " 2>&1 </dev/null"); size_t rn; char *o = run_capture(c.p, 200000, rc, &rn); free(c.p); return o;
}
static void sh_lines(const char *t, const char *pre, int max) {      /* as linhas que comecam com pre, no maximo max */
    int n = 0; for (const char *l = t; l && *l; ) { const char *e = strchr(l, '\n'); const size_t k = e ? (size_t)(e - l) : strlen(l); if (!strncmp(l, pre, strlen(pre)) && n++ < max) printf("%.*s\n", (int)k, l); l = e ? e + 1 : NULL; } if (n > max) printf("  and %d more: katana studio fivem check <folder>\n", n - max);
}
static double sh_mb(const char *dir) { double t = 0; DIR *d = opendir(dir); if (!d) return 0; for (struct dirent *e; (e = readdir(d)); ) { if (e->d_name[0] == '.') continue; char p[4500]; snprintf(p, sizeof p, "%.4000s/%.400s", dir, e->d_name); struct stat st; if (!stat(p, &st)) t += S_ISDIR(st.st_mode) ? sh_mb(p) : st.st_size / 1048576.; } closedir(d); return t; }
static int sh_swap(const char *from, const char *to) {      /* poe from no lugar de to; o antigo so sai depois que o novo esta la */
    char old[4600]; snprintf(old, sizeof old, "%s.old", to); ex_rmtree(old); const int had = !access(to, F_OK); if (had && rename(to, old)) return 0;
    if (rename(from, to)) { if (had && rename(old, to)) fprintf(stderr, "error: the previous version is in %s\n", old); return 0; } if (had) ex_rmtree(old); return 1;
}
static int sh_copy(const char *from, const char *to) {
    if (!sh_isdir(from)) { size_t n; char *b = stu_slurp(from, &n); const int ok = b && stu_save(to, b, n); free(b); return ok; }
    DIR *d = opendir(from); int ok = d != NULL; if (mkdir(to, 0777) && errno != EEXIST) ok = 0;
    for (struct dirent *e; ok && (e = readdir(d)); ) { if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue; char a[4500], b[4500]; snprintf(a, sizeof a, "%.4000s/%.400s", from, e->d_name); snprintf(b, sizeof b, "%.4000s/%.400s", to, e->d_name); ok = sh_copy(a, b); }
    if (d) closedir(d); return ok;
}
/* server.cfg ao lado de resources ja liga este recurso? */
static int sh_listed(const Ship *s) {
    size_t n; char p[4500]; snprintf(p, sizeof p, "%.4300s/../server.cfg", s->root); char *b = stu_slurp(p, &n), *sv = NULL; int hit = 0; const char *rel = s->at + strlen(s->root);
    if (b) for (char *l = strtok_r(b, "\r\n", &sv); l; l = strtok_r(NULL, "\r\n", &sv)) { char v[20], r[200], cat[210]; if (sscanf(l, " %19s %199s", v, r) != 2 || (strcmp(v, "ensure") && strcmp(v, "start"))) continue; snprintf(cat, sizeof cat, "/%s/", r); hit |= !strcasecmp(r, s->name) || (r[0] == '[' && strstr(rel, cat)); }
    free(b); return hit;
}
/* faz, confere, guarda e instala. more: opcoes a mais do make, NULL no fim */
static int sh_finish(Ship *s, const char *glb, const char *const *more) {
    char tmp[4600]; snprintf(tmp, sizeof tmp, "%s.new", s->dir); ex_rmtree(tmp); const char *a[40] = {"studio", "fivem", "make", glb, "-o", tmp, "--name", s->name, "--kind", s->kind}; int n = 10, rc; if (s->label && s->label[0]) { a[n++] = "--label"; a[n++] = s->label; } while (more && *more && n < 38) a[n++] = *more++; a[n] = NULL;
    char *o = sh_run(a, &rc);
    if (rc) { printf("error: the FiveM resource was not made\n"); sh_lines(o, "DEFECT", 4); sh_lines(o, "error", 2); printf("next: fix the model %s, then: katana studio fivem make\n", glb); free(o); ex_rmtree(tmp); return 0; }
    const char *const c[] = {"studio", "fivem", "check", tmp, NULL}; int cr; char *q = sh_run(c, &cr); if (cr) { printf("error: the FiveM resource was made but did not pass the check\n"); sh_lines(q, "DEFECT", 6); free(o); free(q); ex_rmtree(tmp); return 0; } free(q);
    if (!sh_stamp(tmp) || !sh_swap(tmp, s->dir)) { printf("error: %s cannot be written\n", s->dir); free(o); ex_rmtree(tmp); return 0; }
    int in = 0; if (s->root[0]) {
        char nw[4600]; const char *b = strrchr(s->at, '/'); snprintf(nw, sizeof nw, "%.*s/.%s.new", (int)(b - s->at), s->at, b + 1); mkdir_parents(nw); ex_rmtree(nw); in = sh_copy(s->dir, nw) && sh_swap(nw, s->at);
        if (!in) { ex_rmtree(nw); snprintf(s->note, sizeof s->note, "it could not be copied to %.300s", s->at); }
    }
    printf("FiveM resource: %s (%.1f MB, read back and checked)\n", in ? s->at : s->dir, sh_mb(s->dir)); sh_lines(o, "warning", 4); free(o); if (s->note[0]) printf("note: %s\n", s->note);
    const int car = !strcmp(s->kind, "vehicle"), listed = in && sh_listed(s); printf("next: ");
    if (!in) printf("copy that folder to the resources folder of the server, "); if (listed) printf("server.cfg already starts it; in the server console: refresh; ensure %s. ", s->name); else printf("put this line in server.cfg: ensure %s (server already running: type refresh, then the same line, in its console). ", s->name);
    printf("In the game chat: /%s %s\n", s->name, car ? "puts the player in the vehicle" : !strcmp(s->kind, "prop") ? "puts one in front of the player" : !strcmp(s->kind, "ped") ? "turns the player into the person" : !strcmp(s->kind, "clothes") ? "dresses the player, who must be a freemode person" : "goes to the place"); if (car) printf("spawn name: %s\n", s->name); if (!strcmp(s->kind, "ped")) printf("/%s_npc puts the person in front of the player\n", s->name);
    if (!s->root[0] && !s->note[0]) printf("to have the next ones installed in the server: fivem-resources=<resources folder> in ~/.katana/katana.cfg\n");
    return 1;
}
/* o que o arquivo e, pelo que esta escrito nele: carro pelas rodas, pessoa pela pele e pelos ossos da perna, construcao pelos comodos, lugar pelo tipo de cena */
static const char *sh_guess(const char *glb) {
    uint8_t h[20]; FILE *f = fopen(glb, "rb"); const char *k = "prop"; if (!f) return k; char *j = NULL; size_t n = fread(h, 1, 20, f) == 20 && !memcmp(h, "glTF", 4) ? (size_t)h[12] | (size_t)h[13] << 8 | (size_t)h[14] << 16 | (size_t)h[15] << 24 : 0; if (n && n <= 256u << 20 && (j = malloc(n + 1))) { n = fread(j, 1, n, f); j[n] = 0; for (size_t i = 0; i < n; i++) if (!j[i]) j[i] = ' '; } fclose(f); if (!j) return k;
    static const char *const LEG[] = {"\"thigh_L\"", "\"thigh_l\"", "LeftUpLeg\"", "leftUpperLeg\"", "L_UpperLeg\"", "\"SKEL_L_Thigh\""}; int leg = 0; for (size_t i = 0; i < sizeof LEG / sizeof *LEG; i++) leg |= strstr(j, LEG[i]) != NULL; const char *w = strstr(j, "\"world\"");
    if (strstr(j, "\"wheel_lf\"")) k = "vehicle"; else if (leg && strstr(j, "\"JOINTS_0\"")) k = "ped"; else if (strstr(j, "\"spaces\"")) k = "interior";
    else for (; w && !strcmp(k, "prop"); w = strstr(w + 1, "\"world\"")) { char v[24] = ""; if (sscanf(w + 7, " : { \"kind\" : \"%23[a-z]", v) == 1 && (!strcmp(v, "city") || !strcmp(v, "hillside") || !strcmp(v, "farm") || !strcmp(v, "landscape"))) k = "map"; }
    free(j); return k;
}
/* katana studio ship <modelo.glb> ... : o mesmo passo para um modelo que ja existe */
static int sh_main(int argc, char **argv) {
    const char *glb = NULL, *kind = NULL, *m[20]; int nm = 0; const char *out = NULL, *name = NULL, *label = NULL, *at = NULL, *sex = NULL; int bad = argc < 1;
    for (int i = 0; i < argc; i++) { const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL; if (a[0] != '-' && !glb) { glb = a; continue; } if (!v) { bad = 1; break; } i++; if (!strcmp(a, "--kind")) kind = v; else if (!strcmp(a, "-o")) out = v; else if (!strcmp(a, "--name")) name = v; else if (!strcmp(a, "--label")) label = v; else if (!strcmp(a, "--at")) at = v; else if (!strcmp(a, "--sex")) sex = v; else if ((!strcmp(a, "--slot") || !strcmp(a, "--only") || !strcmp(a, "--bone") || !strcmp(a, "--fit")) && nm < 16) { m[nm++] = a; m[nm++] = v; } else bad = 1; }
    if (bad || !glb) { fprintf(stderr, "usage: katana studio ship <model.glb> [--kind prop|vehicle|interior|map|ped|clothes] [--name N] [--label \"...\"] [--at x,y,z,heading] [-o folder]\n  without --kind the file itself says what it is; ped and clothes: [--sex m|f], clothes also [--slot jbib|lowr|feet|task|p_head...] [--only names] [--bone SKEL_Spine3] [--fit joints.json]\n  a FiveM resource, checked, and installed when the folder of the server is configured (docs/studio/fivem.md)\n"); return 2; }
    char base[200], dir[4300]; const char *b = strrchr(glb, '/'); snprintf(base, sizeof base, "%.190s", b ? b + 1 : glb); { char *e = strrchr(base, '.'); if (e) *e = 0; } if (out) snprintf(dir, sizeof dir, "%s", out); else if (b) snprintf(dir, sizeof dir, "%.*s", (int)(b - glb), glb); else strcpy(dir, ".");
    if (access(glb, R_OK)) { fprintf(stderr, "error: cannot read %s\n", glb); return 1; }
    if (!kind || !kind[0]) { kind = sh_guess(glb); printf("kind: %s, by what the file holds\n", kind); } if (!strstr("|prop|vehicle|interior|map|ped|clothes|", kind) || strchr(kind, '|')) { fprintf(stderr, "error: --kind takes prop, vehicle, interior, map, ped or clothes\n"); return 2; }
    const int ped = !strcmp(kind, "ped"), wear = !strcmp(kind, "clothes"); if (nm && !wear) { fprintf(stderr, "error: %s is for --kind clothes\n", m[0]); return 2; }
    if (sex && sex[0] && (ped || wear)) { char s0[40]; snprintf(s0, sizeof s0, "|%.36s|", sex); for (char *c = s0; *c; c++) *c = (char)tolower((unsigned char)*c); const char *x = strstr("|m|male|man|homem|masculino|", s0) ? "m" : strstr("|f|female|woman|mulher|feminino|", s0) ? "f" : wear && !strcmp(s0, "|both|") ? "both" : NULL; if (!x) { fprintf(stderr, "error: --sex takes m or f%s\n", wear ? " or both" : ""); return 2; } m[nm++] = "--sex"; m[nm++] = x; }
    const int inside = !strcmp(kind, "interior"), map = !strcmp(kind, "map"); Ship s; if (!sh_begin(&s, kind, dir, name && name[0] ? name : base)) return 1; s.label = label;
    /* sem lugar pedido: a casa vai para a pista de pouso do deserto, o mapa para o mar aberto a noroeste */
    const int placed = at && at[0]; const char *pos = placed ? at : inside ? "1747,3273,41.1,0" : "-3000,6000,30"; if (inside || map) { m[nm++] = "--at"; m[nm++] = pos; } m[nm] = NULL; if (!sh_finish(&s, glb, m)) return 1;
    if ((inside || map) && !placed) printf("place: %s, chosen here and not seen in the game; for another, call again with at=\"x,y,z%s\"\n", pos, inside ? ",heading" : ""); printf("studio ship: ok\n"); return 0;
}
