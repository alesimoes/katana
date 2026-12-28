/* ---------- studio/module.c: o ponto de entrada unico do estudio de jogos no resto do katana (docs/studio/architecture.md) ----------
 * O estudio e um modulo que liga e desliga: a declaracao esta em src/modules/studio.c. Tudo o que o nucleo usa dele
 * esta aqui (ferramenta Studio, `katana studio`, a skill studio); o motor do estudio (studio/all.c) nao e chamado direto de fora.
 * A ferramenta e uma so, declarativa: o modelo descreve o jogo e o motor monta, confere, joga e corrige. O trabalho roda noutro
 * processo (o proprio binario, `katana studio`), entao um defeito numa peca nunca derruba a conversa. */
static int studio_main(int argc, char **argv);      /* studio/cycle.c (ou o aviso de studio/all.c fora do Linux) */
static char *studio_skill_text(void);               /* studio/build.c */
static const char CT_STUDIO_DESC[] =
    "Make a complete original game (levels, rules, 3D parts, sound, page) from a short description, and check it by playing it automatically. "
    "op=make: folder plus game, an object with only what differs from the defaults or from the last call, like "
    "{\"title\":\"Ember Vault\",\"kind\":\"maze\",\"things\":{\"ember\":{\"role\":\"collect\",\"count\":5},\"wisp\":{\"role\":\"enemy\",\"move\":\"chase\"},\"stairs\":{\"role\":\"goal\"}},\"win\":{\"collect\":\"ember\",\"reach\":\"stairs\"}}; "
    "null removes a key. The result ends with next: (what to do) and studio make: ok or FAILED. op=catalog: everything a game can say; read it once before the first make. "
    "op=status: the description, the last result and the next action of a folder, to continue after a break. make can take some minutes. "
    "op=draw: picture of a realistic person (file, a GLB) with hair in curves, drawn on the graphics card.";
static const char CT_STUDIO_PROPS[] =
    "\"op\": {\"type\": \"string\", \"enum\": [\"make\", \"status\", \"catalog\", \"draw\"], \"description\": \"make, status, catalog or draw\"}, "
    "\"folder\": {\"type\": \"string\", \"description\": \"The project folder; make creates it\"}, "
    "\"game\": {\"type\": \"object\", \"description\": \"For make: the description, or only the keys that change; omit it to build and check again\"}, "
    "\"file\": {\"type\": \"string\", \"description\": \"For draw: the person, a .glb with a skeleton\"}, "
    "\"style\": {\"type\": \"string\", \"enum\": [\"straight\", \"wavy\", \"curly\", \"coily\", \"back\", \"crop\", \"buzz\"], \"description\": \"For draw: the hair\"}, "
    "\"out\": {\"type\": \"string\", \"description\": \"For draw: the PNG to write\"}";
static const char CT_STUDIO_REQ[] = "\"op\"";
#ifndef _WIN32
/* o desenho roda noutro processo e precisa da placa: o agente solta a dele antes, se o contexto do modelo tem casa na RAM, e a recompoe */
static void ct_studio_draw(const char *js, const char *end, char *out, size_t cap) {
    char *file = ct_str(js, end, "file"), *style = ct_str(js, end, "style"), *dst = ct_str(js, end, "out"), *res = NULL; char self[1100], qb[1200], qf[4200], qs[200], qo[4200], cmd[11000]; const ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1);
    if (!file || !file[0] || !dst || !dst[0]) snprintf(out, cap, "error: draw needs file (a .glb person) and out (the PNG to write)");
    else if (access(file, R_OK)) snprintf(out, cap, "error: cannot read %.300s", file);
    else if (n <= 0 || (self[n] = 0, !shq(self, qb, sizeof qb)) || !shq(file, qf, sizeof qf) || !shq(dst, qo, sizeof qo) || !shq(style && style[0] ? style : "wavy", qs, sizeof qs)) snprintf(out, cap, "error: path too long");
    else {
        Model *m = g_agent_m; const int free_card = m && !g_in_sub && gpu_suspendable(m) && gpu_ctx_in_ram(m) && gpu_suspend(m); int rc; size_t rn; snprintf(cmd, sizeof cmd, "%s studio draw --card 1 --glb %s --style %s --out %s 2>&1 </dev/null", qb, qf, qs, qo); res = run_capture(cmd, 8000, &rc, &rn); if (free_card) gpu_resume(m);
        if (res && !rc) snprintf(out, cap, "studio draw: ok, %s\n%s", dst, res); else snprintf(out, cap, "error: the picture was not made (exit code %d)\n%s", res ? rc : -1, res ? res : "");
    }
    free(file); free(style); free(dst); free(res);
}
#endif
static void ct_studio(const char *js, const char *end, char *out, size_t cap) {
#ifdef _WIN32
    (void)js; (void)end; snprintf(out, cap, "error: Studio only works on Linux");
#else
    char *op = ct_str(js, end, "op"), *dir = ct_str(js, end, "folder"), *txt = NULL, *res = NULL, tmp[] = "/tmp/katana-studio-XXXXXX"; int made = 0;
    const char *vs, *ve; char self[1100], qb[1200], qd[4200], cmd[6000]; const ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1);
    if (op && !strcmp(op, "draw")) { free(op); free(dir); ct_studio_draw(js, end, out, cap); return; }
    const int make = op && !strcmp(op, "make"), cat = op && !strcmp(op, "catalog");
    if (!op || (!make && !cat && strcmp(op, "status"))) { snprintf(out, cap, "error: op must be make, status, catalog or draw"); goto done; }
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
