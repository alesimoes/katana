/* ---------- tarefas separadas (held-out) do codebench: nunca viram dados de treino ----------
 * O portao (katana codebench gate) mede o que o treino fez; se as sessoes das tarefas do portao entrassem no treino, o
 * portao mediria memoria. A lista do portao (tools/codebench/gate.txt) define a separacao: uma tarefa e separada quando
 * o nome casa com uma linha da lista ou quando a familia dela casa com a familia de uma linha. Familia = o nome ate o
 * primeiro ponto: as tarefas forjadas (katana codebench forge) se chamam <origem>.m01, <origem>.s01, entao um mutante de
 * uma tarefa do portao e do portao tambem, onde quer que esteja. As tarefas de ~/.katana/gate/tasks (replays do portao)
 * tambem sao separadas. Quem coleta treino (codebench run --sessions, specialize --approved, export --bench, learn)
 * pergunta aqui. Portavel: so le arquivos. */

typedef struct { char **e; int n; } HoList;

/* glob simples: * ? [abc] [a-z] */
static int ho_glob(const char *p, const char *s) {
    for (; *p; p++, s++) {
        if (*p == '*') {
            while (p[1] == '*') p++;
            if (!p[1]) return 1;
            for (; *s; s++) if (ho_glob(p + 1, s)) return 1;
            return ho_glob(p + 1, s);
        }
        if (!*s) return 0;
        if (*p == '?') continue;
        if (*p == '[') {
            const char *q = p + 1; int neg = 0, ok = 0;
            if (*q == '!' || *q == '^') { neg = 1; q++; }
            for (int first = 1; *q && (*q != ']' || first); q++, first = 0) {
                if (q[1] == '-' && q[2] && q[2] != ']') { if (*s >= q[0] && *s <= q[2]) ok = 1; q += 2; }
                else if (*q == *s) ok = 1;
            }
            if (ok == neg) return 0;
            p = *q ? q : q - 1;
            continue;
        }
        if (*p != *s) return 0;
    }
    return !*s;
}

static void ho_family(const char *name, char *out, size_t cap) {
    snprintf(out, cap, "%s", name);
    char *d = strchr(out, '.'); if (d) *d = 0;
}

static void ho_add(HoList *l, const char *s) { l->e = realloc(l->e, sizeof(char *) * (size_t)(l->n + 1)); l->e[l->n++] = strdup(s); }
static void ho_free(HoList *l) { for (int i = 0; i < l->n; i++) free(l->e[i]); free(l->e); l->e = NULL; l->n = 0; }

/* le as linhas de uma lista (nome ou glob por linha, # comenta) */
static int ho_read_list(const char *path, HoList *l) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    char line[1024];
    while (fgets(line, sizeof line, f)) {
        char *h = strchr(line, '#'); if (h) *h = 0;
        char *s = line; while (*s == ' ' || *s == '\t') s++;
        size_t n = strlen(s); while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n')) s[--n] = 0;
        if (n) ho_add(l, s);
    }
    fclose(f);
    return 1;
}

/* pasta do codebench: tools/codebench na pasta atual, ou ao lado do binario; 1 se achou gate.txt */
static int ho_bench_dir(char *out, size_t cap) {
    char p[2400];
    snprintf(p, sizeof p, "tools/codebench/gate.txt");
    FILE *f = fopen(p, "rb");
    if (f) { fclose(f); snprintf(out, cap, "tools/codebench"); return 1; }
    char self[2048] = "";
#ifdef _WIN32
    const DWORD n = GetModuleFileNameA(NULL, self, sizeof self - 1); self[n] = 0;
    char *sl = strrchr(self, '\\');
#else
    const ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1); self[n > 0 ? n : 0] = 0;
    char *sl = strrchr(self, '/');
#endif
    if (!sl) return 0;
    *sl = 0;
    snprintf(p, sizeof p, "%s/tools/codebench/gate.txt", self);
    f = fopen(p, "rb");
    if (!f) return 0;
    fclose(f);
    snprintf(out, cap, "%s/tools/codebench", self);
    return 1;
}

/* a lista separada: gate.txt da pasta do codebench (bench NULL: procura) e os replays de ~/.katana/gate/tasks.
 * Devolve 0 quando nao achou gate.txt (quem coleta treino deve parar: sem a lista nao ha como garantir a separacao). */
static int ho_load(const char *bench, HoList *l) {
    l->e = NULL; l->n = 0;
    char dir[2400], p[2600];
    if (bench) snprintf(dir, sizeof dir, "%s", bench);
    else if (!ho_bench_dir(dir, sizeof dir)) return 0;
    snprintf(p, sizeof p, "%s/gate.txt", dir);
    if (!ho_read_list(p, l)) return 0;
#ifndef _WIN32
    const char *home = getenv("HOME");
    if (home) {
        snprintf(p, sizeof p, "%s/.katana/gate/tasks", home);
        DIR *d = opendir(p);
        if (d) { struct dirent *de; while ((de = readdir(d))) if (de->d_name[0] != '.') ho_add(l, de->d_name); closedir(d); }
    }
#endif
    return 1;
}

static int ho_is_heldout(const HoList *l, const char *task) {
    if (!task || !*task) return 0;
    char ft[512], fe[512];
    ho_family(task, ft, sizeof ft);
    for (int i = 0; i < l->n; i++) {
        if (ho_glob(l->e[i], task)) return 1;
        ho_family(l->e[i], fe, sizeof fe);
        if (ho_glob(fe, ft)) return 1;
    }
    return 0;
}

/* tarefa de um caminho de sessao do codebench (<pasta>/<tarefa>.<tentativa>.ksess) */
static void ho_task_of_session(const char *path, char *out, size_t cap) {
    const char *b = path, *s;
    for (s = path; *s; s++) if (*s == '/' || *s == '\\') b = s + 1;
    snprintf(out, cap, "%s", b);
    size_t n = strlen(out);
    if (n > 6 && !strcmp(out + n - 6, ".ksess")) { out[n - 6] = 0; char *d = strrchr(out, '.'); if (d) *d = 0; }
}
