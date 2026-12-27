/* ---------- body/anatomy_core.c: vetores, ossos, curvas por estacoes, leitura do pedido ---------- */
typedef struct { double x, y, z; } AnV;
static AnV an_v(double x, double y, double z) { AnV r = {x, y, z}; return r; }
static AnV an_add(AnV a, AnV b) { return an_v(a.x + b.x, a.y + b.y, a.z + b.z); }
static AnV an_sub(AnV a, AnV b) { return an_v(a.x - b.x, a.y - b.y, a.z - b.z); }
static AnV an_mul(AnV a, double k) { return an_v(a.x * k, a.y * k, a.z * k); }
static AnV an_mad(AnV a, AnV d, double k) { return an_v(a.x + d.x * k, a.y + d.y * k, a.z + d.z * k); }
static AnV an_mix(AnV a, AnV b, double t) { return an_mad(a, an_sub(b, a), t); }
static double an_dot(AnV a, AnV b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static AnV an_cross(AnV a, AnV b) { return an_v(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static double an_len(AnV a) { return sqrt(an_dot(a, a)); }
static AnV an_unit(AnV a) { const double l = an_len(a); return l > 1e-12 ? an_mul(a, 1 / l) : an_v(0, 1, 0); }
static AnV an_perp(AnV a, AnV w) { return an_unit(an_mad(a, w, -an_dot(a, w))); }      /* a sem a parte ao longo de w (unitario) */
static AnV an_f3(const float *f) { return an_v(f[0], f[1], f[2]); }
static void an_to3(float *f, AnV a) { f[0] = (float)a.x; f[1] = (float)a.y; f[2] = (float)a.z; }
static double an_clamp(double x, double a, double b) { return x < a ? a : x > b ? b : x; }
static double an_lerp(double a, double b, double t) { return a + (b - a) * t; }
static double an_smooth(double a, double b, double x) { const double t = an_clamp((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }
/* gira a em torno de k (unitario); regra da mao direita */
static AnV an_rot(AnV a, AnV k, double deg) {
    const double r = deg * M_PI / 180, c = cos(r), s = sin(r);
    return an_add(an_add(an_mul(a, c), an_mul(an_cross(k, a), s)), an_mul(k, an_dot(k, a) * (1 - c)));
}
/* interpolacao em tabela crescente; fora dela, o valor da ponta */
static double an_tab(const double *x, const double *y, int n, double v) {
    if (v <= x[0]) return y[0];
    for (int i = 1; i < n; i++) if (v <= x[i]) return an_lerp(y[i - 1], y[i], (v - x[i - 1]) / (x[i] - x[i - 1]));
    return y[n - 1];
}
/* cubica monotona (Fritsch e Carlson, 1980): nao cria barriga entre estacoes */
static double an_curve(const double *x, const double *y, int n, double v) {
    if (n == 1 || v <= x[0]) return y[0];
    if (v >= x[n - 1]) return y[n - 1];
    int i = 0; while (i < n - 2 && v > x[i + 1]) i++;
    const double h = x[i + 1] - x[i], d = (y[i + 1] - y[i]) / h;
    double m[2];
    for (int k = 0; k < 2; k++) {
        const int j = i + k;
        if (j == 0 || j == n - 1) { m[k] = d; continue; }
        const double a = (y[j] - y[j - 1]) / (x[j] - x[j - 1]), b = (y[j + 1] - y[j]) / (x[j + 1] - x[j]);
        m[k] = a * b <= 0 ? 0 : 2 * a * b / (a + b);
    }
    const double t = (v - x[i]) / h, t2 = t * t, t3 = t2 * t;
    return (2 * t3 - 3 * t2 + 1) * y[i] + (t3 - 2 * t2 + t) * h * m[0] + (3 * t2 - 2 * t3) * y[i + 1] + (t3 - t2) * h * m[1];
}

/* ---- ossos ---- */
static int an_bone(const AnBody *b, const char *name) { for (int i = 0; i < b->nb; i++) if (!strcmp(b->bone[i].name, name)) return i; return -1; }
/* cria um osso; flex = eixo de flexao desejado no mundo (vira ortogonal ao osso) */
static int an_newbone(AnBody *b, const char *name, const char *role, int parent, AnV head, AnV tail, AnV flex) {
    if (b->nb >= AN_MAXBONE) return b->nb - 1;
    AnBone *o = &b->bone[b->nb];
    memset(o, 0, sizeof *o);
    snprintf(o->name, sizeof o->name, "%s", name); snprintf(o->role, sizeof o->role, "%s", role);
    o->parent = parent; o->lim_src = AN_SRC_CHOSEN;
    const AnV y = an_unit(an_sub(tail, head)), x = an_perp(flex, y), z = an_cross(x, y);
    an_to3(o->head, head); an_to3(o->tail, tail);
    const AnV c[3] = {x, y, z};
    for (int i = 0; i < 3; i++) { o->rot[i] = (float)c[i].x; o->rot[3 + i] = (float)c[i].y; o->rot[6 + i] = (float)c[i].z; }
    return b->nb++;
}
static AnV an_axis(const AnBone *o, int i) { return an_v(o->rot[i], o->rot[3 + i], o->rot[6 + i]); }
static AnV an_tolocal(const AnBone *o, AnV p) { const AnV d = an_sub(p, an_f3(o->head)); return an_v(an_dot(d, an_axis(o, 0)), an_dot(d, an_axis(o, 1)), an_dot(d, an_axis(o, 2))); }
static AnV an_toworld(const AnBone *o, AnV l) { return an_mad(an_mad(an_mad(an_f3(o->head), an_axis(o, 0), l.x), an_axis(o, 1), l.y), an_axis(o, 2), l.z); }
static double an_blen(const AnBone *o) { return an_len(an_sub(an_f3(o->tail), an_f3(o->head))); }
/* limites em graus a partir do repouso; escritos para o lado esquerdo ou o centro. No direito, Y e Z trocam de sinal */
static void an_lim(AnBody *b, int i, double x0, double x1, double y0, double y1, double z0, double z1, int src) {
    AnBone *o = &b->bone[i];
    const size_t n = strlen(o->name);
    const int right = n > 2 && !strcmp(o->name + n - 2, "_R");
    const double l[3][2] = {{x0, x1}, {right ? -y1 : y0, right ? -y0 : y1}, {right ? -z1 : z0, right ? -z0 : z1}};
    for (int a = 0; a < 3; a++) for (int k = 0; k < 2; k++) o->lim[a][k] = (float)l[a][k];
    o->lim_src = src;
}
static AnV an_side(AnV a, int s) { return an_v(a.x * s, a.y, a.z); }                      /* ponto ou direcao: espelha */
static AnV an_sideax(AnV a, int s) { return s > 0 ? a : an_v(a.x, -a.y, -a.z); }          /* eixo de rotacao: espelha como pseudovetor */
/* cria o par _L e _R a partir da descricao do lado esquerdo; devolve o indice do esquerdo (o direito e o seguinte da mesma chamada) */
static void an_pair(AnBody *b, const char *name, const char *role, int parentL, int parentR, AnV h, AnV t, AnV flex, int *L, int *R) {
    char n[24];
    for (int s = 1; s >= -1; s -= 2) {
        snprintf(n, sizeof n, "%.20s_%c", name, s > 0 ? 'L' : 'R');
        const int i = an_newbone(b, n, role, s > 0 ? parentL : parentR, an_side(h, s), an_side(t, s), an_sideax(flex, s));
        if (s > 0) *L = i; else *R = i;
    }
}
static void an_lim2(AnBody *b, int L, int R, double x0, double x1, double y0, double y1, double z0, double z1, int src) {
    an_lim(b, L, x0, x1, y0, y1, z0, z1, src); an_lim(b, R, x0, x1, y0, y1, z0, z1, src);
}
static void an_mark(AnBody *b, const char *name, int bone, AnV p, double girth) {
    if (b->nk >= AN_MAXMARK) return;
    AnMark *m = &b->mark[b->nk++];
    snprintf(m->name, sizeof m->name, "%s", name); m->bone = bone; an_to3(m->p, p); m->girth = (float)girth;
}

/* ---- leitura do objeto JSON do pedido: so chaves do primeiro nivel ---- */
/* acha o valor de uma chave; 1 = achou. tipo: 's' texto, 'n' numero, 'o' outro */
static int an_json(const char *js, const char *key, char *out, size_t cap, char *type) {
    int depth = 0; const char *p = js ? js : "";
    while (*p) {
        if (*p == '"') {
            const char *s = ++p; while (*p && *p != '"') { if (*p == '\\' && p[1]) p++; p++; }
            const size_t n = (size_t)(p - s); if (*p) p++;
            const char *q = p; while (*q == ' ' || *q == '\n' || *q == '\t' || *q == '\r') q++;
            if (depth == 1 && *q == ':') {
                q++; while (*q == ' ' || *q == '\n' || *q == '\t' || *q == '\r') q++;
                if (n == strlen(key) && !strncmp(s, key, n)) {
                    size_t k = 0;
                    if (*q == '"') { q++; while (*q && *q != '"' && k + 1 < cap) { if (*q == '\\' && q[1]) q++; out[k++] = *q++; } *type = 's'; }
                    else if (*q == '{' || *q == '[') *type = 'o';
                    else { while (*q && !strchr(",}] \n\r\t", *q) && k + 1 < cap) out[k++] = *q++; *type = (*out == '-' || (*out >= '0' && *out <= '9')) && k ? 'n' : 'o'; }
                    out[k] = 0; return 1;
                }
                p = q; if (*p == '"') { p++; while (*p && *p != '"') { if (*p == '\\' && p[1]) p++; p++; } if (*p) p++; }
            }
            continue;
        }
        if (*p == '{' || *p == '[') depth++;
        else if (*p == '}' || *p == ']') depth--;
        p++;
    }
    return 0;
}
