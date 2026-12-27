/* ---------- studio/module.c: o ponto de entrada unico do estudio de jogos no resto do katana (docs/studio/architecture.md) ----------
 * O estudio e um modulo que liga e desliga: KATANA_STUDIO=0 tira a ferramenta, o comando e a skill. Tudo o que o nucleo usa dele
 * esta aqui (ferramenta Studio, `katana studio`, a skill studio); o motor do estudio (studio/all.c) nao e chamado direto de fora.
 * A ferramenta e uma so, declarativa: o modelo descreve o jogo e o motor monta, confere, joga e corrige. O trabalho roda noutro
 * processo (o proprio binario, `katana studio`), entao um defeito numa peca nunca derruba a conversa. */
static int studio_main(int argc, char **argv);      /* studio/cycle.c (ou o aviso de studio/all.c fora do Linux) */
static char *studio_skill_text(void);               /* studio/build.c */
static int sd_off(void) { const char *e = getenv("KATANA_STUDIO"); return e && !strcmp(e, "0"); }
static const char *sd_skill_line(void) { return sd_off() ? "" : "- studio: make a whole game with levels and 3D parts from a description, with the Studio tool\n"; }
static char *sd_skill_text(void) { return sd_off() ? NULL : studio_skill_text(); }
static int studio_cmd(int argc, char **argv) {
    if (sd_off()) { fprintf(stderr, "katana studio: turned off (KATANA_STUDIO=0)\n"); return 2; }
    return studio_main(argc, argv);
}
static const char CT_STUDIO_DESC[] =
    "Make a complete original game (levels, rules, 3D parts, sound, page) from a short description, and check it by playing it automatically. "
    "op=make: folder plus game, an object with only what differs from the defaults or from the last call, like "
    "{\"title\":\"Ember Vault\",\"kind\":\"maze\",\"things\":{\"ember\":{\"role\":\"collect\",\"count\":5},\"wisp\":{\"role\":\"enemy\",\"move\":\"chase\"},\"stairs\":{\"role\":\"goal\"}},\"win\":{\"collect\":\"ember\",\"reach\":\"stairs\"}}; "
    "null removes a key. The result ends with next: (what to do) and studio make: ok or FAILED. op=catalog: everything a game can say; read it once before the first make. "
    "op=status: the description, the last result and the next action of a folder, to continue after a break. make can take some minutes.";
static const char CT_STUDIO_PROPS[] =
    "\"op\": {\"type\": \"string\", \"enum\": [\"make\", \"status\", \"catalog\"], \"description\": \"make, status or catalog\"}, "
    "\"folder\": {\"type\": \"string\", \"description\": \"The project folder; make creates it\"}, "
    "\"game\": {\"type\": \"object\", \"description\": \"For make: the description, or only the keys that change; omit it to build and check again\"}";
static const char CT_STUDIO_REQ[] = "\"op\"";
static void ct_studio(const char *js, const char *end, char *out, size_t cap) {
#ifdef _WIN32
    (void)js; (void)end; snprintf(out, cap, "error: Studio only works on Linux");
#else
    if (sd_off()) { snprintf(out, cap, "error: Studio is turned off (KATANA_STUDIO=0). Unset KATANA_STUDIO to use it."); return; }
    char *op = ct_str(js, end, "op"), *dir = ct_str(js, end, "folder"), *txt = NULL, *res = NULL, tmp[] = "/tmp/katana-studio-XXXXXX"; int made = 0;
    const char *vs, *ve; char self[1100], qb[1200], qd[4200], cmd[6000]; const ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1);
    const int make = op && !strcmp(op, "make"), cat = op && !strcmp(op, "catalog");
    if (!op || (!make && !cat && strcmp(op, "status"))) { snprintf(out, cap, "error: op must be make, status or catalog"); goto done; }
    if (!cat && (!dir || !dir[0] || dir[0] == '-')) { snprintf(out, cap, "error: folder is missing. Give the project folder, for example Studio(op=\"%s\", folder=\"ember-vault\")", op); goto done; }
    if (n <= 0) { snprintf(out, cap, "error: cannot find the katana executable"); goto done; }
    self[n] = 0;
    if (!shq(self, qb, sizeof qb) || !shq(cat ? "." : dir, qd, sizeof qd)) { snprintf(out, cap, "error: folder is too long"); goto done; }
    int k = snprintf(cmd, sizeof cmd, "%s studio %s%s%s", qb, op, cat ? "" : " ", cat ? "" : qd);
    if (make && ct_find(js, end, "game", &vs, &ve)) {      /* a descricao vai por arquivo: cabe qualquer tamanho e nada passa pelo shell */
        size_t len = (size_t)(ve - vs); if (*vs == '"') { txt = ct_str(js, end, "game"); if (txt) { vs = txt; len = strlen(txt); } }
        const int fd = mkstemp(tmp); made = fd >= 0; const int ok = made && write(fd, vs, len) == (ssize_t)len;
        if (made) close(fd);
        if (!ok) { snprintf(out, cap, "error: cannot write a temporary file"); goto done; }
        k += snprintf(cmd + k, sizeof cmd - (size_t)k, " --game @%s", tmp);
    }
    snprintf(cmd + k, sizeof cmd - (size_t)k, " 2>&1 </dev/null");
    int rc; size_t rn; res = run_capture(cmd, 60000, &rc, &rn);
    if (!res || !rn) snprintf(out, cap, "error: the studio gave no answer (exit code %d). Call Studio(op=\"status\") on the folder", res ? rc : -1);
    else if (rn < cap) snprintf(out, cap, "%s", res);
    else {      /* o fim traz a proxima acao: corta o meio */
        const size_t h = cap / 3; const char *t = res + rn - (cap - h - 40); while (*t && *t != '\n') t++;
        snprintf(out, cap, "%.*s\n...%s", (int)h, res, t);
    }
done:
    if (made) unlink(tmp);
    free(op); free(dir); free(txt); free(res);
#endif
}
