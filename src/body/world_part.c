/* ---------- body/world_part.c: a cena como lista de pecas no espaco do mundo ----------
 * Cada peca e uma caixa orientada (centro, meias medidas, rotacao) com uma forma dentro: a malha, a colisao e a conferencia saem
 * todas da mesma peca, entao o que se ve, o que se bate e o que se confere nao podem divergir. */
enum { WP_BOX, WP_CYL, WP_BLOB, WP_GABLE, WP_WEDGE, WP_QUARTER, WP_LEAFQUAD, WP_MESH };      /* WP_MESH: vertices proprios (world_shape.c); a caixa e so o limite */
enum { WF_SOLID = 1,      /* colide */
       WF_DECAL = 2,      /* pintura ou chapa fina: nao colide nem entra na conferencia de sobreposicao */
       WF_SOFT = 4,       /* copa de planta: nao colide, mas nao pode atravessar construcao */
       WF_GROUND = 8,     /* piso externo (calcada, lote, beco) */
       WF_FOUND = 16,     /* base que pode entrar no piso externo */
       WF_FLOOR = 32,     /* piso de comodo: o relevo nao pode passar dele */
       WF_STEP = 64,      /* degrau */
       WF_LEAF = 128,     /* folha de porta: vira no proprio, com a origem na dobradica */
       WF_HIDE = 512,     /* vai ser trocada por um modelo do usuario: nao vira malha; o que e solido segue na colisao */
       WF_FOOT = 256 };   /* os quatro cantos da base precisam alcancar o chao */
enum { WQ_PX = 1, WQ_NX = 2, WQ_PY = 4, WQ_NY = 8, WQ_PZ = 16, WQ_NZ = 32, WQ_ALL = 63 };      /* faces da caixa */
typedef struct {
    double c[3], h[3], r[9];      /* r: colunas sao os eixos locais (x, y, z) no mundo */
    double k;                     /* cilindro: raio de cima / raio de baixo; folha de porta: -1 ou 1, lado da dobradica */
    int ent, flags, mesh; uint32_t seed;
    unsigned char shape, mat, mat2, mask2, faces, seg;
} WoPart;
typedef struct { double x, y, z, yaw, c, s; } WoF;                    /* referencial corrente: giro em Y e translacao */
typedef struct { WoF f; double w, h, t; int kind, ent; } WoDoor;      /* centro do vao no piso; +Z local atravessa a parede */
typedef struct { double x0, x1, z0, z1, y, lx0, lx1, lz0, lz1; WoF f; int type, ent; } WoTarget;   /* comodo que precisa ser alcancavel: caixa no mundo, e a exata (l*) no referencial da casa, que pode estar girada */
typedef struct { double x0, x1, z0, z1, y0, y1; int type; } WoSpace;      /* todo comodo, com a escada e o elevador, do piso ao teto */
typedef struct { WoV a, b; int type; } WoOpen;      /* vao no meio da parede: canto de baixo de um lado e canto de cima do outro */
typedef struct { double x0, x1, z0, z1; WoV start; int t0, t1; const char *what; } WoNav;
typedef struct { WoF f; double hx, hz; } WoBand;                       /* faixa livre: nada solido ate 2,10 m */
typedef struct { float p[3], n[3], c[3], w[5]; } WoVtx;                /* w (so no relevo): quanto ha de relva, terra, pedra e areia, e a variacao de brilho */
typedef struct { const char *name; int mat, color, solid; WoVtx *v; int nv; uint32_t *ix; int ni; } WoMesh;      /* malha livre: relevo, rio, estrada, lavoura */
typedef struct { double *v; int nv; uint32_t *ix; int ni; float *uv; } WoShape;      /* v: ponto e normal, 6 por vertice, relativos ao centro da peca; uv: metros sobre a superficie, so com g_wo_uv */
typedef struct { char name[32]; WoV p; } WoNamed;      /* ponto com nome para a historia do jogo: portao, taverna, poco */
typedef struct { WoV p; double cd, range; } WoLight;                    /* lampada: posicao no mundo, candelas, alcance */
typedef struct { int nx, nz; double cell, ox, oz; double *h; } WoTer;
typedef struct { double x, z, w, level, bed, s; } WoRiv;                 /* ponto do rio: largura, nivel da agua, fundo, distancia desde a nascente */
typedef struct {
    WoPart *p; int np; WoDoor *d; int nd; WoTarget *t; int nt; WoSpace *sp; int nsp; WoOpen *op; int nop; WoNav *nav; int nnav; WoBand *b; int nb; WoMesh *m; int nm; WoShape *x; int nx; WoLight *l; int nl; WoNamed *nm2; int nnm;
    WoTer ter; WoRiv *rv; int nrv; int rseg[8][2]; int nr;                /* rseg: trechos [ini, fim) do vetor de pontos: rio principal e afluentes */
    WoF f; int ent, nent; long tris; uint64_t seed; WoV spawn; int buildings, enterable, plants, storeys; const char *bad;      /* bad: o sorteio nao deu cena; tentar outro */
} WoScene;
static WoScene g_sc;
/* 1: toda superficie sai com coordenadas proprias, em metros (u na horizontal, v para baixo; madeira: v no comprimento). Numa casa girada a fiada segue a parede */
static int g_wo_uv;
static void wo_plane(WoV p, WoV n, int swap, float *uv) { const WoV t = fabs(n.y) > 0.999 ? wo_v(1, 0, 0) : wo_norm(wo_cross(wo_v(0, 1, 0), n)), b = wo_cross(n, t); const double u = wo_dot(p, t), v = -wo_dot(p, b); uv[swap] = (float)u; uv[1 - swap] = (float)v; }
/* lugares: cada arvore, carro, poste, movel ou construcao da cena, com o tamanho reservado. O modulo do estudio (studio/world/dress.c)
 * poe neles os modelos realistas do usuario; g_wo_have diz quais tipos ele tem, e a forma gerada desses fica so na colisao. */
enum { WG_TREE, WG_PINE, WG_PALM, WG_SHRUB, WG_ROCK, WG_LAMP, WG_BENCH, WG_BUS, WG_CAR, WG_BIN, WG_HYDRANT, WG_SIGN, WG_HOUSE, WG_SHOP, WG_APT, WG_BARN, WG_TUFT, WG_WHEAT, WG_ITEM, WG_N = WG_ITEM + 32 };      /* WG_ITEM + k: movel k */
typedef struct { int kind, hidden; double x, y, z, yaw, w, h, d; uint32_t seed; } WoSpot;      /* x y z: meio da base; w h d no referencial do lugar, frente em +Z */
static uint64_t g_wo_have; static WoSpot *g_wo_spot; static int g_wo_nspot, g_wo_cspot; static float *g_wo_mix; static int g_wo_nmix;      /* g_wo_mix: WoVtx.w do relevo, 5 por vertice */
static int wo_has(int kind) { return (int)(g_wo_have >> kind & 1); }
/* as pecas desde p0 sao um objeto do tipo kind, centrado no referencial corrente; solid: quantas das primeiras seguem na colisao (-1 = todas) */
static void wo_spot(int kind, int p0, double w, double h, double d, int solid) {
    if (g_wo_nspot == g_wo_cspot) { const int c = g_wo_cspot ? g_wo_cspot * 2 : 256; WoSpot *q = realloc(g_wo_spot, (size_t)c * sizeof *q); if (!q) wo_fail("size: out of memory"); g_wo_spot = q; g_wo_cspot = c; }
    WoSpot *s = &g_wo_spot[g_wo_nspot++]; *s = (WoSpot){kind, wo_has(kind), g_sc.f.x, g_sc.f.y, g_sc.f.z, g_sc.f.yaw, w, h, d, (uint32_t)wo_mix(g_sc.seed + (uint64_t)g_wo_nspot * 7919)};
    if (s->hidden) for (int i = p0; i < g_sc.np; i++) { g_sc.p[i].flags |= WF_HIDE; if (solid >= 0 && i >= p0 + solid) g_sc.p[i].flags &= ~(WF_SOLID | WF_FOOT); }
}

static const WoF g_wo_id = {0, 0, 0, 0, 1, 0};
static WoF wo_frame(WoF f, double x, double y, double z, double yaw) {      /* f composto com um deslocamento e um giro locais */
    WoF o; o.x = f.x + f.c * x + f.s * z; o.y = f.y + y; o.z = f.z - f.s * x + f.c * z;
    o.yaw = f.yaw + yaw; o.c = cos(o.yaw); o.s = sin(o.yaw);
    if (fabs(o.c) < 1e-12) o.c = 0;
    if (fabs(o.s) < 1e-12) o.s = 0;
    return o;
}
static WoF wo_enter(double x, double y, double z, double yaw) { const WoF old = g_sc.f; g_sc.f = wo_frame(old, x, y, z, yaw); return old; }
static void wo_leave(WoF old) { g_sc.f = old; }
static WoV wo_at(WoF f, double x, double y, double z) { return wo_v(f.x + f.c * x + f.s * z, f.y + y, f.z - f.s * x + f.c * z); }
static int wo_entity(void) { return g_sc.ent = ++g_sc.nent; }

static int wo_part_tris(const WoPart *p) {
    int q = 0;
    switch (p->shape) {
        case WP_BOX: for (int i = 0; i < 6; i++) q += p->faces >> i & 1; return q * 2;
        case WP_CYL: return p->seg * (p->k > 0.001 ? 2 : 1) + (p->k > 0.001 && (p->faces & WQ_PY) ? p->seg - 2 : 0) + (p->faces & WQ_NY ? p->seg - 2 : 0);
        case WP_BLOB: return p->seg ? 80 : 20;
        case WP_GABLE: return 8 - (p->faces & WQ_NY ? 0 : 2);
        case WP_WEDGE: return 8 - (p->faces & WQ_NY ? 0 : 2);
        case WP_QUARTER: return p->seg * 3;
        case WP_MESH: return g_sc.x[p->mesh].ni / 3;
        default: return 4;
    }
}
/* peca em coordenadas do referencial corrente, sem giro proprio */
static WoPart *wo_part(int shape, double x, double y, double z, double hx, double hy, double hz, int mat, int flags) {
    WoPart *p = WO_PUSH(g_sc.p, g_sc.np); memset(p, 0, sizeof *p);
    const WoF f = g_sc.f; const WoV c = wo_at(f, x, y, z);
    p->c[0] = c.x; p->c[1] = c.y; p->c[2] = c.z; p->h[0] = hx; p->h[1] = hy; p->h[2] = hz;
    p->r[0] = f.c; p->r[2] = -f.s; p->r[4] = 1; p->r[6] = f.s; p->r[8] = f.c;
    p->shape = (unsigned char)shape; p->mat = p->mat2 = (unsigned char)mat; p->flags = flags; p->ent = g_sc.ent; p->k = 1; p->faces = WQ_ALL; p->seg = 8;
    p->seed = (uint32_t)wo_mix((uint64_t)g_sc.np * 7919 + g_sc.seed);
    return p;
}
static WoPart *wo_b(double x0, double x1, double y0, double y1, double z0, double z1, int mat, int flags) {      /* caixa pelos limites */
    return wo_part(WP_BOX, (x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2, (x1 - x0) / 2, (y1 - y0) / 2, (z1 - z0) / 2, mat, flags);
}
static WoPart *wo_cyl(double x, double z, double y0, double y1, double r, double k, int seg, int mat, int flags) {
    WoPart *p = wo_part(WP_CYL, x, (y0 + y1) / 2, z, r * wo_max(1, k), (y1 - y0) / 2, r * wo_max(1, k), mat, flags);
    p->k = k; p->seg = (unsigned char)seg; return p;
}
/* eixos locais dados em vetores do referencial corrente */
static void wo_axes(WoPart *p, WoV ax, WoV ay, WoV az) {
    const WoF f = g_sc.f; const WoV a[3] = {ax, ay, az};
    for (int i = 0; i < 3; i++) { p->r[i * 3] = f.c * a[i].x + f.s * a[i].z; p->r[i * 3 + 1] = a[i].y; p->r[i * 3 + 2] = -f.s * a[i].x + f.c * a[i].z; }
}
/* barra entre dois pontos do referencial corrente; caixa: eixo local Z no comprimento; cilindro: eixo local Y */
static WoPart *wo_beam(int shape, WoV a, WoV b, double hw, double hh, int mat, int flags) {
    const WoV d = wo_sub(b, a), m = wo_mul(wo_add(a, b), 0.5); const double l = wo_len(d) / 2; const WoV u = wo_norm(d);
    WoV side = fabs(u.y) > 0.99 ? wo_norm(wo_cross(wo_v(0, 0, 1), u)) : wo_norm(wo_cross(wo_v(0, 1, 0), u)); const WoV up = wo_cross(u, side);
    WoPart *p;
    if (shape == WP_CYL) { p = wo_part(shape, m.x, m.y, m.z, hw, l, hw, mat, flags); wo_axes(p, wo_cross(u, side), u, side); p->seg = 6; }
    else { p = wo_part(shape, m.x, m.y, m.z, hw, hh, l, mat, flags); wo_axes(p, side, up, u); }
    return p;
}
static void wo_scene_begin(uint64_t seed) { memset(&g_sc, 0, sizeof g_sc); g_wo_nspot = 0; g_sc.f = g_wo_id; g_sc.seed = seed; }

static WoMesh *wo_mesh(const char *name, int mat, int color, int solid) {
    WoMesh *m = WO_PUSH(g_sc.m, g_sc.nm); memset(m, 0, sizeof *m); m->name = name; m->mat = mat; m->color = color; m->solid = solid; return m;
}
static int wo_vtx(WoMesh *m, WoV p, WoV n, const double *col) {
    WoVtx *v = WO_PUSH(m->v, m->nv);
    v->p[0] = (float)p.x; v->p[1] = (float)p.y; v->p[2] = (float)p.z; v->n[0] = (float)n.x; v->n[1] = (float)n.y; v->n[2] = (float)n.z;
    for (int i = 0; i < 3; i++) v->c[i] = col ? (float)col[i] : 1;
    return m->nv - 1;
}
static void wo_tri(WoMesh *m, int a, int b, int c) { *WO_PUSH(m->ix, m->ni) = (uint32_t)a; *WO_PUSH(m->ix, m->ni) = (uint32_t)b; *WO_PUSH(m->ix, m->ni) = (uint32_t)c; }
static long wo_count_tris(void) {
    long n = 0;
    for (int i = 0; i < g_sc.np; i++) n += g_sc.p[i].flags & WF_HIDE ? 0 : wo_part_tris(&g_sc.p[i]);
    for (int i = 0; i < g_sc.nm; i++) n += g_sc.m[i].ni / 3;
    return n;
}
