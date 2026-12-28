/* ---------- navegacao no computador: acha onde esta uma pasta ou projeto citado com caminho errado ----------
 * A busca em largura pelo nome (pastas rasas primeiro) serve a nota de lugar (place_note) e a correcao de caminho que nao existe. */
#ifndef _WIN32
#define FF_MAX 400
typedef struct { char path[1024]; int dir, rank, depth; long long size; time_t mt; } FfHit;
typedef struct { const char *needle; int kind; FfHit *h; int n, total; long visited; double t0; int stop;
                 dev_t sdev[64]; ino_t sino[64]; int nseen;
                 char **q; int *qd; int qn, qcap; } FfSt;   /* fila da busca em largura (pastas rasas primeiro) */     /* pastas ja percorridas por um atalho (nao repetir pelo disco) */
static int ff_cmp(const void *a, const void *b) {
    const FfHit *x = (const FfHit *)a, *y = (const FfHit *)b;
    if (x->rank != y->rank) return x->rank - y->rank;            /* nome exato, depois comeco do nome, depois parte do nome */
    if (x->depth != y->depth) return x->depth - y->depth;        /* mais perto da raiz primeiro */
    return x->mt < y->mt ? 1 : x->mt > y->mt ? -1 : strcmp(x->path, y->path);
}
static void ff_push(FfSt *s, const char *dir, int depth) {
    if (s->qn == s->qcap) {
        s->qcap = s->qcap * 2 + 256;
        s->q = (char **)realloc(s->q, sizeof(char *) * (size_t)s->qcap); s->qd = (int *)realloc(s->qd, sizeof(int) * (size_t)s->qcap);
        if (!s->q || !s->qd) die("sem memoria");
    }
    s->q[s->qn] = strdup(dir); s->qd[s->qn] = depth; s->qn++;
}
static void ff_dir(FfSt *s, const char *dir, int depth) {
    if (s->stop || depth > 12) return;
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *e;
    while (!s->stop && (e = readdir(d)) != NULL) {
        const char *nm = e->d_name;
        if (strcmp(nm, ".") == 0 || strcmp(nm, "..") == 0) continue;
        if (++s->visited % 2000 == 0 && (s->visited > 600000 || now_sec() - s->t0 > 5.0)) { s->stop = 1; break; }
        const size_t nl = strlen(nm), kl = strlen(s->needle);
        int hit = 0, at = 0;
        for (size_t i = 0; !hit && i + kl <= nl; i++) if (ci_ncmp(nm + i, s->needle, kl) == 0) { hit = 1; at = (int)i; }
        if (!hit && e->d_type == DT_REG) continue;                      /* arquivo comum que nao bate: nem consulta o disco */
        char full[1024]; struct stat st;
        if ((size_t)snprintf(full, sizeof full, "%s%s%s", dir, dir[strlen(dir) - 1] == '/' ? "" : "/", nm) >= sizeof full) continue;
        if (lstat(full, &st) != 0) continue;
        const int lnk = S_ISLNK(st.st_mode);
        if (lnk && (depth > 1 || stat(full, &st) != 0)) continue;       /* atalhos so perto da raiz da busca (sem ciclos) */
        const int isd = S_ISDIR(st.st_mode);
        if (!isd && !S_ISREG(st.st_mode)) continue;
        if (hit && (s->kind == 0 || (s->kind == 1) == !isd)) {
            s->total++;
            if (s->n < FF_MAX) { FfHit *h = &s->h[s->n++]; snprintf(h->path, sizeof h->path, "%s", full); h->dir = isd; h->rank = at == 0 && nl == kl ? 0 : at == 0 ? 1 : 2; h->depth = depth; h->size = (long long)st.st_size; h->mt = st.st_mtime; }
        }
        /* pastas escondidas e de lixo nao sao percorridas (mas o nome delas pode ser o resultado, acima) */
        if (!isd || nm[0] == '.' || sf_skip_dir(nm) || env_noise(nm) || !strcmp(nm, "sys") || !strcmp(nm, "dev") || !strcmp(nm, "snap") || !strcmp(nm, "CMakeFiles") || !strcmp(nm, "site-packages")) continue;
        int seen = 0;
        for (int k = 0; k < s->nseen; k++) if (s->sdev[k] == st.st_dev && s->sino[k] == st.st_ino) seen = 1;
        if (seen) continue;
        if (lnk && s->nseen < 64) { s->sdev[s->nseen] = st.st_dev; s->sino[s->nseen] = st.st_ino; s->nseen++; }
        ff_push(s, full, depth + 1);
    }
    closedir(d);
}
/* percorre a fila em largura ate acabar ou estourar o tempo */
static void ff_run(FfSt *s) {
    for (int i = 0; i < s->qn; i++) { if (!s->stop) ff_dir(s, s->q[i], s->qd[i]); free(s->q[i]); }
    free(s->q); free(s->qd); s->q = NULL; s->qd = NULL; s->qn = s->qcap = 0;
}

/* ---- caminho que nao existe: acha onde ele estaria de verdade. O modelo costuma escrever o caminho como o usuario falou ("mnt/dados/greymod")
 * e o katana o resolve contra a pasta de trabalho. Aqui procura, pelo nome de cada pedaco que falta (da direita para a esquerda, sem
 * os nomes comuns), uma pasta ou arquivo com esse nome exato no disco, e refaz o caminho com o resto. Devolve 1 e a sugestao em out ---- */
static int ff_resolve_missing(const char *abs, char *out, size_t cap) {
    static const char *const generic[] = {"src", "lib", "bin", "docs", "doc", "home", "mnt", "usr", "var", "opt", "tmp", "etc", "data", "dados", "source", "test", "tests", "build", "include", NULL};
    char buf[4200], *comp[64], *sv = NULL; int n = 0;
    snprintf(buf, sizeof buf, "%s", abs);
    for (char *p = strtok_r(buf, "/", &sv); p && n < 64; p = strtok_r(NULL, "/", &sv)) comp[n++] = p;
    char pre[4200] = ""; int k = 0;
    for (; k < n; k++) { char t[4300]; snprintf(t, sizeof t, "%s/%s", pre, comp[k]); if (access(t, F_OK) != 0) break; snprintf(pre, sizeof pre, "%s", t); }
    if (k >= n) return 0;
    char found[4][1100]; int nf = 0, mj = k, dirhint = 0, hj = 0; const double tstart = now_sec();
    int order[66], no = 0;                            /* pastas primeiro (da direita para a esquerda), o arquivo por ultimo */
    for (int j = n - 2; j >= k; j--) order[no++] = j;
    order[no++] = n - 1;                              /* por ultimo o proprio ultimo pedaco (um nome de pasta citado); so aceita pastas */
    for (int oi = 0; oi < no && nf == 0; oi++) {
        const int j = order[oi];
        const char *nd = comp[j];
        if (strlen(nd) < 3) continue;
        int gen = 0; for (int g = 0; generic[g]; g++) if (!strcasecmp(nd, generic[g])) gen = 1;
        if (gen) continue;
        char roots[10][1100]; int nr = 0;               /* discos de dados primeiro, a home por ultimo; cada raiz com o seu tempo (1,5 s) */
        char home[1100]; agent_home(home, sizeof home);
        FILE *mf = fopen("/proc/mounts", "r"); char ln[2048], dev[512], mp[1024], fs[64];
        while (mf && fgets(ln, sizeof ln, mf) && nr < 8) {
            if (sscanf(ln, "%511s %1023s %63s", dev, mp, fs) != 3) continue;
            if (!strstr("ext4 ext3 ext2 btrfs xfs f2fs ntfs ntfs3 vfat exfat fuseblk zfs", fs)) continue;
            if (strcmp(mp, "/") == 0 || strncmp(mp, "/boot", 5) == 0 || strncmp(mp, "/snap", 5) == 0 || strncmp(mp, "/var", 4) == 0) continue;
            if (strncmp(mp, home, strlen(home)) == 0 || strncmp(home, mp, strlen(mp)) == 0) continue;
            if (strncmp(mp, "/run/media", 10) == 0 || strncmp(mp, "/media", 6) == 0) continue;      /* removiveis: podem travar a leitura */
            snprintf(roots[nr++], sizeof roots[0], "%s", mp);
        }
        if (mf) fclose(mf);
        snprintf(roots[nr++], sizeof roots[0], "%s", home);
        for (int ri = 0; ri < nr && nf == 0 && now_sec() - tstart < 4.0; ri++) {
            FfSt s; memset(&s, 0, sizeof s);
            s.needle = nd; s.kind = 0; s.h = (FfHit *)malloc(sizeof(FfHit) * FF_MAX);
            if (!s.h) return 0;
            s.t0 = now_sec() - 3.5;
            ff_push(&s, roots[ri], 0);
            ff_run(&s);
            qsort(s.h, (size_t)s.n, sizeof *s.h, ff_cmp);
            int ok = 0; char tmp[4][1100];
            for (int i = 0; i < s.n && ok < 4; i++) {
                if (s.h[i].rank != 0) continue;
                char cand[2400]; size_t o = (size_t)snprintf(cand, sizeof cand, "%s", s.h[i].path);
                for (int q = j + 1; q < n && o < sizeof cand - 300; q++) o += (size_t)snprintf(cand + o, sizeof cand - o, "/%s", comp[q]);
                if (access(cand, F_OK) == 0 && strlen(cand) < sizeof tmp[0]) { if (j < n - 1 || s.h[i].dir) snprintf(tmp[ok++], sizeof tmp[0], "%s", cand); }
                else if (s.h[i].dir && !dirhint && j < n - 1) { dirhint = 1; hj = j; snprintf(found[3], sizeof found[0], "%s", s.h[i].path); }      /* a pasta existe, so falta o que vem depois */
            }
            free(s.h);
            for (int i = 0; i < ok && nf < 4; i++) snprintf(found[nf++], sizeof found[0], "%s", tmp[i]);
            if (nf) mj = j;
        }
    }
    if (!nf && dirhint) {
        char rest[600] = ""; size_t ro = 0;
        for (int q = hj + 1; q < n && ro < 500; q++) ro += (size_t)snprintf(rest + ro, sizeof rest - ro, "%s%s", q > hj + 1 ? "/" : "", comp[q]);
        snprintf(out, cap, "The folder \"%s\" exists at %s, but %s is not in it. List it with Bash (ls) or Find (path=that folder) to see what it has.", comp[hj], found[3], rest);
        return 1;
    }
    if (!nf) return 0;
    size_t o = (size_t)snprintf(out, cap, "Did you mean: ");
    for (int i = 0; i < nf && o + 1200 < cap; i++) o += (size_t)snprintf(out + o, cap - o, "%s%s", i ? ", " : "", found[i]);
    snprintf(out + o, cap - o, "? (katana looked for a folder or file with the name \"%s\" on this machine and rebuilt the path)", comp[mj]);
    return 1;
}

/* ---- o usuario cita uma pasta ou projeto ("o projeto greymod em mnt/dados/greymod") que nao existe a partir da pasta de trabalho:
 * o katana acha onde ela esta e avisa o modelo no inicio do pedido. Candidatos: pedacos com 2 ou mais barras (ou comecando por / ~/ ./)
 * e a palavra depois de pasta/projeto/folder/project/repo. No maximo 2 buscas por pedido. Devolve 1 e a nota em out ---- */
static char g_place_dirs[4][1100]; static int g_place_nd;      /* pastas citadas no pedido e achadas (existentes ou resolvidas): o laco as indexa */
static void place_add(const char *p) {
    struct stat st; if (g_place_nd >= 4 || stat(p, &st) != 0 || !S_ISDIR(st.st_mode)) return;
    for (int i = 0; i < g_place_nd; i++) if (!strcmp(g_place_dirs[i], p)) return;
    snprintf(g_place_dirs[g_place_nd++], sizeof g_place_dirs[0], "%s", p);
}
static int place_note_raw(const char *msg, char *out, size_t cap) {
    g_place_nd = 0;
    char cwd[1500]; if (!getcwd(cwd, sizeof cwd)) return 0;
    char cands[4][700]; int nc = 0;
    static const char *const trig[] = {"pasta", "folder", "diretorio", "projeto", "project", "repo", "repositorio", "repository", NULL};
    static const char *const filler[] = {"chamado", "chamada", "named", "called", "o", "a", "de", "do", "da", "the", "um", "uma", "nome", NULL};
    /* "create a folder notes": a pasta ainda nao existe porque o pedido e cria-la; procurar no disco outra pasta com esse nome mandava o modelo
       trabalhar num projeto alheio (teste de stress t04). Um verbo de criar nas 3 palavras antes de pasta/projeto desarma a busca pelo nome */
    static const char *const mkverb[] = {"create", "creates", "creating", "make", "makes", "making", "mkdir", "new", "add", "init", "initialize", "start", "scaffold", "generate",
        "crie", "cria", "criar", "criando", "faca", "fazer", "nova", "novo", "gere", "gerar", "inicie", "iniciar", "adicione", "adicionar", NULL};
    static const char *const mkloc[] = {"in", "inside", "into", "under", "from", "at", "within", "em", "na", "no", "dentro", "sob", NULL};
    char w[700]; int wl = 0; const char *p = msg; int armed = 0, skipped = 0, mk_age = 99;
    for (;; p++) {
        const int c = (unsigned char)*p;
        const int wc = c && !isspace(c) && c != ',' && c != ';' && c != ':' && c != '"' && c != '\'' && c != '(' && c != ')' && c != '`' && c != '?' && c != '!';
        if (wc) { if (wl < (int)sizeof w - 1) w[wl++] = (char)c; if (c) continue; }
        if (wl) {
            w[wl] = 0; while (wl && (w[wl - 1] == '.')) w[--wl] = 0;
            int slashes = 0; for (int i = 0; i < wl; i++) if (w[i] == '/') slashes++;
            char lw[700]; for (int i = 0; i <= wl; i++) lw[i] = (char)tolower((unsigned char)w[i]);
            const int pathlike = slashes >= 2 || (slashes >= 1 && (fs_is_abs(w) || w[0] == '~' || w[0] == '.')) ;
            const char *lastc = strrchr(w, '/'); const int filelike = lastc && strchr(lastc + 1, '.');      /* arquivo citado, nao um lugar */
            if (pathlike && !filelike && wl >= 6 && strncmp(w, "//", 2) != 0 /* o resto de "https:" (o dois-pontos separa palavras): um endereco nao e pasta, e procura-lo no disco custava segundos */ && !strstr(w, "://") && strncmp(w, "http", 4) != 0 && nc < 4) {
                char t[1500];
                if (fs_is_abs(w)) snprintf(t, sizeof t, "%s", w);
                else if (w[0] == '~') { char h[1100]; agent_home(h, sizeof h); snprintf(t, sizeof t, "%s%s", h, w + 1); }
                else snprintf(t, sizeof t, "%s/%s", cwd, w);
                if (access(t, F_OK) != 0) snprintf(cands[nc++], sizeof cands[0], "%s", t); else place_add(t);
            } else if (armed) {
                int isf = 0; for (int i = 0; filler[i]; i++) if (!strcmp(lw, filler[i])) isf = 1;
                if (isf && skipped < 2) skipped++;
                else {
                    armed = 0; skipped = 0;
                    int ok = wl >= 4 && wl < 60 && !slashes; for (int i = 0; ok && i < wl; i++) if (!isalnum((unsigned char)w[i]) && w[i] != '_' && w[i] != '-' && w[i] != '.') ok = 0;
                    static const char *const stopw[] = {"que", "esta", "para", "this", "that", "com", "uma", "onde", "como", "your", "seu", "nosso", "atual", NULL};
                    for (int i = 0; ok && stopw[i]; i++) if (!strcmp(lw, stopw[i])) ok = 0;
                    if (ok && nc < 4) { char t[1500]; snprintf(t, sizeof t, "%s/%s", cwd, w); if (access(t, F_OK) != 0) snprintf(cands[nc++], sizeof cands[0], "%s", t); }
                }
            }
            for (int i = 0; trig[i]; i++) if (!strcmp(lw, trig[i])) { armed = mk_age > 3; skipped = 0; }
            mk_age++;
            for (int i = 0; mkverb[i]; i++) if (!strcmp(lw, mkverb[i])) mk_age = 0;
            for (int i = 0; mkloc[i]; i++) if (!strcmp(lw, mkloc[i])) mk_age = 99;      /* "create x.txt in the folder foo": foo e um lugar que ja existe */
            wl = 0;
        }
        if (!c) break;
    }
    size_t o = 0; int searched = 0; char seen[4][1100]; int ns = 0;
    for (int i = 0; i < nc && searched < 2; i++) {
        char sug[1500]; searched++;
        if (!ff_resolve_missing(cands[i], sug, sizeof sug) || strncmp(sug, "Did you mean: ", 14) != 0) continue;
        char *q = strchr(sug, '?'); if (q) *q = 0;
        { char first[1100]; snprintf(first, sizeof first, "%s", sug + 14); char *cm = strstr(first, ", "); if (cm) *cm = 0; place_add(first); }      /* a primeira pasta achada tambem e indexada */
        int dup = 0; for (int k = 0; k < ns; k++) if (!strcmp(seen[k], sug + 14)) dup = 1;
        if (dup) continue;
        if (ns < 4) snprintf(seen[ns++], sizeof seen[0], "%s", sug + 14);
        const char *shown = cands[i] + (strncmp(cands[i], cwd, strlen(cwd)) == 0 && cands[i][strlen(cwd)] == '/' ? strlen(cwd) + 1 : 0);
        if (o + 700 < cap) o += KNOTE(PLACE, out + o, cap - o, o ? "\n" : "", shown, cwd, sug + 14);
    }
    return o > 0;
}
/* o mesmo pedido na mesma pasta em poucos segundos da o mesmo resultado: o UIOE (interpretar) e o laco (nota legada) chamam as duas, e achar a pasta
   citada varre o disco (centenas de ms); a segunda chamada reaproveita a primeira (o texto da nota e as pastas achadas) */
static int place_note(const char *msg, char *out, size_t cap) {
    static char k_msg[4096], k_cwd[1500], k_out[4096], k_dirs[4][1100]; static int k_ret, k_nd; static time_t k_t;
    char cwd[1500]; const time_t now = time(NULL); const int cwd_ok = getcwd(cwd, sizeof cwd) != NULL;
    if (cwd_ok && out && k_t && now - k_t <= 10 && strlen(k_out) + 700 < cap && !strcmp(k_cwd, cwd) && strlen(msg) < sizeof k_msg && !strcmp(k_msg, msg)) {
        g_place_nd = k_nd; for (int i = 0; i < k_nd; i++) snprintf(g_place_dirs[i], sizeof g_place_dirs[0], "%s", k_dirs[i]);
        snprintf(out, cap, "%s", k_out);
        return k_ret;
    }
    const int r = place_note_raw(msg, out, cap);
    if (cwd_ok && out && strlen(msg) < sizeof k_msg && strlen(out) < sizeof k_out && strlen(out) + 700 < cap) {
        snprintf(k_msg, sizeof k_msg, "%s", msg); snprintf(k_cwd, sizeof k_cwd, "%s", cwd); snprintf(k_out, sizeof k_out, "%s", out);
        k_ret = r; k_nd = g_place_nd; for (int i = 0; i < k_nd && i < 4; i++) snprintf(k_dirs[i], sizeof k_dirs[0], "%s", g_place_dirs[i]); k_t = now;
    }
    return r;
}
#else
/* a busca de lugares percorre o disco com nomes POSIX: sem ela no Windows */
static char g_place_dirs[4][1100]; static int g_place_nd;
static int ff_resolve_missing(const char *abs, char *out, size_t cap) { (void)abs; (void)out; (void)cap; return 0; }
static int place_note(const char *msg, char *out, size_t cap) { (void)msg; (void)cap; out[0] = 0; return 0; }
#endif
