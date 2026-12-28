/* ---------- as imagens da conversa: a receita de cada uma, para o pedido seguinte partir dela ----------
 * Um pedido como "agora mais escuro" ou "a mesma personagem de lado" so faz sentido com a imagem anterior: o texto que a gerou, a
 * semente, o tamanho, o motor e o arquivo. Isso nao pode depender do que ainda esta no contexto do modelo: resultado de ferramenta sai na
 * compactacao, a sessao reaberta a frio volta curta, e a imagem feita pelo aplicativo nunca passou pelo agente. A lista mora no estado
 * duravel do trabalho (RzState em resume.c, evento I) e chega ao modelo por tres portas: o resultado da Render, a capsula do resumo e o
 * bloco de contexto do pedido (so as que ele ainda nao viu). A ferramenta Render resolve `from` por aqui, mesmo que o modelo nao veja nada.
 * A receita tambem vai dentro do PNG (texto iTXt "katana", render/sdgen.c): uma imagem feita fora do agente se explica sozinha. */
#define IMG_N 12                 /* as mais novas; a mais velha sai */
#define IMG_PROMPT 4000
typedef struct {
    int id, from, w, h, steps, seen;      /* from: numero da imagem de que esta partiu (0: nenhuma); seen: o modelo ja soube dela */
    long long seed, t;                    /* seed -1: desconhecida */
    double strength;                      /* quanto a imagem de partida podia mudar (0: nao se aplica) */
    char engine[8], path[400], ref[400], prompt[IMG_PROMPT];
} ImgRec;
static ImgRec *img_tab(int *n);           /* resume.c: a lista desta conversa */
static void img_put(const ImgRec *r);     /* resume.c: evento I (novo, ou o mesmo numero atualizado) */

static ImgRec *img_last(void) {
    int n; ImgRec *v = img_tab(&n), *b = NULL;
    for (int i = 0; i < n; i++) if (!b || v[i].id > b->id) b = &v[i];
    return b;
}
static void img_abs(const char *p, char *o, size_t cap) {
    char cwd[1024];
    if (fs_is_abs(p) || !getcwd(cwd, sizeof cwd)) snprintf(o, cap, "%s", p);
    else { while (p[0] == '.' && p[1] == '/') p += 2; snprintf(o, cap, "%s/%s", cwd, p); }
}
static ImgRec *img_by_path(const char *path) {
    char a[1500]; img_abs(path, a, sizeof a);
    int n; ImgRec *v = img_tab(&n), *b = NULL;
    for (int i = 0; i < n; i++) if (!strcmp(v[i].path, a) && (!b || v[i].id > b->id)) b = &v[i];
    return b;
}
/* "last", "3", "#3", "image 3", um caminho ou so o nome do arquivo; NULL = nao esta na lista */
static ImgRec *img_find(const char *spec) {
    while (*spec == ' ') spec++;
    if (!strcasecmp(spec, "last") || !strcasecmp(spec, "latest") || !strcasecmp(spec, "previous")) return img_last();
    const char *d = spec;
    if (!strncasecmp(d, "image", 5)) { d += 5; while (*d == ' ') d++; }
    if (*d == '#') d++;
    int n; ImgRec *v = img_tab(&n), *b = NULL;
    if (*d && strspn(d, "0123456789") == strlen(d)) {
        for (int i = 0; i < n; i++) if (v[i].id == atoi(d)) return &v[i];
        return NULL;
    }
    if ((b = img_by_path(spec))) return b;
    if (strchr(spec, '/')) return NULL;
    for (int i = 0; i < n; i++) { const char *s = strrchr(v[i].path, '/'); if (s && !strcmp(s + 1, spec) && (!b || v[i].id > b->id)) b = &v[i]; }
    return b;
}

/* le o tamanho e a receita de um PNG do katana; 1 = e um PNG (a receita pode faltar: prompt vazio) */
static int img_recipe(const char *path, ImgRec *r) {
    FILE *f = fopen(path, "rb"); if (!f) return 0;
    unsigned char h[8]; int png = 0;
    if (fread(h, 1, 8, f) == 8 && !memcmp(h, "\x89PNG\r\n\x1a\n", 8)) while (fread(h, 1, 8, f) == 8) {
        const uint32_t len = (uint32_t)h[0] << 24 | (uint32_t)h[1] << 16 | (uint32_t)h[2] << 8 | h[3];
        if (len > 0x7fffffffu || !memcmp(h + 4, "IDAT", 4) || !memcmp(h + 4, "IEND", 4)) break;      /* a receita vem antes dos pixels */
        if (!memcmp(h + 4, "IHDR", 4) && len == 13) {
            unsigned char b[13]; if (fread(b, 1, 13, f) != 13) break;
            r->w = b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]; r->h = b[4] << 24 | b[5] << 16 | b[6] << 8 | b[7]; png = 1;
            if (fseek(f, 4, SEEK_CUR) != 0) break;
            continue;
        }
        if (!memcmp(h + 4, "iTXt", 4) && len > 11 && len < 65536) {
            char *b = xalloc((size_t)len + 1, 1);
            if (fread(b, 1, len, f) != len) { free(b); break; }
            b[len] = 0;
            if (!memcmp(b, "katana\0\0\0\0\0", 11)) {      /* sem compressao, sem idioma, sem palavra traduzida */
                for (char *l = b + 11; *l; ) {
                    if (!strncmp(l, "prompt: ", 8)) { snprintf(r->prompt, sizeof r->prompt, "%s", l + 8); break; }
                    char *e = strchr(l, '\n'); if (e) *e = 0;
                    if (!strncmp(l, "engine: ", 8)) snprintf(r->engine, sizeof r->engine, "%.7s", l + 8);
                    else if (!strncmp(l, "seed: ", 6)) r->seed = atoll(l + 6);
                    else if (!strncmp(l, "steps: ", 7)) r->steps = atoi(l + 7);
                    else if (!strncmp(l, "strength: ", 10)) r->strength = atof(l + 10);
                    if (!e) break;
                    l = e + 1;
                }
            }
            free(b);
            if (fseek(f, 4, SEEK_CUR) != 0) break;
            continue;
        }
        if (fseek(f, (long)len + 4, SEEK_CUR) != 0) break;
    }
    fclose(f);
    return png;
}

/* poe na lista uma imagem feita fora da ferramenta (o aplicativo, a linha de comando). Devolve o numero, ou 0 se ja estava ou nao existe */
static int img_add_file(const char *path) {
    ImgRec r; memset(&r, 0, sizeof r); r.seed = -1;
    char a[1500]; img_abs(path, a, sizeof a);
    if (strlen(a) >= sizeof r.path || access(a, R_OK) != 0 || img_by_path(a)) return 0;
    img_recipe(a, &r);
    snprintf(r.path, sizeof r.path, "%s", a);
    const ImgRec *l = img_last();
    r.id = l ? l->id + 1 : 1; r.t = (long long)time(NULL);
    img_put(&r);
    return r.id;
}

/* parte das palavras de a (tres letras ou mais) que tambem estao em b; *words recebe quantas a tem */
static double img_share(const char *a, const char *b, int *words) {
    int w = 0, hit = 0;
#define IMG_WC(c) (isalnum((unsigned char)(c)) || (unsigned char)(c) >= 0x80)
    for (const char *p = a; *p; ) {
        while (*p && !IMG_WC(*p)) p++;
        const char *e = p; while (*e && IMG_WC(*e)) e++;
        const size_t l = (size_t)(e - p); if (!l) break;
        if (l >= 3) {
            w++;
            for (const char *q = b; *q; q++) if ((q == b || !IMG_WC(q[-1])) && !strncasecmp(q, p, l) && !IMG_WC(q[l])) { hit++; break; }
        }
        p = e;
    }
#undef IMG_WC
    if (words) *words = w;
    return w ? (double)hit / w : 0;
}
/* o texto novo descreve so a mudanca ("darker, at night") e nao a cena? Mais curto que o anterior e quase sem as palavras dele */
static int img_is_change(const char *now, const char *prev) {
    int wn, wp; img_share(now, prev, &wn); const double kept = img_share(prev, now, &wp);
    return wn < wp && kept < 0.34;
}
/* sem `from`: o pedido e outra versao desta imagem? Os dois textos tem pelo menos metade das palavras em comum */
static int img_is_kin(const char *now, const char *prev) {
    int wn, wp; const double a = img_share(now, prev, &wn), b = img_share(prev, now, &wp);
    return wn >= 3 && wp >= 3 && a >= 0.5 && b >= 0.5;
}
/* semente nova, positiva: a mesma chamada duas vezes da duas imagens diferentes */
static long long img_new_seed(void) {
    static unsigned k; const double t = now_sec();
    uint64_t h = 1469598103934665603ULL ^ (uint64_t)time(NULL); unsigned char b[sizeof t]; memcpy(b, &t, sizeof t);
    for (size_t i = 0; i < sizeof b; i++) { h ^= b[i]; h *= 1099511628211ULL; }
    h ^= (uint64_t)getpid() << 7 ^ ++k; h *= 1099511628211ULL; h ^= h >> 29;
    return (long long)(h % 2147483646u) + 1;
}
/* nenhuma imagem anterior e apagada: se o arquivo existe, -2, -3... antes da extensao */
static void img_free_name(char *p, size_t cap) {
    if (access(p, F_OK) != 0 && !img_by_path(p)) return;      /* o nome de uma imagem apagada tambem nao volta: o numero dela apontaria para outra */
    char base[1200], ext[40] = "";
    snprintf(base, sizeof base, "%s", p);
    char *dot = strrchr(base, '.'); if (dot && !strchr(dot, '/') && strlen(dot) < sizeof ext) { snprintf(ext, sizeof ext, "%s", dot); *dot = 0; }
    for (int i = 2; i < 10000; i++) { snprintf(p, cap, "%s-%d%s", base, i, ext); if (access(p, F_OK) != 0 && !img_by_path(p)) return; }
}

/* uma imagem em uma linha; pmax: bytes do texto que a gerou */
static void img_line(const ImgRec *r, Buf *o, size_t pmax) {
    char t[900], p[IMG_PROMPT];
    snprintf(t, sizeof t, "#%d %s (%s", r->id, r->path, r->engine[0] ? r->engine : "engine unknown"); buf_str(o, t);
    if (r->w > 0 && r->h > 0) { snprintf(t, sizeof t, ", %dx%d", r->w, r->h); buf_str(o, t); }
    if (r->seed >= 0) { snprintf(t, sizeof t, ", seed %lld", r->seed); buf_str(o, t); }
    if (r->steps > 0) { snprintf(t, sizeof t, ", %d steps", r->steps); buf_str(o, t); }
    if (r->from) { snprintf(t, sizeof t, ", from #%d", r->from); buf_str(o, t); }
    if (r->ref[0]) { snprintf(t, sizeof t, ", reference %s", r->ref); buf_str(o, t); }
    if (access(r->path, F_OK) != 0) buf_str(o, ", file gone");
    buf_str(o, ")");
    if (r->prompt[0]) {
        fc_cut(p, pmax + 1 < sizeof p ? pmax + 1 : sizeof p, r->prompt);
        for (char *c = p; *c; c++) if (*c == '\n' || *c == '\r') *c = ' ';
        buf_str(o, ": "); buf_str(o, p);
        if (strlen(r->prompt) > pmax) buf_str(o, "...");
    }
    buf_str(o, "\n");
}
/* a lista, da mais nova para a mais velha: a mais nova com o texto quase inteiro, as outras curtas. unseen: so as que o modelo nao viu */
static int img_list(Buf *o, int unseen, int max) {
    int n, got = 0, lim = 1 << 30; ImgRec *v = img_tab(&n);
    while (got < max) {
        const ImgRec *b = NULL;
        for (int i = 0; i < n; i++) if (v[i].id < lim && !(unseen && v[i].seen) && (!b || v[i].id > b->id)) b = &v[i];
        if (!b) break;
        img_line(b, o, got ? 240 : 1600); lim = b->id; got++;
    }
    return got;
}
/* dentro do resumo e da sessao reaberta a frio (rz_capsule); 1 se acrescentou algo */
static int img_capsule(Buf *o) {
    Buf l = {0};
    const int n = img_list(&l, 0, 6);
    if (n) { buf_str(o, KNF_IMAGES_CAPSULE); if (l.n && l.p[l.n - 1] == '\n') l.p[--l.n] = 0; buf_str(o, l.p); }
    free(l.p);
    return n > 0;
}
/* o item do bloco do pedido: imagens que o modelo ainda nao viu (feitas no aplicativo) */
static int img_unseen(char *out, size_t cap) {
    Buf l = {0}; out[0] = 0;
    const int n = img_list(&l, 1, 4);
    if (n) snprintf(out, cap, "%s", l.p);
    free(l.p);
    return n;
}
static void img_mark_seen(void) {
    int n; ImgRec *v = img_tab(&n);
    for (int i = 0; i < n; i++) if (!v[i].seen) { ImgRec r = v[i]; r.seen = 1; img_put(&r); }
}
