/* ---------- body/check_glb.c: le um GLB para a conferencia (docs/body/check.md) ----------
 * Cada no com malha vira um BckMesh com os vertices ja no mundo (matriz do no, ou pele com a pose dos nos). Os ossos sao os nos.
 * Eixos do glTF: y para cima, frente em +z, lado esquerdo do personagem em +x. Prefixo bck_. */
#define BCK_K 8                     /* influencias por vertice guardadas (JOINTS_0 e JOINTS_1) */
enum { BK_CLOTH = 0, BK_BODY, BK_HAIR, BK_EYE, BK_ITEM };       /* BK_ITEM: arma, bolsa, o que se segura: pode tocar a mao */
typedef struct {
    char name[96]; int parent, joint, depth;    /* joint: usado por alguma pele */
    double m[16], pos[3], tail[3], scale[3];
    int role, side, given; double wsum;                 /* papel no esqueleto (check_rig.c); soma dos pesos recebidos */
} BckNode;
typedef struct {
    char name[96]; int node, nv, nt, skinned, kind, has_n, flip, only;
    float *p0, *p, *n;              /* posicao no arquivo, posicao no mundo, normal no mundo */
    int *t, *j; float *w; uint8_t *two; float *col;     /* triangulos; no e peso por influencia; material dos dois lados; cor do triangulo */
    int *weld, nweld;               /* vertices no mesmo lugar tem o mesmo numero */
    long bad_index, bad_num, w_zero, w_sum, bad_joint;
} BckMesh;
typedef struct { BckNode *nd; int nn; BckMesh *m; int nm; int njoint, nskin, nanim, posed, skipped, lods; double age; char err[300]; } BckScene;      /* age: idade que o arquivo diz (extras.body), 0 = nao diz */

static int bck_finite(float f) { uint32_t u; memcpy(&u, &f, 4); return (u & 0x7f800000u) != 0x7f800000u; }      /* o -ffast-math tira o isnan */
static void bck_mul(double *o, const double *a, const double *b) {
    double r[16];
    for (int c = 0; c < 4; c++) for (int l = 0; l < 4; l++) r[c * 4 + l] = a[l] * b[c * 4] + a[4 + l] * b[c * 4 + 1] + a[8 + l] * b[c * 4 + 2] + a[12 + l] * b[c * 4 + 3];
    memcpy(o, r, sizeof r);
}
static double bck_det(const double *m) { return m[0] * (m[5] * m[10] - m[9] * m[6]) - m[4] * (m[1] * m[10] - m[9] * m[2]) + m[8] * (m[1] * m[6] - m[5] * m[2]); }
static double bck_dist(const double *a, const double *b) { const double x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return sqrt(x * x + y * y + z * z); }
static double bck_segdist(const double *p, const double *a, const double *b) {       /* distancia do ponto ao segmento */
    double d[3], q[3], l = 0, t = 0;
    for (int i = 0; i < 3; i++) { d[i] = b[i] - a[i]; l += d[i] * d[i]; t += (p[i] - a[i]) * d[i]; }
    t = l > 1e-18 ? t / l : 0; if (t < 0) t = 0; if (t > 1) t = 1;
    for (int i = 0; i < 3; i++) q[i] = a[i] + t * d[i];
    return bck_dist(p, q);
}

static const char *bck_last(const char *s) { const char *r = s; for (const char *p = s; *p; p++) if (*p == '.' && ((p[1] | 32) >= 'a' && (p[1] | 32) <= 'z')) r = p + 1; return r; }      /* "heroi.corpo.001" -> "corpo.001" */
/* separa o nome em palavras minusculas sem acento: camelCase, numeros e sinais separam; devolve quantas */
static int bck_words(const char *s, char w[12][32]) {
    int n = 0, l = 0, prev = 0;
    for (const unsigned char *p = (const unsigned char *)s; ; p++) {
        int c = *p, k = 0;                       /* k: 1 letra minuscula, 2 maiuscula, 3 numero */
        if (c == 0xC3 && p[1]) { const int d = *++p & 0x9F; c = d <= 5 ? 'a' : d == 7 ? 'c' : d >= 8 && d <= 11 ? 'e' : d >= 12 && d <= 15 ? 'i' : d >= 18 && d <= 22 ? 'o' : d >= 25 && d <= 28 ? 'u' : 'x'; k = 1; }
        else if (c >= 'a' && c <= 'z') k = 1; else if (c >= 'A' && c <= 'Z') { k = 2; c += 32; } else if (c >= '0' && c <= '9') k = 3;
        const int next_low = p[0] && p[1] >= 'a' && p[1] <= 'z';
        if (l && (!k || (k == 2 && prev == 1) || (k == 2 && prev == 2 && next_low) || (k == 3) != (prev == 3))) { w[n][l] = 0; l = 0; if (++n == 12) return n; }
        if (!c) break;
        if (k && l < 31) w[n][l++] = (char)c;
        prev = k;
    }
    return n;
}
static int bck_has(const char *j, const char *list) {       /* alguma das palavras de list (separadas por |) aparece em j */
    char t[40]; for (const char *p = list; *p;) { const size_t n = strcspn(p, "|"); if (n < sizeof t) { memcpy(t, p, n); t[n] = 0; if (strstr(j, t)) return 1; } p += n + (p[n] == '|'); }
    return 0;
}
static int bck_is(char w[12][32], int n, const char *list) { /* alguma palavra e exatamente uma de list */
    for (const char *p = list; *p;) { const size_t l = strcspn(p, "|"); for (int i = 0; i < n; i++) if (strlen(w[i]) == l && !memcmp(w[i], p, l)) return 1; p += l + (p[l] == '|'); }
    return 0;
}
/* extras.role dos corpos do katana (docs/body/rig.md): dispensa adivinhar pelo nome */
enum { BCR_NONE = 0, BCR_SKIP, BCR_HIPS, BCR_SPINE, BCR_NECK, BCR_HEAD, BCR_CLAV, BCR_UARM, BCR_FARM, BCR_HAND, BCR_THIGH, BCR_SHIN, BCR_FOOT, BCR_TOE, BCR_FINGER, BCR_TAIL, BCR_FACE, BCR_ROOT, BCR_N };
static int bck_given(const char *s) {
    static const struct { const char *s; int r; } t[] = { { "root", BCR_ROOT }, { "pelvis", BCR_HIPS }, { "spine", BCR_SPINE }, { "chest", BCR_SPINE }, { "neck", BCR_NECK }, { "head", BCR_HEAD }, { "jaw", BCR_FACE }, { "eye", BCR_FACE }, { "ear", BCR_FACE }, { "tail", BCR_TAIL }, { "girdle", BCR_CLAV }, { "fore_1", BCR_UARM }, { "fore_2", BCR_FARM }, { "fore_3", BCR_HAND }, { "fore_4", BCR_FINGER }, { "fore_5", BCR_FINGER }, { "finger", BCR_FINGER }, { "hind_1", BCR_THIGH }, { "hind_2", BCR_SHIN }, { "hind_3", BCR_FOOT }, { "hind_4", BCR_TOE }, { "hind_5", BCR_TOE } };
    for (size_t i = 0; i < sizeof t / sizeof *t; i++) if (!strcmp(s, t[i].s)) return t[i].r;
    return 0;
}
#define BCK_HAIRW "hair|cabelo|fios|crespo|tranca|dread|beard|barba|brow|sobrancelha|lash|cilio|mane|crina|pelo|fur|feather|pena|franja|coque"
#define BCK_CLOTHW "armor|armour|armadura|roupa|cloth|shirt|camis|calca|pants|suit|jacket|jaqueta|moletom|dress|vestido|skirt|saia|short|boot|bota|shoe|sapato|tenis|chinelo|glove|luva|helmet|capacete|hat|bone|vest|colete|belt|cinto|cape|capa"
#define BCK_ITEMW "sword|shield|weapon|rifle|pistol|gun|knife|bow|arrow|axe|spear|staff|wand|mug|spellbook|espada|escudo|arma|fuzil|pistola|faca|lanca|machado|granada|bolsa|sacola|mochila|backpack|bag|binoculo|radio|celular|botijao|rojao|ferramenta"
/* tipo pelo nome: BK_* ou -1 */
static int bck_kindof(const char *name) {
    char w[12][32], j[400] = ""; const int n = bck_words(bck_last(name), w); for (int k = 0; k < n; k++) strcat(j, w[k]);
    if (bck_is(w, n, "body|corpo|skin|pele|torso|human|humano|base|head|cabeca|face|rosto|arm|arms|leg|legs|braco|perna|hand|hands|mao|foot|feet|pe") && !bck_has(j, BCK_CLOTHW)) return BK_BODY;
    if (bck_is(w, n, BCK_ITEMW)) return BK_ITEM;
    if (bck_has(j, BCK_HAIRW)) return BK_HAIR;
    if (bck_has(j, "eyeball|olho|cornea|iris|teeth|tooth|dente|tongue|lingua|highpoly|lowpoly|gum") || bck_is(w, n, "eye|eyes")) return BK_EYE;
    return bck_has(j, BCK_CLOTHW) ? BK_CLOTH : -1;
}

typedef struct { const JV *js; const uint8_t *bin; size_t nbin; } BckFile;
static const JV *bck_at(const JV *a, int64_t i) { return a && a->t == J_ARR && i >= 0 && (size_t)i < a->n ? &a->v[i] : NULL; }
static int64_t bck_int(const JV *o, const char *k, int64_t def) { const JV *v = jget(o, k); return v && v->t == J_NUM ? v->i : def; }
/* le um acessor inteiro para float; normaliza os inteiros normalizados; NULL = fora do arquivo ou formato nao suportado */
static float *bck_acc(const BckFile *f, int64_t id, int comp, int64_t *count) {
    const JV *a = bck_at(jget(f->js, "accessors"), id); if (!a) return NULL;
    const int64_t n = bck_int(a, "count", 0), ct = bck_int(a, "componentType", 0), off = bck_int(a, "byteOffset", 0);
    const char *ty = jstr(a, "type"); if (!ty || n <= 0 || n > 200000000 || off < 0) return NULL;
    const int nc = !strcmp(ty, "SCALAR") ? 1 : !strcmp(ty, "VEC2") ? 2 : !strcmp(ty, "VEC3") ? 3 : !strcmp(ty, "VEC4") ? 4 : !strcmp(ty, "MAT4") ? 16 : 0;
    const int sz = ct == 5120 || ct == 5121 ? 1 : ct == 5122 || ct == 5123 ? 2 : ct == 5125 || ct == 5126 ? 4 : 0;
    if (nc != comp || !sz) return NULL;
    const JV *nj = jget(a, "normalized"); const int norm = nj && nj->i;
    const JV *bv = bck_at(jget(f->js, "bufferViews"), bck_int(a, "bufferView", -1)); if (!bv) return NULL;
    const int64_t bo = bck_int(bv, "byteOffset", 0), bl = bck_int(bv, "byteLength", 0), st = bck_int(bv, "byteStride", (int64_t)nc * sz);
    if (bo < 0 || bl < 0 || st < 1 || bo + bl > (int64_t)f->nbin || off + (n - 1) * st + nc * sz > bl) return NULL;
    float *o = xalloc((size_t)n * nc, 4);
    for (int64_t i = 0; i < n; i++) for (int c = 0; c < nc; c++) {
        const uint8_t *q = f->bin + bo + off + i * st + c * sz; float v = 0;
        switch (ct) {
            case 5120: { const int8_t x = (int8_t)*q; v = norm ? x / 127.f : x; break; }
            case 5121: v = norm ? *q / 255.f : *q; break;
            case 5122: { int16_t x; memcpy(&x, q, 2); v = norm ? x / 32767.f : x; break; }
            case 5123: { uint16_t x; memcpy(&x, q, 2); v = norm ? x / 65535.f : x; break; }
            case 5125: { uint32_t x; memcpy(&x, q, 4); v = (float)x; break; }
            default: memcpy(&v, q, 4);
        }
        o[i * nc + c] = v;
    }
    *count = n;
    return o;
}
static void bck_nums(const JV *a, double *o, int n) { if (a && a->t == J_ARR && a->n == (size_t)n) for (int i = 0; i < n; i++) o[i] = a->v[i].num; }
static void bck_local(const JV *nd, double *m, double *s) {
    double t[3] = { 0, 0, 0 }, q[4] = { 0, 0, 0, 1 }; s[0] = s[1] = s[2] = 1;
    const JV *mj = jget(nd, "matrix");
    if (mj && mj->n == 16) { bck_nums(mj, m, 16); for (int c = 0; c < 3; c++) s[c] = sqrt(m[c * 4] * m[c * 4] + m[c * 4 + 1] * m[c * 4 + 1] + m[c * 4 + 2] * m[c * 4 + 2]); return; }
    bck_nums(jget(nd, "translation"), t, 3); bck_nums(jget(nd, "rotation"), q, 4); bck_nums(jget(nd, "scale"), s, 3);
    const double x = q[0], y = q[1], z = q[2], w = q[3];
    const double r[9] = { 1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y) };
    for (int c = 0; c < 3; c++) { for (int l = 0; l < 3; l++) m[c * 4 + l] = r[c * 3 + l] * s[c]; m[c * 4 + 3] = 0; m[12 + c] = t[c]; }
    m[15] = 1;
}
typedef struct { uint32_t k[3]; int v; } BckKey;
static int bck_keycmp(const void *a, const void *b) { const int r = memcmp(a, b, 12); return r ? r : ((const BckKey *)a)->v - ((const BckKey *)b)->v; }
static void bck_weld(BckMesh *m) {
    BckKey *k = xalloc((size_t)m->nv + 1, sizeof *k); m->weld = xalloc((size_t)m->nv + 1, sizeof(int));
    for (int i = 0; i < m->nv; i++) { for (int c = 0; c < 3; c++) { const float f = m->p0[i * 3 + c] == 0 ? 0 : m->p0[i * 3 + c]; memcpy(&k[i].k[c], &f, 4); if (k[i].k[c] == 0x80000000u) k[i].k[c] = 0; } k[i].v = i; }
    qsort(k, (size_t)m->nv, sizeof *k, bck_keycmp);
    m->nweld = 0;
    for (int i = 0; i < m->nv; i++) { if (i && memcmp(k[i].k, k[i - 1].k, 12)) m->nweld++; m->weld[k[i].v] = m->nweld; }
    if (m->nv) m->nweld++;
    free(k);
}

/* junta as primitivas de um no num BckMesh; 0 = nada aproveitado. Um objeto que junta corpo, olhos e roupa em materiais diferentes
 * e separado: only = -2 tudo; senao so os materiais desse tipo (-1: corpo e o que nao se reconhece) */
static int bck_matkind(const BckFile *f, const JV *p) { const char *s = jstr(bck_at(jget(f->js, "materials"), bck_int(p, "material", -1)), "name"); const int k = s ? bck_kindof(s) : -1; return k == BK_BODY || k == BK_ITEM ? -1 : k; }
static int bck_mesh(BckScene *S, const BckFile *f, const JV *nj, int node, int only, BckMesh *o) {
    const JV *me = bck_at(jget(f->js, "meshes"), bck_int(nj, "mesh", -1)), *pr = jget(me, "primitives"); if (!pr) return 0;
    memset(o, 0, sizeof *o); o->node = node;
    const char *nm = jstr(nj, "name"); if (!nm) nm = jstr(me, "name");
    snprintf(o->name, sizeof o->name, "%s%s", nm ? nm : "(no name)", only == BK_EYE ? "/eyes" : only == BK_HAIR ? "/hair" : only == BK_CLOTH ? "/clothes" : ""); o->only = only;
    const JV *sk = bck_at(jget(f->js, "skins"), bck_int(nj, "skin", -1)), *sj = jget(sk, "joints");
    const int ns = sj ? (int)sj->n : 0; double *jm = NULL;
    if (ns) {
        int64_t c = 0; float *ib = bck_acc(f, bck_int(sk, "inverseBindMatrices", -1), 16, &c);
        jm = xalloc((size_t)ns * 16, sizeof *jm);
        for (int i = 0; i < ns; i++) {
            const int64_t q = sj->v[i].i; if (q < 0 || q >= S->nn) { free(ib); free(jm); snprintf(S->err, sizeof S->err, "skin joint %d points to node %d, which does not exist", i, (int)q); return 0; }
            S->nd[q].joint = 1;
            double b[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
            if (ib && i < c) for (int x = 0; x < 16; x++) b[x] = ib[i * 16 + x];
            bck_mul(jm + i * 16, S->nd[q].m, b);
            for (int x = 0; x < 16; x++) if (fabs(jm[i * 16 + x] - jm[x]) > 0.02 * (x < 12 ? 1 : fabs(S->nd[q].m[13]) + 0.2)) { S->posed++; break; }
        }
        free(ib);
    }
    o->skinned = ns > 0;
    for (size_t q = 0; q < pr->n; q++) {
        const JV *p = &pr->v[q], *at = jget(p, "attributes"); int64_t nv = 0, nt = 0, c = 0;
        if (only != -2 && bck_matkind(f, p) != only) continue;
        if (bck_int(p, "mode", 4) != 4) { S->skipped++; continue; }
        if (jget(jget(p, "extensions"), "KHR_draco_mesh_compression")) { snprintf(S->err, sizeof S->err, "the mesh %s is compressed with Draco: export again without compression", o->name); free(jm); return 0; }
        float *P = bck_acc(f, bck_int(at, "POSITION", -1), 3, &nv); if (!P) { S->skipped++; continue; }
        float *N = bck_acc(f, bck_int(at, "NORMAL", -1), 3, &c); if (N && c != nv) { free(N); N = NULL; }
        float *I = NULL; const int64_t ii = bck_int(p, "indices", -1);
        if (ii >= 0) { I = bck_acc(f, ii, 1, &nt); if (!I) { free(P); free(N); S->skipped++; continue; } } else nt = nv;
        /* indices de 32 bits passam por float: acima de 2^24 perderiam bits */
        if (nv > 1 << 24) { snprintf(S->err, sizeof S->err, "the mesh %s has more than 16 million vertices", o->name); free(jm); free(P); free(N); free(I); return 0; }
        nt /= 3;
        const JV *mt = bck_at(jget(f->js, "materials"), bck_int(p, "material", -1)), *ds = jget(mt, "doubleSided");
        double col[4] = { .75, .75, .75, 1 }; bck_nums(jget(jget(mt, "pbrMetallicRoughness"), "baseColorFactor"), col, 4);
        const int v0 = o->nv, t0 = o->nt; const size_t V = (size_t)(v0 + nv), T = (size_t)(t0 + nt);
        o->p0 = realloc(o->p0, V * 12); o->p = realloc(o->p, V * 12); o->n = realloc(o->n, V * 12); o->t = realloc(o->t, T * 12 + 4); o->two = realloc(o->two, T + 1); o->col = realloc(o->col, T * 12 + 4);
        o->j = realloc(o->j, V * BCK_K * sizeof(int)); o->w = realloc(o->w, V * BCK_K * 4);
        if (!o->p0 || !o->p || !o->n || !o->t || !o->two || !o->col || !o->j || !o->w) die("body check: out of memory");
        o->nv = (int)V; o->has_n |= N != NULL;
        float *J[2] = { 0 }, *Wt[2] = { 0 };
        if (ns) for (int s = 0; s < 2; s++) {
            char a[16], b[16]; int64_t c1 = 0, c2 = 0; snprintf(a, sizeof a, "JOINTS_%d", s); snprintf(b, sizeof b, "WEIGHTS_%d", s);
            J[s] = bck_acc(f, bck_int(at, a, -1), 4, &c1); Wt[s] = bck_acc(f, bck_int(at, b, -1), 4, &c2);
            if (!J[s] || !Wt[s] || c1 != nv || c2 != nv) { free(J[s]); free(Wt[s]); J[s] = Wt[s] = NULL; }
        }
        const double *nm4 = S->nd[node].m;
        for (int64_t i = 0; i < nv; i++) {
            const size_t v = (size_t)(v0 + i); float *pp = P + i * 3, *np = N ? N + i * 3 : NULL; double M[16] = { 0 }, sum = 0; int *jv = o->j + v * BCK_K; float *wv = o->w + v * BCK_K;
            for (int k = 0; k < BCK_K; k++) { jv[k] = -1; wv[k] = 0; }
            if (!bck_finite(pp[0]) || !bck_finite(pp[1]) || !bck_finite(pp[2])) { o->bad_num++; pp[0] = pp[1] = pp[2] = 0; }
            if (np && (!bck_finite(np[0]) || !bck_finite(np[1]) || !bck_finite(np[2]))) { o->bad_num++; np[0] = np[2] = 0; np[1] = 1; }
            for (int s = 0; s < 2; s++) if (J[s]) for (int k = 0; k < 4; k++) {
                const int x = (int)J[s][i * 4 + k]; const float w = Wt[s][i * 4 + k];
                if (!bck_finite(w) || w <= 0) continue;
                if (x < 0 || x >= ns) { o->bad_joint++; continue; }
                jv[s * 4 + k] = (int)sj->v[x].i; wv[s * 4 + k] = w; sum += w; S->nd[sj->v[x].i].wsum += w;
                for (int e = 0; e < 16; e++) M[e] += w * jm[x * 16 + e];
            }
            if (ns && sum < 1e-6) { o->w_zero++; memcpy(M, jm, sizeof M); sum = 1; }
            else if (!ns) { memcpy(M, nm4, sizeof M); sum = 1; }
            else if (fabs(sum - 1) > 0.01) o->w_sum++;
            for (int k = 0; k < BCK_K; k++) wv[k] = (float)(wv[k] / sum);
            memcpy(o->p0 + v * 3, pp, 12);
            double n[3] = { 0, 0, 0 }, l = 0;
            for (int r = 0; r < 3; r++) {
                o->p[v * 3 + r] = (float)((M[r] * pp[0] + M[4 + r] * pp[1] + M[8 + r] * pp[2] + M[12 + r]) / sum);
                if (np) { n[r] = M[r] * np[0] + M[4 + r] * np[1] + M[8 + r] * np[2]; l += n[r] * n[r]; }
            }
            l = sqrt(l); for (int r = 0; r < 3; r++) o->n[v * 3 + r] = l > 1e-12 ? (float)(n[r] / l) : 0;
        }
        const int flip = !ns && bck_det(nm4) < 0; o->flip |= flip;
        for (int64_t i = 0; i < nt; i++) {
            int a[3]; int ok = 1;
            for (int k = 0; k < 3; k++) { a[k] = I ? (int)I[i * 3 + k] : (int)(i * 3 + k); if (a[k] < 0 || a[k] >= nv) ok = 0; }
            if (!ok) { o->bad_index++; continue; }
            const int t = o->nt++; o->t[t * 3] = v0 + a[0]; o->t[t * 3 + 1] = v0 + a[flip ? 2 : 1]; o->t[t * 3 + 2] = v0 + a[flip ? 1 : 2];
            o->two[t] = ds && ds->i; for (int k = 0; k < 3; k++) o->col[t * 3 + k] = (float)col[k];
        }
        free(P); free(N); free(I); for (int s = 0; s < 2; s++) { free(J[s]); free(Wt[s]); }
    }
    free(jm);
    if (!o->nt) { free(o->p0); free(o->p); free(o->n); free(o->t); free(o->two); free(o->col); free(o->j); free(o->w); return 0; }
    bck_weld(o);
    return 1;
}
static void bck_free(BckScene *S) {
    for (int i = 0; i < S->nm; i++) { BckMesh *o = &S->m[i]; free(o->p0); free(o->p); free(o->n); free(o->t); free(o->two); free(o->col); free(o->j); free(o->w); free(o->weld); }
    free(S->m); free(S->nd); S->m = NULL; S->nd = NULL; S->nm = S->nn = 0;
}
static int bck_load_mem(const uint8_t *b, size_t n, BckScene *S) {
    memset(S, 0, sizeof *S);
    #define BCK_FAIL(...) do { snprintf(S->err, sizeof S->err, __VA_ARGS__); jv_free(&js); return 0; } while (0)
    JV js; memset(&js, 0, sizeof js); uint32_t h[5];
    if (n < 28) BCK_FAIL("the file is too short to be a GLB");
    memcpy(h, b, 20);
    if (h[0] != 0x46546C67u) BCK_FAIL("this is not a GLB (binary glTF) file");
    if (h[1] != 2) BCK_FAIL("GLB version %u: only version 2 is read", h[1]);
    if (h[4] != 0x4E4F534Au || h[3] > n - 20) BCK_FAIL("the GLB is cut or its first block is not JSON");
    BckFile f = { &js, NULL, 0 }; JP jp = { (const char *)b + 20, (const char *)b + 20 + h[3], 0 };
    jp_value(&jp, &js, 0); if (jp.err || js.t != J_OBJ) BCK_FAIL("the JSON inside the GLB is broken");
    const size_t o = 20 + (size_t)h[3];
    if (o + 8 <= n) { uint32_t c[2]; memcpy(c, b + o, 8); if (c[1] == 0x004E4942u) { if (c[0] > n - o - 8) BCK_FAIL("the GLB is cut: %u bytes of data declared, %zu present", c[0], n - o - 8); f.bin = b + o + 8; f.nbin = c[0]; } }
    const JV *nj = jget(&js, "nodes"); const int nn = nj && nj->t == J_ARR ? (int)nj->n : 0;
    if (!nn) BCK_FAIL("the file has no objects");
    const JV *an = jget(&js, "animations"), *sk = jget(&js, "skins"); S->nanim = an ? (int)an->n : 0; S->nskin = sk ? (int)sk->n : 0;
    S->nn = nn; S->nd = xalloc((size_t)nn, sizeof *S->nd); memset(S->nd, 0, (size_t)nn * sizeof *S->nd);
    double *lm = xalloc((size_t)nn * 16, sizeof *lm);
    for (int i = 0; i < nn; i++) { const char *s = jstr(&nj->v[i], "name"); snprintf(S->nd[i].name, sizeof S->nd[i].name, "%s", s ? s : ""); S->nd[i].parent = -1; { const char *ro = jstr(jget(&nj->v[i], "extras"), "role"); S->nd[i].given = ro ? bck_given(ro) : 0; const JV *ag = jget(jget(jget(&nj->v[i], "extras"), "body"), "age"); if (ag && ag->t == J_NUM) S->age = ag->num; } bck_local(&nj->v[i], lm + i * 16, S->nd[i].scale); }
    for (int i = 0; i < nn; i++) { const JV *c = jget(&nj->v[i], "children"); if (c) for (size_t k = 0; k < c->n; k++) { const int64_t q = c->v[k].i; if (q >= 0 && q < nn && q != i) S->nd[q].parent = i; } }
    for (int i = 0; i < nn; i++) {      /* do no para a raiz; limite contra ciclo */
        memcpy(S->nd[i].m, lm + i * 16, 128); int d = 0;
        for (int q = S->nd[i].parent; q >= 0; q = S->nd[q].parent) { bck_mul(S->nd[i].m, lm + q * 16, S->nd[i].m); if (++d > 1000) { free(lm); BCK_FAIL("the objects are parented in a circle (%s)", S->nd[i].name); } }
        S->nd[i].depth = d; memcpy(S->nd[i].pos, S->nd[i].m + 12, 24);
    }
    free(lm);
    S->m = xalloc((size_t)nn * 4, sizeof *S->m);
    for (int i = 0; i < nn; i++) if (jget(&nj->v[i], "mesh")) {
        { char w[12][32]; const int n = bck_words(S->nd[i].name, w); int lod = 0; for (int k = 0; k + 1 < n; k++) lod |= !strcmp(w[k], "lod") && w[k + 1][0] >= '1' && w[k + 1][0] <= '9'; if (lod) { S->lods++; continue; } }      /* versoes simplificadas do mesmo corpo */
        const JV *pr = jget(bck_at(jget(&js, "meshes"), bck_int(&nj->v[i], "mesh", -1)), "primitives"); int has[4] = { 0 }, split = 0;
        if (pr) for (size_t q = 0; q < pr->n; q++) has[bck_matkind(&f, &pr->v[q]) == -1 ? 3 : bck_matkind(&f, &pr->v[q]) == BK_CLOTH ? 0 : bck_matkind(&f, &pr->v[q]) == BK_HAIR ? 1 : 2] = 1;
        split = has[3] && has[0] + has[1] + has[2] > 0; static const int kd[4] = { BK_CLOTH, BK_HAIR, BK_EYE, -1 };
        for (int k = split ? 0 : 3; k < 4; k++) if (!split || has[k]) { if (bck_mesh(S, &f, &nj->v[i], i, split ? kd[k] : -2, &S->m[S->nm])) S->nm++; else if (S->err[0]) { jv_free(&js); return 0; } }
    }
    if (!S->nm) BCK_FAIL("the file has no triangles that can be read");
    for (int i = 0; i < nn; i++) S->njoint += S->nd[i].joint;
    jv_free(&js);
    #undef BCK_FAIL
    return 1;
}
