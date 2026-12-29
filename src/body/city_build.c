/* ---------- body/city_build.c: construcoes no contorno real ----------
 * Altura: height; senao building:levels; senao a mediana das vizinhas do mesmo tipo que tem altura no mapa; senao a tabela por tipo (docs/studio/city.md).
 * Cada aresta do contorno e uma parede com vaos de verdade; perto do centro do detalhe ela recebe o mesmo acabamento de world_facade.c, chamado
 * parede por parede com uma planta de profundidade zero. Parede encostada na vizinha fica cega ate a altura dela. */
enum { CB_HOUSE, CB_APT, CB_SHOP, CB_OFFICE, CB_INDUSTRY, CB_CHURCH, CB_CIVIC, CB_SHED, CB_CARPORT, CB_N };
static const char *const g_cb_name[CB_N] = {"house", "apartments", "shop", "office", "industrial", "church", "civic", "shed", "canopy"};
static const double g_cb_lh[CB_N] = {2.9, 3.0, 3.3, 3.5, 6.0, 7.5, 3.5, 2.5, 2.8};      /* altura de um andar quando o mapa so diz quantos sao */
enum { CR_FLAT, CR_GABLED, CR_HIPPED, CR_PYRAMID, CR_SKILLION, CR_ROUND, CR_GAMBREL, CR_MANSARD, CR_DOME, CR_SALTBOX, CR_KINDS };
static const char *const g_cr_name[CR_KINDS] = {"flat", "gabled", "hipped", "pyramidal", "skillion", "round", "gambrel", "mansard", "dome", "saltbox"};
enum { CH_TAG, CH_LEVELS, CH_NEAR, CH_RULE, CH_SKY, CH_COUNT };
typedef struct { int edge; double u; } CiDoor;      /* entrada marcada no mapa: aresta e posicao a partir do meio */
typedef struct CiB_ {
    const CiPoly *q; int look, part, bd, kind, levels, hsrc, shape, shaped, fmat, ftint, rmat, rtint, style, nr, front, street, tight, ndoor; double old, now, lh, floor, wall, minh, rise, fcol[3], rcol[3], rect[8][4], cx, cz, foot; CiBox box; CiDoor door[6]; const char *name, *num; uint64_t seed;
} CiB;
static struct { CiB *b; int n, by[CH_COUNT], flat, detailed, inside, askinside; int close; double tile; } g_cb;

static double ci_srgb(double v) { return v <= 0.04045 ? v / 12.92 : pow((v + 0.055) / 1.055, 2.4); }
static int ci_color(const char *s, double c[3]) {      /* #rrggbb, #rgb ou nome -> cor linear */
    static const struct { const char *n; uint32_t c; } N[] = {{"white", 0xf4f4f0}, {"black", 0x202020}, {"gray", 0x8c8c8c}, {"grey", 0x8c8c8c}, {"lightgray", 0xcfcfcf}, {"lightgrey", 0xcfcfcf}, {"darkgray", 0x5c5c5c}, {"silver", 0xc0c0c0}, {"red", 0xa8352b}, {"darkred", 0x7a241c}, {"maroon", 0x6e2a22}, {"brown", 0x7b5136}, {"yellow", 0xe3c65b}, {"lightyellow", 0xf3eab4}, {"cream", 0xf1e6c8}, {"beige", 0xe6d9b8}, {"orange", 0xd58a45}, {"pink", 0xe3aeb0}, {"salmon", 0xdd9079}, {"green", 0x5d8a5a}, {"lightgreen", 0xa9cda0}, {"darkgreen", 0x2f5a37}, {"blue", 0x4a78a8}, {"lightblue", 0xa9c8dd}, {"darkblue", 0x2b4468}, {"purple", 0x7d5b8c}, {"tan", 0xcdb48c}, {"terracotta", 0xb5603f}};
    if (!s) return 0;
    uint32_t v = 0; if (*s == '#') { char *e; v = (uint32_t)strtoul(s + 1, &e, 16); const long l = e - s - 1; if (l == 3) v = (v >> 8 & 15) * 0x110000 + (v >> 4 & 15) * 0x1100 + (v & 15) * 0x11; else if (l != 6) return 0; }
    else { size_t i = 0; while (i < sizeof N / sizeof *N && strcasecmp(N[i].n, s)) i++; if (i == sizeof N / sizeof *N) return 0; v = N[i].c; }
    for (int i = 0; i < 3; i++) c[i] = wo_min(0.9, ci_srgb((v >> (16 - 8 * i) & 255) / 255.0) * 1.05);
    return 1;
}
static void ci_look(struct CiB_ *b, WoRng *r); static void ci_look_color(struct CiB_ *b, WoRng *r);
static int ci_kind(const CiPoly *q) {
    const int t0 = q->t0, nt = q->nt;
#define IS(k, v) ci_is(t0, nt, k, v)
    if (IS("building", "house|detached|semidetached_house|terrace|bungalow|farm|cabin|residential") && !(IS("building", "residential") && (q->area > 260 || ci_len(ci_tag(t0, nt, "building:levels"), 1) > 3))) return CB_HOUSE;
    if (IS("building", "apartments|dormitory|hotel|residential") || IS("tourism", "hotel|hostel")) return CB_APT;
    if (IS("building", "church|chapel|cathedral|mosque|temple|synagogue|shrine|religious") || IS("amenity", "place_of_worship")) return CB_CHURCH;
    if (IS("building", "industrial|warehouse|hangar|factory|manufacture|barn|stable|farm_auxiliary|cowshed|sports_hall|storage_tank") || IS("man_made", "works")) return CB_INDUSTRY;
    if (IS("building", "roof|carport|canopy|grandstand") || IS("amenity", "fuel")) return CB_CARPORT;
    if (IS("building", "garage|garages|shed|hut|greenhouse|service|kiosk|toilets|transformer_tower|container") || IS("power", "substation")) return CB_SHED;
    if (IS("building", "retail|commercial|supermarket|shop|store") || IS("shop", "*") || IS("amenity", "restaurant|cafe|bar|pub|fast_food|bank|pharmacy|marketplace")) return CB_SHOP;
    if (IS("building", "office|government") || IS("office", "*")) return CB_OFFICE;
    if (IS("building", "school|university|college|hospital|public|civic|kindergarten|train_station|transportation|museum|library|fire_station") || IS("amenity", "school|hospital|university|college|library|townhall|police|kindergarten|clinic|theatre|courthouse|community_centre")) return CB_CIVIC;
#undef IS
    if (q->area < 30) return CB_SHED;
    int zone = 0; for (int i = 0; i < g_cn.nld; i++) { const CiLand *l = &g_cn.ld[i]; if (l->built && ci_in(&l->q, (q->x0 + q->x1) / 2, (q->z0 + q->z1) / 2)) { zone = ci_is(l->q.t0, l->q.nt, "landuse", "industrial|garages") ? 1 : ci_is(l->q.t0, l->q.nt, "landuse", "commercial|retail") ? 2 : 3; break; } }
    if (zone == 1 || q->area > 2600) return CB_INDUSTRY;
    if (zone == 2) return CB_SHOP;
    return ci_len(ci_tag(t0, nt, "building:levels"), 1) > 3 || ci_len(ci_tag(t0, nt, "height"), 0) > 11 ? CB_APT : q->area < 260 ? CB_HOUSE : q->area < 700 ? CB_APT : CB_SHOP;
}
/* entradas do mapa e a aresta da frente: a que olha para a rua mais perto (a do endereco, se houver) */
static void ci_face(CiB *b) {
    const CiPoly *q = b->q; const int n = q->rs[1]; const char *ad = ci_tag(q->t0, q->nt, "addr:street"); double best = 1e18, far = -1; int lon = 0; b->front = -1; b->street = -1;
    if (!q->rel) { const int w = ci_hash_get(g_cm.wh, g_cm.nwh, q->id, 1); if (w >= 0) for (int k = 0; k < g_cm.wy[w].nr - 1 && b->ndoor < 6; k++) {
        const CiNode *d = &g_cm.nd[g_cm.ref[g_cm.wy[w].r0 + k]]; if (!ci_is(d->t0, d->nt, "entrance", "*") && !ci_is(d->t0, d->nt, "door", "*")) continue;
        double x, z, bd = 1; ci_to_m(d->lat, d->lon, &x, &z); CiDoor o = {-1, 0}; for (int i = 0; i < n; i++) { const CiPt a = q->p[i], c = q->p[(i + 1) % n]; double t; const double e = sqrt(ci_seg2(x, z, a, c, &t)), L = hypot(c.x - a.x, c.z - a.z); if (e < bd - 1e-6 && L > 1.7) { bd = e; o = (CiDoor){i, (0.5 - t) * L}; } }
        if (o.edge >= 0) { const int main_ = ci_is(d->t0, d->nt, "entrance", "main"); if (main_ && b->ndoor) { b->door[b->ndoor++] = b->door[0]; b->door[0] = o; } else b->door[b->ndoor++] = o; } } }
    for (int i = 0; i < n; i++) {
        const CiPt a = q->p[i], c = q->p[(i + 1) % n]; const double L = hypot(c.x - a.x, c.z - a.z), mx = (a.x + c.x) / 2, mz = (a.z + c.z) / 2, nx = (c.z - a.z) / L, nz = -(c.x - a.x) / L; if (L > far) { far = L; lon = i; }
        if (L < 1.7 && !(b->ndoor && b->door[0].edge == i)) continue;
        int other; const double fr = ci_edge(mx + nx * 0.7, mz + nz * 0.7, &other); if (fr < 0) continue;      /* encostada em outra */
        CI_NEAR(&g_cn.sb, mx, mz, k) {
            const CiSg *s = &g_cn.sg[k]; const CiSt *st = &g_cn.st[s->st]; double t; const double d = sqrt(ci_seg2(mx, mz, (CiPt){s->x0, s->z0}, (CiPt){s->x1, s->z1}, &t)), px = wo_lerp(s->x0, s->x1, t) - mx, pz = wo_lerp(s->z0, s->z1, t) - mz, face = (px * nx + pz * nz) / wo_max(d, 1e-6); if (face < 0.35 || st->cls == CS_RAIL || st->cls == CS_MOTOR) continue;
            const double sc = d - s->hw + (ad && !(st->name && !strcmp(st->name, ad)) ? 9 : 0) + (g_cs[st->cls].path ? 7 : st->cls == CS_SERVICE ? 3 : 0) + (1 - face) * 6 - wo_min(L, 9) * 0.35 - (b->ndoor && b->door[0].edge == i ? 30 : 0); if (sc < best) { best = sc; b->front = i; b->street = s->st; }
        }
    }
    if (b->front < 0) b->front = b->ndoor ? b->door[0].edge : lon;
}
static int ci_shape_of(const char *s) {
    static const struct { const char *n; int k; } N[] = {{"flat", CR_FLAT}, {"gabled", CR_GABLED}, {"hipped", CR_HIPPED}, {"half-hipped", CR_HIPPED}, {"side_hipped", CR_HIPPED}, {"cross_gabled", CR_GABLED}, {"side_gabled", CR_GABLED}, {"pyramidal", CR_PYRAMID}, {"cone", CR_PYRAMID}, {"skillion", CR_SKILLION}, {"lean_to", CR_SKILLION}, {"round", CR_ROUND}, {"barrel", CR_ROUND}, {"gambrel", CR_GAMBREL}, {"mansard", CR_MANSARD}, {"dome", CR_DOME}, {"onion", CR_DOME}, {"saltbox", CR_SALTBOX}};
    for (size_t i = 0; s && i < sizeof N / sizeof *N; i++) if (!strcmp(N[i].n, s)) return N[i].k;
    return -1;
}
static void ci_plan_b(CiB *b) {      /* medidas, forma do telhado e materiais */
    const CiPoly *q = b->q; const int t0 = q->t0, nt = q->nt; WoRng r = wo_rng(b->seed, 31);
#define T(k) ci_tag(t0, nt, k)
    b->box = ci_mbr(q->p, q->rs[1]); b->nr = q->nr == 1 ? ci_rects(q->p, q->rs[1], &b->box, b->rect, 8) : 0;
    b->cx = b->box.x; b->cz = b->box.z; b->lh = g_cb_lh[b->kind]; ci_look(b, &r); b->name = T("name"); b->num = T("addr:housenumber");
    if (b->kind == CB_SHED || b->kind == CB_CARPORT) b->foot = 0.02; else b->foot = 0.15;
    /* telhado: a forma do mapa; senao a do tipo */
    b->shape = ci_shape_of(T("roof:shape")); b->shaped = b->shape >= 0; const double hu = b->box.hu, hv = b->box.hv, sq = q->area / (4 * hu * hv);
    if (b->shape < 0) { const double k = b->look == 1 ? 0.6 * wo_u(&r) : wo_chance(&r, wo_max(b->look == 3 ? wo_max(0.7, g_region->flat) : g_region->flat, b->now)) ? 0.9 : 0.8 * wo_u(&r); b->shape = b->look == 1 && b->nr ? (k < 0.42 ? CR_GABLED : CR_HIPPED) : !b->nr && q->nr == 1 && q->area > 24 && hv < 9 && b->levels <= 6 && (b->look == 1 || (b->kind == CB_HOUSE && k < 0.82)) ? CR_GABLED : b->nr && (b->kind == CB_HOUSE || (b->look != 3 && (b->kind == CB_SHOP || b->kind == CB_APT))) && b->levels <= 6 && hv < 11 ? (k < 0.5 ? CR_GABLED : k < 0.82 ? CR_HIPPED : CR_FLAT) : b->nr == 1 && b->kind == CB_INDUSTRY ? CR_GABLED : b->nr && b->kind == CB_CHURCH ? CR_GABLED : b->kind == CB_SHED && b->nr == 1 && k < 0.6 ? CR_SKILLION : CR_FLAT; if (b->part) b->shape = CR_FLAT; }
    if (b->shape == CR_DOME && q->nr > 1) b->shape = CR_FLAT;
    if (b->shape == CR_HIPPED && !b->nr) b->shape = CR_GABLED;      /* contorno torto: duas aguas recortadas nele */
    if ((b->shape == CR_ROUND || b->shape == CR_GAMBREL || b->shape == CR_MANSARD || b->shape == CR_SALTBOX) && !b->nr) b->shape = sq > 0.5 ? CR_GABLED : CR_FLAT;
    const double half = b->nr == 1 || !b->nr ? hv : wo_min(hv, 6), pitch = b->kind == CB_INDUSTRY ? 0.16 : b->kind == CB_CHURCH ? 0.8 : 0.36, ang = ci_len(T("roof:angle"), 0), rh = ci_len(T("roof:height"), 0), rl = ci_len(T("roof:levels"), 0);
    b->rise = b->shape == CR_FLAT ? 0 : rh > 0 ? rh : ang > 1 && ang < 80 ? half * tan(ang * CI_RAD) : rl > 0 ? rl * 2.7 : b->shape == CR_DOME ? wo_min(hu, hv) * 0.9 : b->shape == CR_ROUND ? half * 0.5 : b->shape == CR_GAMBREL ? half * 0.8 : b->shape == CR_MANSARD ? 2.8 : b->shape == CR_SKILLION ? 2 * half * 0.14 : b->shape == CR_PYRAMID && b->kind == CB_CHURCH ? half * 2.4 : half * pitch;
    const double H = ci_len(T("height"), ci_len(T("building:height"), 0)); b->minh = ci_len(T("min_height"), ci_len(T("building:min_level"), 0) * b->lh); if (!(b->minh > 0)) b->minh = 0;
    if (H > 1.5 && H < 1000) { b->wall = wo_max(1.8, H - (b->shape == CR_FLAT ? 0 : b->rise)); if (b->shape != CR_FLAT && H - b->rise < 1.8) b->rise = wo_max(0.3, H - 1.8); if (!T("building:levels") || b->levels < 1) b->levels = (int)wo_max(1, floor(b->wall / b->lh + 0.35)); b->lh = b->wall / b->levels; }
    else b->wall = b->levels * b->lh + (b->kind == CB_SHOP ? 0.5 : 0);
    if (b->wall < b->minh + 0.5) b->wall = b->minh + wo_max(0.5, b->lh);
    if (b->lh < 2.35) { b->levels = (int)wo_max(1, b->wall / 2.8); b->lh = b->wall / b->levels; }
    /* paredes e telhas: cor e material do mapa; senao uma paleta */
    static const uint32_t pal[] = {0xefece2, 0xe8dcc0, 0xf2efe8, 0xdcc9a0, 0xd9b98a, 0xcfd8d2, 0xc4d3dd, 0xe2c2a8, 0xd8a78c, 0xb9c7ae, 0xe6e2da, 0xc9c5bd, 0xd9d2b4, 0xbfa58c}; char hx[10]; const char *m = T("building:material");
    const char *col = T("building:colour"); if (!col) col = T("building:color");
    b->fmat = WM_WHITE; b->ftint = 1; snprintf(hx, sizeof hx, "#%06x", pal[wo_i(&r, 0, (int)(sizeof pal / sizeof *pal) - 1)]); if (!ci_color(col, b->fcol)) { ci_color(hx, b->fcol); if (!m) ci_look_color(b, &r); if (!m && b->look == 2 && wo_chance(&r, g_region->brick)) { b->fmat = WM_BRICK; b->ftint = 0; } if (m && !strcmp(m, "brick")) { b->fmat = WM_BRICK; b->ftint = 0; } else if (m && (!strcmp(m, "concrete") || !strcmp(m, "stone") || !strcmp(m, "cement_block"))) { b->fmat = WM_CONCRETE; b->ftint = 0; } else if (m && !strcmp(m, "wood")) { b->fmat = WM_WOOD; b->ftint = 0; } else if (m && !strncmp(m, "metal", 5)) { b->fmat = WM_ZINC; b->ftint = 0; } else if (!m && b->kind == CB_INDUSTRY && wo_chance(&r, 0.5)) { b->fmat = WM_ZINC; b->ftint = 0; } else if (!m && !b->look && b->kind == CB_HOUSE && wo_chance(&r, 0.1)) { b->fmat = WM_BRICK; b->ftint = 0; } }
    m = T("roof:material"); col = T("roof:colour"); if (!col) col = T("roof:color");
    b->rmat = b->shape == CR_FLAT ? WM_CONCRETE : b->kind == CB_INDUSTRY || b->kind == CB_SHED || b->kind == CB_CARPORT || b->shape == CR_ROUND ? WM_ZINC : WM_ROOFTILE; if (m) b->rmat = !strcmp(m, "roof_tiles") || !strcmp(m, "tile") || !strcmp(m, "slate") ? WM_ROOFTILE : !strncmp(m, "metal", 5) || !strcmp(m, "zinc") || !strcmp(m, "copper") || !strcmp(m, "eternit") ? WM_ZINC : !strcmp(m, "concrete") || !strcmp(m, "tar_paper") || !strcmp(m, "gravel") ? WM_CONCRETE : !strcmp(m, "grass") ? WM_GRASS : b->rmat;
    if (ci_color(col, b->rcol) && !(b->rmat == WM_ROOFTILE && b->rcol[0] > 1.8 * b->rcol[2])) { b->rmat = WM_WHITE; b->rtint = 1; }      /* telha avermelhada fica com a textura de telha */
    if (b->look == 2 && !m && !col && b->shape != CR_FLAT && wo_chance(&r, g_region->zinc)) b->rmat = WM_ZINC;
    if (b->rmat == WM_ROOFTILE && !b->rtint) for (int i = 0; i < 3; i++) b->rcol[i] = g_region->clay[i];
    b->style = b->fmat == WM_BRICK ? WY_BRICK : b->kind == CB_HOUSE ? (b->shape == CR_FLAT ? WY_MODERN : wo_chance(&r, b->now > 0.4 ? 0.3 : 0.7) ? WY_CLASSIC : WY_MODERN) : b->kind == CB_APT || b->kind == CB_OFFICE ? WY_MODERN : b->kind == CB_CHURCH || b->kind == CB_CIVIC ? WY_CLASSIC : WY_MODERN;
    if (b->look == 1) b->style = WY_CLASSIC;
#undef T
}
static double ci_neighbor(int i, const double *lv, double R) {      /* mediana dos andares das vizinhas do mesmo tipo que tem altura no mapa; 0 se ha menos de 3 */
    const CiB *b = &g_cb.b[i]; double v[64]; int n = 0; for (int k = 0; k < g_cb.n && n < 64; k++) { const CiB *o = &g_cb.b[k]; if (k != i && o->kind == b->kind && lv[k] > 0 && o->q->id >= 0 && hypot((o->q->x0 + o->q->x1 - b->q->x0 - b->q->x1) / 2, (o->q->z0 + o->q->z1 - b->q->z0 - b->q->z1) / 2) < R) v[n++] = lv[k]; }
    if (n < 3) return 0;
    qsort(v, (size_t)n, sizeof *v, ci_dcmp); return v[n / 2];
}
static void ci_names(void);
static void ci_plan_all(void) {
    memset(&g_cb, 0, sizeof g_cb); g_cb.b = wo_alloc((size_t)(g_cn.nbd + g_cn.npt + 1) * sizeof *g_cb.b);
    for (int i = 0; i < g_cn.nbd; i++) {      /* construcao descrita por partes: valem as partes, nao o contorno */
        int parts = 0; for (int k = 0; k < g_cn.npt; k++) { const CiPoly *p = &g_cn.pt[k]; double cx = 0, cz = 0; for (int j = 0; j < 3; j++) { cx += p->p[j].x / 3; cz += p->p[j].z / 3; } parts += ci_in(&g_cn.bd[i], cx, cz); }
        if (!parts) { CiB *b = &g_cb.b[g_cb.n++]; b->q = &g_cn.bd[i]; b->bd = i; }
        else for (int k = 0; k < g_cn.npt; k++) { const CiPoly *p = &g_cn.pt[k]; double cx = 0, cz = 0; for (int j = 0; j < 3; j++) { cx += p->p[j].x / 3; cz += p->p[j].z / 3; } if (!ci_in(&g_cn.bd[i], cx, cz) || g_cb.n >= g_cn.nbd + g_cn.npt) continue; CiB *b = &g_cb.b[g_cb.n++]; b->q = p; b->part = 1; b->bd = i; }
    }
    double *lv = wo_alloc((size_t)(g_cb.n + 1) * sizeof *lv);
    for (int i = 0; i < g_cb.n; i++) { CiB *b = &g_cb.b[i]; b->kind = ci_kind(b->part ? &g_cn.bd[b->bd] : b->q); b->seed = wo_mix(g_cn.seed ^ wo_mix((uint64_t)b->q->id)); const double L = ci_len(ci_tag(b->q->t0, b->q->nt, "building:levels"), 0), H = ci_len(ci_tag(b->q->t0, b->q->nt, "height"), 0); if (L >= 1) lv[i] = floor(L + 0.5); else if (H > 1.5) lv[i] = wo_max(1, floor(H / g_cb_lh[b->kind] + 0.35)); b->hsrc = ci_tag(b->q->t0, b->q->nt, "katana:sky") ? CH_SKY : b->q->id < 0 ? CH_RULE : H > 1.5 ? CH_TAG : L >= 1 ? CH_LEVELS : CH_RULE; }
    for (int i = 0; i < g_cb.n; i++) {
        CiB *b = &g_cb.b[i]; WoRng r = wo_rng(b->seed, 30); b->levels = (int)wo_clamp(lv[i], 0, 150);
        if (!b->levels) { const double m = b->part ? 0 : ci_neighbor(i, lv, 130); if (m > 0) { b->levels = (int)m; b->hsrc = CH_NEAR; } else b->levels = g_region->levels > 1.9 && (b->kind == CB_HOUSE || b->kind == CB_APT || b->kind == CB_SHOP) && b->q->area > 28 ? (int)wo_clamp(floor(g_region->levels + wo_r(&r, -0.9, 1.1)), 1, 7) : b->kind == CB_HOUSE ? (wo_chance(&r, b->q->area > 110 ? 0.5 : 0.3) ? 2 : 1) : b->kind == CB_APT ? (int)wo_clamp(3 + (b->q->area - 250) / 150 + wo_i(&r, 0, 1), 3, 7) : b->kind == CB_OFFICE ? (int)wo_clamp(3 + b->q->area / 350, 3, 8) : b->kind == CB_SHOP ? wo_i(&r, 1, 2) : b->kind == CB_CIVIC ? 2 : 1; }
        g_cb.by[b->hsrc]++; ci_plan_b(b); if (!b->part) ci_face(b); else { b->front = -1; b->street = -1; }
        /* piso: um degrau acima do chao em frente a porta, e nunca abaixo do terreno do contorno */
        double fl = g_ci_base[b->bd]; if (b->front >= 0) { const CiPt a = b->q->p[b->front], c = b->q->p[(b->front + 1) % b->q->rs[1]]; const double L = hypot(c.x - a.x, c.z - a.z), nx = (c.z - a.z) / L, nz = -(c.x - a.x) / L, x = (a.x + c.x) / 2 + nx * 0.9, z = (a.z + c.z) / 2 + nz * 0.9; b->tight = ci_inbox(x, z, 0) && ci_f(g_cgr.fs, x, z) < 0.9; if (b->tight && !(b->kind == CB_SHED || b->kind == CB_CARPORT)) b->foot = 0.05; if (ci_inbox(x, z, 0)) fl = wo_max(fl, wo_min(ci_top(x, z), fl + 1.6)); }
        if (b->part) { fl = g_ci_base[b->bd] + WS(WS_CURB); }
        b->floor = fl + b->foot; if (b->minh > 0.1 || b->kind == CB_CARPORT) continue;
        /* rua inclinada em frente: o piso sobe ate 0,7 m para ficar acima do terreno; o que ainda passar dele e escavado por dentro */
        const CiPoly *q = b->q; const WoTer *T = &g_cgr.ter; double hi = -1e9; for (int k = 0; k < 144; k++) { const double x = wo_lerp(q->x0, q->x1, (k % 12 + 0.5) / 12), z = wo_lerp(q->z0, q->z1, (k / 12 + 0.5) / 12); if (ci_inbox(x, z, 0) && ci_in(q, x, z)) hi = wo_max(hi, wo_h(x, z)); }
        if (hi + 0.03 > b->floor) b->floor = wo_min(hi + 0.03, b->floor + 0.7);
        for (int j = (int)wo_max(0, (q->z0 - T->oz) / T->cell); j < T->nz && T->oz + j * T->cell < q->z1; j++) for (int a = (int)wo_max(0, (q->x0 - T->ox) / T->cell); a < T->nx && T->ox + a * T->cell < q->x1; a++) { const double x = T->ox + a * T->cell, z = T->oz + j * T->cell; double *h = &T->h[(size_t)j * T->nx + a]; if (*h > b->floor - 0.1 && ci_in(q, x, z) && ci_f(g_cgr.fr, x, z) > T->cell * 1.5) *h = b->floor - 0.1; }
    }
    wo_free(lv); ci_names();
}

/* ---- parede ---- */
enum { CO_GARAGE = 20, CO_VENT };
typedef struct { int type; double u, w, lo, hi; } CiOp;      /* lo hi: a partir do piso da construcao */
typedef struct { WoF f; double L; int mw, tint; const double *col; double x, z; } CiWl;
#define WPT(u, y, d) wo_at(W->f, u, y, d)
static void ci_wq(const CiWl *W, int m, double u0, double u1, double y0, double y1, double d, const double *col) { if (u1 - u0 > 1e-4 && y1 - y0 > 1e-4) ci_quad(m, WPT(u0, y0, d), WPT(u1, y0, d), WPT(u1, y1, d), WPT(u0, y1, d), col); }
static int ci_op_cmp(const void *a, const void *b) { const CiOp *p = a, *q = b; return p->u != q->u ? (p->u < q->u ? -1 : 1) : (p->lo > q->lo) - (p->lo < q->lo); }
/* parede cheia menos os vaos: colunas entre as bordas dos vaos, juntando as que nao tem vao */
static void ci_wall_mesh(const CiWl *W, double y0, double y1, const CiOp *op, int n) {
    double *u = wo_alloc((size_t)(2 * n + 2) * sizeof *u); int nu = 0; u[nu++] = -W->L / 2; u[nu++] = W->L / 2; for (int i = 0; i < n; i++) { u[nu++] = op[i].u - op[i].w / 2; u[nu++] = op[i].u + op[i].w / 2; } qsort(u, (size_t)nu, sizeof *u, ci_dcmp);
    double from = u[0]; const double *c = W->tint ? W->col : NULL;
    for (int i = 0; i + 1 < nu; i++) {
        const double a = u[i], b = u[i + 1], mid = (a + b) / 2; if (b - a < 1e-4) continue;
        double y = y0; int any = 0; for (int k = 0; k < n; k++) any |= fabs(op[k].u - mid) < op[k].w / 2;
        if (!any) continue;
        ci_wq(W, W->mw, from, a, y0, y1, 0, c); from = b;
        for (;;) { int nx = -1; for (int k = 0; k < n; k++) if (fabs(op[k].u - mid) < op[k].w / 2 && op[k].hi > y + 1e-6 && (nx < 0 || op[k].lo < op[nx].lo)) nx = k; if (nx < 0) break; ci_wq(W, W->mw, a, b, y, op[nx].lo, 0, c); y = op[nx].hi; }
        ci_wq(W, W->mw, a, b, y, y1, 0, c);
    }
    ci_wq(W, W->mw, from, u[nu - 1], y0, y1, 0, c); wo_free(u);
}
static void ci_opening(const CiWl *W, const CiOp *o, int lod, const CiB *b, WoRng *r) {
    const double a = o->u - o->w / 2, e = o->u + o->w / 2, D = o->type == WO_ENTRY || o->type == CO_GARAGE ? 0.12 : 0.15, fr = 0.05; const double *c = W->tint ? W->col : NULL; const int win = o->type == WO_WIN || o->type == WO_SHOPWIN; static const double dark[3] = {0.35, 0.36, 0.38}, lin[4][3] = {{0.85, 0.83, 0.78}, {0.7, 0.6, 0.45}, {0.45, 0.5, 0.55}, {0.12, 0.12, 0.13}};
    if (!lod) { const int m = ci_mesh("panes", win ? WM_GLASS : o->type == CO_GARAGE ? WM_ZINC : WM_DARKWOOD, 0, 0, W->x, W->z); if (win) ci_wq(W, ci_mesh("panes", WM_METAL, 0, 0, W->x, W->z), a, e, o->lo, o->hi, 0.01, NULL); ci_wq(W, m, a, e, o->lo, o->hi, 0.02, NULL); return; }
    const double E = D + (win ? 0.13 : 0);      /* a ombreira vai ate o fundo escuro */
    ci_quad(W->mw, WPT(a, o->lo, 0), WPT(a, o->lo, -E), WPT(a, o->hi, -E), WPT(a, o->hi, 0), c); ci_quad(W->mw, WPT(e, o->lo, -E), WPT(e, o->lo, 0), WPT(e, o->hi, 0), WPT(e, o->hi, -E), c);
    ci_quad(W->mw, WPT(a, o->hi, 0), WPT(a, o->hi, -E), WPT(e, o->hi, -E), WPT(e, o->hi, 0), c); ci_quad(win ? ci_mesh("sills", WM_CURB, 0, 0, W->x, W->z) : W->mw, WPT(a, o->lo, -E), WPT(a, o->lo, 0), WPT(e, o->lo, 0), WPT(e, o->lo, -E), win ? NULL : c);
    const int fm = win ? (b->style == WY_CLASSIC ? WM_WHITE : WM_METAL) : WM_WHITE, mf = ci_mesh("frames", fm, 0, 0, W->x, W->z);
    ci_wq(W, mf, a, a + fr, o->lo, o->hi, -D + 0.03, NULL); ci_wq(W, mf, e - fr, e, o->lo, o->hi, -D + 0.03, NULL); ci_wq(W, mf, a + fr, e - fr, o->hi - fr, o->hi, -D + 0.03, NULL); if (win) ci_wq(W, mf, a + fr, e - fr, o->lo, o->lo + fr, -D + 0.03, NULL);
    if (win) {
        const int nv = (int)wo_max(o->w > 0.8, floor(o->w / 1.15)); for (int i = 1; i <= nv; i++) { const double m = a + o->w * i / (nv + 1); ci_wq(W, mf, m - 0.022, m + 0.022, o->lo + fr, o->hi - fr, -D + 0.025, NULL); }
        ci_wq(W, ci_mesh("panes", WM_GLASS, 0, 0, W->x, W->z), a + fr, e - fr, o->lo + fr, o->hi - fr, -D + 0.015, NULL);
        const int back = ci_mesh("inside", WM_WHITE, 1, 0, W->x, W->z); ci_wq(W, back, a, e, o->lo, o->hi, -D - 0.12, dark);      /* escuro do comodo e cortina: por fora nao se ve que e uma casca */
        if (o->type == WO_WIN) { const int k = wo_i(r, 0, 5); if (k < 4) { const double *q = lin[k], g = o->w * wo_r(r, 0.16, 0.34); ci_wq(W, back, a, a + g, o->lo, o->hi, -D - 0.05, q); ci_wq(W, back, e - g, e, o->lo, o->hi, -D - 0.05, q); } else if (k == 4) ci_wq(W, back, a, e, wo_lerp(o->lo, o->hi, wo_r(r, 0.3, 0.8)), o->hi, -D - 0.05, lin[0]); }
    } else {
        const int md = ci_mesh("doors", o->type == CO_GARAGE ? (b->seed & 1 ? WM_WHITE : WM_ZINC) : b->style == WY_CLASSIC ? WM_BARN : WM_DARKWOOD, 0, 1, W->x, W->z); ci_wq(W, md, a, e, o->lo, o->hi, -D + 0.02, NULL);
        if (lod > 1) { const WoF was = g_sc.f; g_sc.f = W->f; if (o->type == CO_GARAGE) for (double y = o->lo + 0.1; y < o->hi - 0.15; y += 0.24) wo_b(a + fr, e - fr, y, y + 0.2, -D + 0.02, -D + 0.035, g_sc.m[md].mat, WF_DECAL); else { for (int k = 0; k < 2; k++) wo_b(a + 0.16, e - 0.16, o->lo + (k ? 1.05 : 0.2), k ? o->hi - 0.25 : o->lo + 0.9, -D + 0.02, -D + 0.035, g_sc.m[md].mat, WF_DECAL); wo_b(e - 0.16, e - 0.12, o->lo + 0.92, o->lo + 1.08, -D + 0.02, -D + 0.07, WM_METAL, WF_DECAL); } g_sc.f = was; }
    }
}
/* vaos de uma parede: a grade de janelas do tipo, a porta e a vitrine na frente. blind: abaixo desta altura ha vizinha encostada */
static int ci_layout(const CiB *b, WoF f0, int edge, double L, double blind, CiOp *op, int cap) {
    int n = 0; WoRng r = wo_rng(b->seed, 40 + (uint64_t)(edge + 1)); const int front = edge == b->front && !b->part; const double base = b->minh, H = b->lh, top = b->wall;
    if (b->kind == CB_CARPORT) return 0;
    double dw = 0, du = 0, gu = 0, gw = 0; int shopf = 0;
#define PUT(t, uu, ww, l, h) do { if (n < cap) op[n++] = (CiOp){t, uu, ww, l, h}; } while (0)
    for (int i = 0; i < b->ndoor; i++) if (b->door[i].edge == edge && base < 0.1 && blind < 0.5) { const double w = b->kind == CB_HOUSE ? 0.95 : 1.3; if (!dw) { dw = w; du = wo_clamp(b->door[i].u, -L / 2 + w / 2 + 0.25, L / 2 - w / 2 - 0.25); PUT(WO_ENTRY, du, dw, 0, wo_min(2.15, H - 0.3)); } }
    if (front && !dw && base < 0.1 && L > 1.7) {
        const double w = b->kind == CB_HOUSE ? 0.95 : b->kind == CB_SHED ? wo_min(L - 0.6, 2.4) : b->kind == CB_INDUSTRY ? wo_min(L - 1, 4.2) : b->kind == CB_CHURCH ? wo_min(L - 0.8, 2) : 1.4;
        dw = w; du = b->kind == CB_HOUSE && L > 5 ? wo_r(&r, -0.12, 0.12) * L : 0; if (b->kind == CB_HOUSE && b->look != 1 && L > (b->look ? 6.2 : 7.4) && wo_chance(&r, g_region->garage)) { gw = 2.6; gu = (wo_chance(&r, 0.5) ? 1 : -1) * (L / 2 - 0.45 - gw / 2); if (fabs(gu - du) < (gw + dw) / 2 + 0.4) du = gu > 0 ? gu - (gw + dw) / 2 - 0.6 : gu + (gw + dw) / 2 + 0.6; }
        double g0[2]; for (int e = 0; e < 2; e++) { const WoV p = wo_at(f0, e ? gu : du, 0, 0.5); g0[e] = wo_clamp(ci_top(wo_clamp(p.x, -g_cn.X / 2, g_cn.X / 2), wo_clamp(p.z, -g_cn.Z / 2, g_cn.Z / 2)) - b->floor, -2.5, 0); }
        if (g0[1] < -0.8) gw = 0;      /* carro nao sobe degrau: porta de garagem so onde o piso esta perto do chao, e ela desce ate ele */
        const int gar = b->kind == CB_SHED || b->kind == CB_INDUSTRY; const WoV p = wo_at(f0, du, 0, 0.3); const double y0 = !gar && !b->tight && 0.9 + ceil(-g0[0] / 0.18) * 0.3 < ci_f(g_cgr.fs, p.x, p.z) ? 0 : g0[0];      /* sem espaco para a escada ate a calcada: a porta fica na cota da rua */
        PUT(gar ? CO_GARAGE : WO_ENTRY, du, dw, y0, (gar ? 0 : y0) + wo_min(b->kind == CB_INDUSTRY ? 4 : b->kind == CB_CHURCH ? 3.2 : b->look == 1 ? 2.75 : 2.15, H - 0.3)); if (gw > 0) PUT(CO_GARAGE, gu, gw, g0[1], wo_min(2.2, H - 0.35));
    }
    if (front && b->kind == CB_SHOP && base < 0.1 && L > 3.2) { shopf = 1; const double x0 = -L / 2 + 0.3, x1 = L / 2 - 0.3, h = wo_min(2.7, H - 0.7); for (int s = 0; s < 2; s++) { const double a = s ? du + dw / 2 + 0.25 : x0, c = s ? x1 : du - dw / 2 - 0.25; if (c - a < 0.8) continue; const int m = (int)ceil((c - a) / 4.2); for (int i = 0; i < m; i++) { const double w = (c - a) / m; PUT(WO_SHOPWIN, a + (i + 0.5) * w, w - (m > 1 ? 0.25 : 0), 0.45, h); } } }
    if (b->kind == CB_SHED) return n;
    double pitch = b->kind == CB_HOUSE ? 3.1 : b->kind == CB_APT ? 2.9 : b->kind == CB_OFFICE ? 2.5 : b->kind == CB_INDUSTRY ? 5 : b->kind == CB_CHURCH ? 3.6 : 3.0, w = b->kind == CB_HOUSE ? 1.3 : b->kind == CB_APT ? 1.45 : b->kind == CB_OFFICE ? 2.1 : b->kind == CB_INDUSTRY ? 3 : b->kind == CB_CHURCH ? 0.9 : 1.7;
    if (b->look == 1 && b->kind != CB_CHURCH) { pitch = 2.35; w = 1.05; }
    if (L < 1.5) return n;
    const int m = (int)wo_max(1, floor((L - 0.5) / pitch)); const double step = (L - 0.4) / m; w = wo_min(w, step - 0.7); if (w < 0.45) return n;
    for (int f = 0; f < b->levels; f++) {
        const double y = f * H, sill = b->kind == CB_INDUSTRY ? H * 0.68 : b->kind == CB_CHURCH ? H * 0.3 : b->kind == CB_OFFICE ? 0.75 : b->style == WY_MODERN && b->kind == CB_APT && f && edge % 2 == 0 ? 0.12 : 0.95, head = b->look == 1 && b->kind != CB_CHURCH ? 2.75 : wo_min(H - 0.35, b->kind == CB_INDUSTRY ? H * 0.85 : b->kind == CB_CHURCH ? H * 0.8 : b->kind == CB_OFFICE ? 2.75 : 2.2);
        if (y < base - 0.1 || y + H > top + 0.3 || y + 0.2 < blind || (f == 0 && shopf) || head - sill < 0.4) continue;
        for (int i = 0; i < m; i++) { const double u = -L / 2 + 0.2 + (i + 0.5) * step; if (f == 0 && ((dw > 0 && fabs(u - du) < (dw + w) / 2 + 0.35) || (gw > 0 && fabs(u - gu) < (gw + w) / 2 + 0.35))) continue; PUT(WO_WIN, u, w, y + sill, y + head); }
    }
#undef PUT
    return n;
}
#include "city_local.c"
static double ci_blind(const CiB *b, double x, double z, double nx, double nz, double ux, double uz, double L) {      /* altura (sobre o piso) ate onde a parede esta encostada em outra construcao */
    double top = 0; for (int i = 0; i < 5; i++) { const double u = (i - 2) * 0.23 * L, px = x + ux * u, pz = z + uz * u; for (int d = 0; d < 2; d++) { const double X = px + nx * (d ? 1.1 : 0.4), Z = pz + nz * (d ? 1.1 : 0.4); int last = -1; CI_NEAR(&g_cn.bb, X, Z, k) { const int t = g_cn.be[k].st; if (t == last) continue; last = t; if (!ci_in(&g_cn.bd[t], X, Z)) continue; if (t == b->bd && !b->part) continue; for (int q = 0; q < g_cb.n; q++) { const CiB *o = &g_cb.b[q]; if (o->bd == t && o != b && ci_in(o->q, X, Z)) top = wo_max(top, o->floor + o->wall - b->floor); } } } }
    return top;
}
static void ci_roof(const CiB *b, int lod); static double ci_parapet(const CiB *b);
static void ci_sign_text(const char *s, WoF f, double u, double y, double d, double h, double maxw, int mat, double x, double z);
static void ci_walls(const CiB *b, int lod) {
    const CiPoly *q = b->q; CiOp *op = wo_alloc(1200 * sizeof *op); WoRng r = wo_rng(b->seed, 50); const int mw = ci_mesh("walls", b->fmat, b->ftint, 1, b->cx, b->cz); const double up = b->wall + ci_parapet(b);
    for (int k = 0, edge = 0; k < q->nr; k++) for (int i = q->rs[k], e = q->rs[k + 1]; i < e; i++, edge++) {
        const CiPt a = q->p[i], c = q->p[i + 1 < e ? i + 1 : q->rs[k]]; const double L = hypot(c.x - a.x, c.z - a.z); if (L < 0.02) continue;
        const double nx = (c.z - a.z) / L, nz = -(c.x - a.x) / L, mx = (a.x + c.x) / 2, mz = (a.z + c.z) / 2; WoF f = wo_frame(g_wo_id, mx, b->floor, mz, atan2(nx, nz)); const int raw = b->look == 2 && b->q->id < 0 && !k && i != b->front && (b->seed >> 17 & 3) < 2; const CiWl W = {f, L, raw ? ci_mesh("walls", b->seed >> 19 & 1 ? WM_BLOCK : WM_CONCRETE, 0, 1, b->cx, b->cz) : mw, raw ? 0 : b->ftint, b->fcol, b->cx, b->cz};
        double lo = b->minh; if (b->minh < 0.1) { for (int s = 0; s <= 4; s++) lo = wo_min(lo, wo_h(wo_lerp(a.x, c.x, s / 4.0) + nx * 0.2, wo_lerp(a.z, c.z, s / 4.0) + nz * 0.2) - b->floor); lo -= 0.35; }
        if (b->kind == CB_CARPORT) { if (L > 2) for (int s = 0; s <= (int)(L / 6); s++) { const double t = (0.3 + (L - 0.6) * s / wo_max(1, (int)(L / 6))) / L, x = wo_lerp(a.x, c.x, t) - nx * 0.3, z = wo_lerp(a.z, c.z, t) - nz * 0.3; const WoF o = wo_enter(x, 0, z, 0); wo_entity(); wo_cyl(0, 0, wo_h(x, z) - 0.3, b->floor + b->wall, 0.09, 1, 10, WM_METAL, WO_S); wo_leave(o); } ci_wall_mesh(&W, b->wall - 0.35, up, NULL, 0); continue; }
        const double bl = ci_blind(b, mx, mz, nx, nz, (c.x - a.x) / L, (c.z - a.z) / L, L); int n = ci_layout(b, f, k ? 1000 + edge : i, L, bl, op, 1200);
        qsort(op, (size_t)n, sizeof *op, ci_op_cmp); if (lod) ci_wall_mesh(&W, lo, up, op, n); else ci_wall_mesh(&W, lo, up, NULL, 0);
        for (int s = 0; s < n; s++) ci_opening(&W, &op[s], lod, b, &r);
        if (b->kind == CB_SHOP && i == b->front && !k && L > 3 && lod) {      /* letreiro com o nome que esta no mapa */
            const double y = wo_min(2.95, b->lh - 0.15); const WoF was = g_sc.f; g_sc.f = f; if (b->look) { static const uint32_t SB[8] = {0xb3221c, 0x1b4f9c, 0xf2c21a, 0x14703a, 0xf4f3ef, 0x222428, 0xe0701c, 0x6a2c7a}; double sc[3]; ci_hex(SB[b->seed >> 3 & 7], sc); ci_box(&W, ci_mesh("board", WM_WHITE, 1, 1, b->cx, b->cz), -L / 2 + 0.2, L / 2 - 0.2, y, y + 0.7, 0.01, 0.12, sc); } else wo_b(-L / 2 + 0.2, L / 2 - 0.2, y, y + 0.7, 0.01, 0.12, b->seed & 2 ? WM_METAL : WM_BLUEW, WF_DECAL); g_sc.f = was; const char *nm = b->name ? b->name : ci_tag(q->t0, q->nt, "brand"); if (nm) ci_sign_text(nm, f, 0, y + 0.17, 0.125, 0.36, L - 0.9, b->look && ((b->seed >> 3 & 7) == 2 || (b->seed >> 3 & 7) == 4) ? WM_METAL : WM_WHITE, b->cx, b->cz); }
        else if (b->name && (b->kind == CB_CIVIC || b->kind == CB_CHURCH || b->kind == CB_OFFICE || b->kind == CB_APT) && i == b->front && !k && L > 4 && lod) ci_sign_text(b->name, f, 0, b->wall - 0.72, 0.05, 0.32, L - 1.4, WM_METAL, b->cx, b->cz);
        if (lod < 2 || L < 0.8) continue;
        /* acabamento de world_facade.c: uma planta com a largura desta parede e profundidade zero, so a face da frente (as outras ficam tapadas por um vao falso) */
        WoPlan P; memset(&P, 0, sizeof P); P.W = L; P.D = 0; P.H = b->lh; P.storeys = b->levels; P.facade = b->fmat; P.base = -lo; g_wo_nfo = 0; g_wo_style = b->style; const int trim = b->style == WY_BRICK || b->fcol[0] > 0.72 ? WM_CURB : WM_WHITE;
        g_wo_fo[g_wo_nfo++] = (WoFop){0, WO_VOID, 0, 1e6, -1e6, 1e6, 0}; g_wo_fo[g_wo_nfo++] = (WoFop){2, WO_VOID, 0, 1e6, -1e6, 1e6, 0}; g_wo_fo[g_wo_nfo++] = (WoFop){3, WO_VOID, 0, 1e6, -1e6, 1e6, 0};
        for (int s = 0; s < n && g_wo_nfo < 256; s++) { const double y = wo_max(0, floor(op[s].lo / b->lh)) * b->lh; g_wo_fo[g_wo_nfo++] = (WoFop){1, op[s].type >= CO_GARAGE ? WO_VOID : op[s].type, op[s].u, op[s].w, op[s].lo - y, op[s].hi - y, y}; }
        if (b->look) ci_local(b, &W, op, n, lo, bl, i == b->front && !k, &r);
        const WoF was = g_sc.f; g_sc.f = f;
        if (!b->look && b->minh < 0.1 && b->kind != CB_INDUSTRY) { wo_band(&P, wo_max(lo, -2.5), b->style == WY_MODERN ? 0.12 : 0.42, 0.045, b->style == WY_MODERN ? WM_GREY : b->style == WY_BRICK ? WM_CONCRETE : WM_CURB); }
        for (int s = 3; s < g_wo_nfo; s++) {
            const WoFop *o = &g_wo_fo[s]; if (!b->look && b->kind != CB_INDUSTRY) wo_surround(&P, o, trim);
            if (!b->look && b->style == WY_CLASSIC && b->kind == CB_HOUSE && o->type == WO_WIN && o->w > 0.75) wo_shutters(&P, o, b->seed & 4 ? WM_BARN : WM_PLASTICG);
            if ((!b->look || b->look == 3) && b->style == WY_MODERN && o->type == WO_WIN && o->sill < 0.3 && o->y > 1) wo_juliet(&P, o);
            if (o->type == WO_ENTRY && o->y < 0.1) {
                const WoV d = wo_at(f, o->u, 0, 1.0); const double rise = b->floor - ci_top(wo_clamp(d.x, -g_cn.X / 2, g_cn.X / 2), wo_clamp(d.z, -g_cn.Z / 2, g_cn.Z / 2));
                if (b->tight || rise < 0.02 || o->sill < -0.02) { if (!b->look) wo_fb(&P, 1, o->u - o->w / 2 - 0.25, o->u + o->w / 2 + 0.25, o->head + 0.22, o->head + 0.3, 0, 0.55, WM_GREY, WF_DECAL); wo_lamp_at(&P, 1, o->u + o->w / 2 + 0.28, 1.75 + o->sill); }
                else { P.base = wo_min(rise, 3); wo_entry(&P, o, trim); P.base = -lo; const int ns = (int)ceil(rise / 0.18); const double st = rise / ns; for (int t = 1; t < ns && ns > 2; t++) wo_fb(&P, 1, o->u - o->w / 2 - 0.35, o->u + o->w / 2 + 0.35, -rise - 0.3, -t * st, 0.9 + (t - 1) * 0.3, 0.9 + t * 0.3, WM_CURB, WO_S); }
                if (b->num) ci_sign_text(b->num, f, o->u - o->w / 2 - 0.42, 1.62 + o->sill, 0.02, 0.17, 0.7, WM_METAL, b->cx, b->cz);
            }
        }
        if (!b->look && b->kind != CB_INDUSTRY && b->kind != CB_SHED) {
            for (int s = 1; s < b->levels && s < 60; s++) if (s * b->lh > b->minh + 0.3) { if (b->style == WY_MODERN) wo_band(&P, s * b->lh - 0.17, s * b->lh + 0.01, 0.06, WM_GREY); else wo_band(&P, s * b->lh - 0.12, s * b->lh, 0.07, trim); }
            const double t = b->wall; if (b->style == WY_CLASSIC) { wo_band(&P, t - 0.22, t - 0.12, 0.06, trim); wo_band(&P, t - 0.12, t, 0.12, trim); } else if (b->style == WY_BRICK) wo_band(&P, t - 0.1, t, 0.08, WM_CURB);
        }
        if (b->kind == CB_APT && bl < 0.1 && i % 2) for (int s = 0; s < b->levels && s < 30; s++) if (wo_chance(&r, 0.45)) { const double u = wo_r(&r, -0.4, 0.4) * L, y = s * b->lh + 0.25; int hit = 0; for (int t2 = 0; t2 < n; t2++) hit |= fabs(op[t2].u - u) < op[t2].w / 2 + 0.55 && op[t2].lo < y + 0.65 && op[t2].hi > y; if (!hit && fabs(u) < L / 2 - 0.6) { wo_b(u - 0.4, u + 0.4, y, y + 0.55, 0.06, 0.36, WM_WHITE, WF_DECAL); for (int v = 0; v < 5; v++) wo_b(u - 0.3, u + 0.12, y + 0.08 + v * 0.085, y + 0.11 + v * 0.085, 0.36, 0.368, WM_METAL, WF_DECAL); } }      /* condensadoras */
        g_sc.f = was; g_wo_style = 0; g_wo_nfo = 0;
    }
    wo_free(op);
}
/* casa ou loja de planta retangular com comodos: a construcao inteira de world_house.c no lugar e no tamanho do mapa */
static int ci_inside(const CiB *b) {
    if (g_cb.inside >= g_cb.askinside || b->nr != 1 || b->q->nr > 1 || b->front < 0 || b->minh > 0.1 || (b->kind != CB_HOUSE && b->kind != CB_SHOP && b->kind != CB_APT) || b->levels > 12 || (b->kind != CB_APT && b->levels > 3)) return 0;
    const CiPt a = b->q->p[b->front], c = b->q->p[(b->front + 1) % b->q->rs[1]]; const double L = hypot(c.x - a.x, c.z - a.z), nx = (c.z - a.z) / L, nz = -(c.x - a.x) / L; const int along = fabs(nx * b->box.ux + nz * b->box.uz) < 0.7; const double W = 2 * (along ? b->box.hu : b->box.hv), D = 2 * (along ? b->box.hv : b->box.hu);
    WoPlan P; WoRng r = wo_rng(b->seed, 60); g_wo_style = b->style; g_wo_roofask = b->shape == CR_FLAT ? 1 : 2; const int ok = W <= 24 && D <= 24 && wo_plan(&P, b->kind == CB_HOUSE ? 0 : b->kind == CB_APT ? 1 : 2, W, D, b->levels, &r);
    if (ok) { const double y = b->floor; double lo = y; for (int i = 0; i < b->q->rs[1]; i++) lo = wo_min(lo, wo_h(b->q->p[i].x, b->q->p[i].z)); P.base = wo_max(WO_SLAB, y - lo + 0.3); const WoF o = wo_enter(b->cx, y, b->cz, atan2(nx, nz)); wo_build(&P, 2, &r); wo_leave(o); g_cb.inside++; }
    g_wo_style = 0; g_wo_roofask = 0; g_wo_nfo = 0; return ok;
}
/* near, mid: raios do detalhe a partir do centro */
static void ci_buildings(double near, double mid) {
    int *ord = wo_alloc((size_t)(g_cb.n + 1) * sizeof *ord); double *d = wo_alloc((size_t)(g_cb.n + 1) * sizeof *d); g_cb.inside = g_cb.detailed = 0;
    for (int i = 0; i < g_cb.n; i++) { d[i] = hypot(g_cb.b[i].cx, g_cb.b[i].cz); int j = i; for (; j && d[ord[j - 1]] > d[i]; j--) ord[j] = ord[j - 1]; ord[j] = i; }
    for (int i = 0; i < g_cb.n; i++) { const CiB *b = &g_cb.b[ord[i]]; const int lod = d[ord[i]] < near ? 2 : d[ord[i]] < mid ? 1 : 0; wo_entity(); g_sc.buildings++; if (ci_inside(b)) continue; g_cb.close = d[ord[i]] < g_cb.tile; g_cb.detailed += lod == 2; ci_walls(b, lod); ci_roof(b, lod); }
    wo_free(ord); wo_free(d);
}
