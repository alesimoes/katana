/* ---------- body/city_net.c: o que o mapa tem, separado por assunto; a cota das ruas, das pontes e da agua ----------
 * Larguras: a etiqueta width; senao lanes x 3,05 m (WS_LANE) e a faixa de estacionamento; senao a tabela por classe. Valores da tabela sao de projeto. */
enum { CS_MOTOR, CS_TRUNK, CS_PRIMARY, CS_SECONDARY, CS_TERTIARY, CS_RES, CS_UNCL, CS_LIVING, CS_SERVICE, CS_TRACK, CS_PED, CS_FOOT, CS_PATH, CS_CYCLE, CS_STEPS, CS_RAIL, CS_N };
static const struct { const char *tag; double w, sw, grade; int path, mat; } g_cs[CS_N] = {      /* w: pista; sw: calcada quando o mapa nao diz; path: 1 = caminho, sem guia */
    {"motorway|motorway_link", 7.6, 0, 0.07, 0, WM_ASPHALT}, {"trunk|trunk_link", 7.4, 0, 0.08, 0, WM_ASPHALT}, {"primary|primary_link", 9.5, 3.0, 0.12, 0, WM_ASPHALT}, {"secondary|secondary_link", 8.6, 2.8, 0.15, 0, WM_ASPHALT},
    {"tertiary|tertiary_link", 8.0, 2.5, 0.18, 0, WM_ASPHALT}, {"residential", 7.0, 2.0, 0.24, 0, WM_ASPHALT}, {"unclassified|road", 6.4, 2.0, 0.2, 0, WM_ASPHALT}, {"living_street", 5.5, 1.6, 0.24, 0, WM_PAVER},
    {"service|busway|bus_guideway", 3.8, 0, 0.24, 0, WM_ASPHALT}, {"track", 3.0, 0, 0.24, 1, WM_DIRTROAD}, {"pedestrian", 5.0, 0, 0.24, 1, WM_PAVER}, {"footway|corridor", 1.8, 0, 0.3, 1, WM_CONCRETE}, {"path|bridleway", 1.5, 0, 0.4, 1, WM_SOIL},
    {"cycleway", 2.5, 0, 0.2, 1, WM_ASPHALT}, {"steps", 2.0, 0, 0.9, 1, WM_CONCRETE}, {"", 3.4, 0, 0.04, 1, WM_ROCK}};
typedef struct { double x, z, y, t, lo; int node, deg, lift; } CiV;      /* y: cota; t: terreno ali; lo: cota minima (passa por cima de algo) */
typedef struct { int way, cls, v0, nv, lanes, oneway, bridge, layer, mat, curb, wsrc, round; double hw, sw[2], len; const char *name; } CiSt;      /* vertices g_cn.vi[v0 .. v0 + nv); sw: calcada a esquerda e a direita do sentido da via */
typedef struct { double x0, z0, x1, z1, y0, y1, hw, sw[2]; int st, cut; } CiSg;      /* cut: a ponta 1 (bit 0) ou 2 (bit 1) encosta numa ponte: a rua acaba reta ali, sem a volta da calcada */
typedef struct { double x0, z0, x1, z1, l0, l1, hw; } CiWs;               /* trecho de rio: nivel nas pontas */
typedef struct { CiPoly q; double level; int flows; } CiWa;
enum { CL_GRASS, CL_WOOD, CL_PAVER, CL_ASPHALT, CL_SOIL, CL_SAND, CL_ROCK, CL_POOL, CL_PITCH, CL_CONCRETE, CL_ZONE };
typedef struct { CiPoly q; int kind, mat, built; double wood, bush; const char *what; } CiLand;      /* wood, bush: plantas por 100 m2; built: 1 = zona construida */
typedef struct { int nx, nz, *head, *next, *item, n; double x0, z0, cell; } CiBk;      /* baldes: cada item em todos os quadros que toca com folga */
static struct {
    double X, Z, base, cosr; int flat, miss, infill; uint64_t seed; CiV *v; int nv, *vi, nvi; CiSt *st; int nst; CiSg *sg; int nsg; CiBk sb;
    CiWs *ws; int nws; CiWa *wa; int nwa; CiLand *ld; int nld; CiPoly *bd, *pt; int nbd, npt; int *bar, nbar, *pow, npow, *row, nrow, *coast, ncoast; CiPt *cp; int *cr, ncp; int tunnels, bridges, minclear_bad; double clear;
    CiSg *be; int nbe; CiBk bb;      /* arestas das construcoes; st = construcao */
} g_cn;

static void ci_bk_make(CiBk *b, double cell, double pad) { memset(b, 0, sizeof *b); b->cell = cell; b->x0 = -g_cn.X / 2 - pad; b->z0 = -g_cn.Z / 2 - pad; b->nx = (int)((g_cn.X + 2 * pad) / cell) + 1; b->nz = (int)((g_cn.Z + 2 * pad) / cell) + 1; b->head = wo_alloc((size_t)b->nx * b->nz * sizeof(int)); }
static void ci_bk_put(CiBk *b, int it, double x0, double x1, double z0, double z1) {
    const int a0 = (int)wo_max(0, floor((x0 - b->x0) / b->cell)), a1 = (int)wo_min(b->nx - 1, floor((x1 - b->x0) / b->cell)), c0 = (int)wo_max(0, floor((z0 - b->z0) / b->cell)), c1 = (int)wo_min(b->nz - 1, floor((z1 - b->z0) / b->cell));
    for (int j = c0; j <= c1; j++) for (int i = a0; i <= a1; i++) { int m = b->n; *WO_PUSH(b->next, m) = b->head[j * b->nx + i]; *WO_PUSH(b->item, b->n) = it; b->head[j * b->nx + i] = b->n; }
}
static int ci_bk_at(const CiBk *b, double x, double z) { const int i = (int)floor((x - b->x0) / b->cell), j = (int)floor((z - b->z0) / b->cell); return b->head && i >= 0 && j >= 0 && i < b->nx && j < b->nz ? b->head[j * b->nx + i] : 0; }      /* primeiro elo; 0 = fim. for (e = ...; e; e = next[e - 1]) item[e - 1] */
#define CI_NEAR(b, x, z, it) for (int e_ = ci_bk_at(b, x, z), it; e_ && (it = (b)->item[e_ - 1], 1); e_ = (b)->next[e_ - 1])

static double ci_nat(double x, double z) { if (g_cn.flat) return 0; const double h = ci_elev(x, z); if (h < -1e8) { g_cn.miss++; return 0; } return h - g_cn.base; }
static int ci_inbox(double x, double z, double pad) { return fabs(x) <= g_cn.X / 2 + pad && fabs(z) <= g_cn.Z / 2 + pad; }
static int ci_class(const char *hw) { char q[60]; const size_t n = strlen(hw); if (n > 40) return -1; for (int i = 0; i < CS_RAIL; i++) { snprintf(q, sizeof q, "|%s|", g_cs[i].tag); char w[50]; snprintf(w, sizeof w, "|%s|", hw); if (strstr(q, w)) return i; } return -1; }
static int ci_surface(int t0, int nt, int def) {
    if (ci_is(t0, nt, "surface", "asphalt|chipseal")) return WM_ASPHALT;
    if (ci_is(t0, nt, "surface", "concrete|concrete:plates|concrete:lanes|cement")) return WM_CONCRETE;
    if (ci_is(t0, nt, "surface", "paving_stones|sett|cobblestone|unhewn_cobblestone|bricks|brick|grass_paver|tiles")) return WM_PAVER;
    if (ci_is(t0, nt, "surface", "unpaved|dirt|earth|ground|mud|gravel|fine_gravel|compacted|pebblestone|rock")) return WM_DIRTROAD;
    if (ci_is(t0, nt, "surface", "sand|grass")) return WM_SOIL;
    return def;
}
static void ci_street(int way, int cls, int *seen) {
    const CiWay *w = &g_cm.wy[way]; const int t0 = w->t0, nt = w->nt; if (w->nr < 2) return;
    if (ci_is(t0, nt, "tunnel", "*") && !ci_is(t0, nt, "tunnel", "building_passage|culvert")) { g_cn.tunnels++; return; }
    if (ci_is(t0, nt, "indoor", "*") || (cls != CS_RAIL && ci_is(t0, nt, "footway", "crossing|traffic_island"))) return;
    CiSt s = {.way = way, .cls = cls, .name = ci_tag(t0, nt, "name"), .mat = ci_surface(t0, nt, g_cs[cls].mat)}; const char *q, *ln = ci_tag(t0, nt, "lanes");
    s.bridge = ci_is(t0, nt, "bridge", "*"); s.layer = (int)ci_len(ci_tag(t0, nt, "layer"), s.bridge); s.round = ci_is(t0, nt, "junction", "roundabout|circular"); if (s.layer < 0 && s.bridge) s.layer = 1;
    q = ci_tag(t0, nt, "oneway"); s.oneway = q ? !strcmp(q, "yes") || !strcmp(q, "1") || !strcmp(q, "true") ? 1 : !strcmp(q, "-1") ? -1 : 0 : cls == CS_MOTOR || s.round;
    s.lanes = ln ? (int)wo_clamp(atoi(ln), 1, 10) : 0; double width = ci_len(ci_tag(t0, nt, "width"), 0); if (!(width > 0)) width = ci_len(ci_tag(t0, nt, "est_width"), 0);
    if (width > 0.8 && width < 60) s.wsrc = 1;
    else if (s.lanes && !g_cs[cls].path) {      /* as faixas do mapa e o estacionamento junto a guia */
        width = s.lanes * WS(WS_LANE) + 0.3; s.wsrc = 1; static const char *const P[] = {"parking:lane:left", "parking:lane:right", "parking:left", "parking:right"}; for (int i = 0; i < 4; i++) if (ci_is(t0, nt, P[i], "parallel|lane|street_side")) width += 2.1;
        if (ci_is(t0, nt, "parking:both", "lane|street_side") || ci_is(t0, nt, "parking:lane:both", "parallel")) width += 4.2;
    } else { width = g_cs[cls].w; if (s.oneway && cls >= CS_PRIMARY && cls <= CS_UNCL && !s.round) width *= 0.82; if (cls == CS_SERVICE && ci_is(t0, nt, "service", "alley|driveway")) width = 3.2; }
    if (cls == CS_RAIL) width = ci_is(t0, nt, "railway", "tram") ? 2.6 : 3.4;
    s.hw = width / 2; if (!s.lanes) s.lanes = g_cs[cls].path ? 1 : s.oneway ? (width >= 6.5 ? 2 : 1) : width >= 5.2 ? 2 : 1;
    /* calcada: o que o mapa diz; -1 = nao diz, e a regra vem depois de saber das construcoes */
    const char *sw = ci_tag(t0, nt, "sidewalk"); double dw = g_cs[cls].sw > 0 ? g_cs[cls].sw : 1.8; const double tw = ci_len(ci_tag(t0, nt, "sidewalk:both:width"), ci_len(ci_tag(t0, nt, "sidewalk:width"), 0)); if (tw > 0.6 && tw < 15) dw = tw;
    if (g_cs[cls].path) s.sw[0] = s.sw[1] = 0;
    else if (sw || ci_tag(t0, nt, "sidewalk:both") || ci_tag(t0, nt, "sidewalk:left") || ci_tag(t0, nt, "sidewalk:right")) {
        const int b = (sw && (!strcmp(sw, "both") || !strcmp(sw, "yes"))) || ci_is(t0, nt, "sidewalk:both", "yes"); s.sw[0] = b || (sw && !strcmp(sw, "left")) || ci_is(t0, nt, "sidewalk:left", "yes") ? dw : 0; s.sw[1] = b || (sw && !strcmp(sw, "right")) || ci_is(t0, nt, "sidewalk:right", "yes") ? dw : 0;
        s.curb = s.sw[0] > 0 || s.sw[1] > 0 || (sw && !strcmp(sw, "separate")) || ci_is(t0, nt, "sidewalk:both", "separate");
    } else s.sw[0] = s.sw[1] = -dw;
    /* linha densa (4 m) e curva: tangente comum onde o angulo e pequeno, quina onde e grande */
    int n; CiPt *p = ci_line(w, &n); int open = 0;
    for (int i = 0; i + 1 < n; i++) {
        const double L = hypot(p[i + 1].x - p[i].x, p[i + 1].z - p[i].z); if (L < 1e-6) continue;
        if (wo_max(p[i].x, p[i + 1].x) < -g_cn.X / 2 - 30 || wo_min(p[i].x, p[i + 1].x) > g_cn.X / 2 + 30 || wo_max(p[i].z, p[i + 1].z) < -g_cn.Z / 2 - 30 || wo_min(p[i].z, p[i + 1].z) > g_cn.Z / 2 + 30) { open = 0; continue; }
        const double ux = (p[i + 1].x - p[i].x) / L, uz = (p[i + 1].z - p[i].z) / L; double a[2] = {ux, uz}, b[2] = {ux, uz};
        for (int e = 0; e < 2; e++) { const int k = e ? i + 1 : i - 1, m = e ? i + 2 : i; if (k < 0 || m >= n) continue; double vx = p[m].x - p[k].x, vz = p[m].z - p[k].z; const double l = hypot(vx, vz); if (l < 1e-6) continue; vx /= l; vz /= l; if (vx * ux + vz * uz < 0.64) continue; const double wa = 1 / wo_min(L, 60), wb = 1 / wo_min(l, 60); double tx = ux * wa + vx * wb, tz = uz * wa + vz * wb; const double tl = hypot(tx, tz); double *o = e ? b : a; o[0] = tx / tl; o[1] = tz / tl; }
        const int K = (int)ceil(L / 4);
        for (int k = 0; k <= K; k++) {
            const double t = (double)k / K, h0 = 2 * t * t * t - 3 * t * t + 1, h1 = t * t * t - 2 * t * t + t, h2 = -2 * t * t * t + 3 * t * t, h3 = t * t * t - t * t, x = h0 * p[i].x + h1 * L * a[0] + h2 * p[i + 1].x + h3 * L * b[0], z = h0 * p[i].z + h1 * L * a[1] + h2 * p[i + 1].z + h3 * L * b[1];
            if (!ci_inbox(x, z, 30)) { open = 0; continue; }
            if (k == 0 && open) continue;
            const int64_t nd = k == 0 ? g_cm.ref[w->r0 + i] : k == K ? g_cm.ref[w->r0 + i + 1] : -1; int vi;
            if (nd >= 0 && seen[nd]) vi = seen[nd] - 1; else { vi = g_cn.nv; CiV *v = WO_PUSH(g_cn.v, g_cn.nv); *v = (CiV){.x = x, .z = z, .lo = -1e9, .node = (int)nd}; if (nd >= 0) seen[nd] = vi + 1; }
            if (!open) { if (s.nv > 1) *WO_PUSH(g_cn.st, g_cn.nst) = s; s.v0 = g_cn.nvi; s.nv = 0; open = 1; }
            *WO_PUSH(g_cn.vi, g_cn.nvi) = vi; s.nv++; g_cn.v[vi].deg++;
        }
    }
    if (s.nv > 1) *WO_PUSH(g_cn.st, g_cn.nst) = s;
    wo_free(p);
}
#define ST_V(s, i) (&g_cn.v[g_cn.vi[(s)->v0 + (i)]])

/* ---- areas ---- */
static int ci_land_of(int t0, int nt, CiLand *l) {      /* 1 se as etiquetas dizem que chao e */
#define IS(k, v) ci_is(t0, nt, k, v)
    *l = (CiLand){.kind = -1};
    if (IS("leisure", "swimming_pool")) { l->kind = CL_POOL; l->mat = WM_WATER; l->what = "pool"; }
    else if (IS("leisure", "pitch|track")) { const int hard = IS("surface", "asphalt|concrete|acrylic|hard") || IS("sport", "basketball|tennis|futsal|multi"); l->kind = CL_PITCH; l->mat = hard ? WM_CONCRETE : IS("surface", "sand|clay|dirt") || IS("sport", "beachvolleyball") ? WM_SOIL : WM_GRASS; l->what = "pitch"; }
    else if (IS("amenity", "parking") && !IS("parking", "multi-storey|underground|rooftop")) { l->kind = CL_ASPHALT; l->mat = ci_surface(t0, nt, WM_ASPHALT); l->what = "parking"; }
    else if (IS("leisure", "playground")) { l->kind = CL_SOIL; l->mat = WM_SOIL; l->bush = 0.1; l->what = "playground"; }
    else if (IS("place", "square") || (IS("highway", "pedestrian|footway|service") && IS("area", "yes")) || IS("area:highway", "*")) { l->kind = CL_PAVER; l->mat = ci_surface(t0, nt, WM_PAVER); l->wood = 0.35; l->what = "square"; }
    else if (IS("leisure", "park|garden|common|dog_park") || IS("landuse", "village_green|recreation_ground")) { l->kind = CL_GRASS; l->mat = WM_GRASS; l->wood = 0.75; l->bush = 0.4; l->what = "park"; }
    else if (IS("natural", "wood") || IS("landuse", "forest")) { l->kind = CL_WOOD; l->mat = WM_GRASS; l->wood = 2.4; l->bush = 1.2; l->what = "wood"; }
    else if (IS("natural", "scrub|heath")) { l->kind = CL_WOOD; l->mat = WM_GRASS; l->wood = 0.3; l->bush = 2.6; l->what = "scrub"; }
    else if (IS("natural", "sand|beach|dune")) { l->kind = CL_SAND; l->mat = WM_SOIL; l->what = "sand"; }
    else if (IS("natural", "bare_rock|scree|shingle")) { l->kind = CL_ROCK; l->mat = WM_ROCK; l->what = "rock"; }
    else if (IS("landuse", "grass|meadow|flowerbed") || IS("natural", "grassland")) { l->kind = CL_GRASS; l->mat = WM_GRASS; l->bush = 0.15; l->what = "grass"; }
    else if (IS("landuse", "cemetery") || IS("leisure", "golf_course|stadium")) { l->kind = CL_GRASS; l->mat = WM_GRASS; l->wood = 0.25; l->what = "lawn"; }
    else if (IS("landuse", "farmland|orchard|vineyard|farmyard|plant_nursery|allotments")) { l->kind = CL_SOIL; l->mat = WM_SOIL; l->wood = IS("landuse", "orchard") ? 1.6 : 0; l->bush = IS("landuse", "vineyard|allotments") ? 2 : 0; l->what = "field"; }
    else if (IS("landuse", "construction|brownfield|quarry|landfill")) { l->kind = CL_SOIL; l->mat = WM_SOIL; l->what = "bare ground"; }
    else if (IS("landuse", "industrial|garages|railway|commercial|retail")) { l->kind = CL_CONCRETE; l->mat = WM_CONCRETE; l->built = 1; l->what = "yard"; }
    else if (IS("landuse", "residential") || IS("amenity", "school|hospital|university|college|kindergarten") || IS("landuse", "education|religious|institutional")) { l->kind = CL_ZONE; l->built = 1; l->what = "zone"; }
    return l->kind >= 0;
#undef IS
}
static int ci_poly_near(const CiPoly *q) { return q->x1 > -g_cn.X / 2 - 30 && q->x0 < g_cn.X / 2 + 30 && q->z1 > -g_cn.Z / 2 - 30 && q->z0 < g_cn.Z / 2 + 30; }
static void ci_shape(CiPoly *q, int nq) {      /* poligonos ja montados -> a lista do assunto deles */
    for (int i = 0; i < nq; i++, q++) {
        const int t0 = q->t0, nt = q->nt; if (!ci_poly_near(q)) continue;
        if (ci_is(t0, nt, "building:part", "*")) { if (ci_inbox((q->x0 + q->x1) / 2, (q->z0 + q->z1) / 2, 0)) *WO_PUSH(g_cn.pt, g_cn.npt) = *q; }
        else if (ci_is(t0, nt, "building", "*") && !ci_is(t0, nt, "location", "underground")) { if (q->x0 > -g_cn.X / 2 + 0.5 && q->x1 < g_cn.X / 2 - 0.5 && q->z0 > -g_cn.Z / 2 + 0.5 && q->z1 < g_cn.Z / 2 - 0.5) *WO_PUSH(g_cn.bd, g_cn.nbd) = *q; }
        else if (ci_is(t0, nt, "natural", "water") || ci_is(t0, nt, "waterway", "riverbank|dock") || ci_is(t0, nt, "landuse", "reservoir|basin")) *WO_PUSH(g_cn.wa, g_cn.nwa) = (CiWa){.q = *q};
        else { CiLand l; if (ci_land_of(t0, nt, &l)) { l.q = *q; *WO_PUSH(g_cn.ld, g_cn.nld) = l; } }
    }
}
static int ci_land_cmp(const void *a, const void *b) {      /* menor primeiro: o que esta dentro vence; zona por ultimo */
    const CiLand *p = a, *q = b; const int zp = p->built, zq = q->built; if (zp != zq) return zp - zq; if (p->q.area != q->q.area) return p->q.area < q->q.area ? -1 : 1; return p->q.id < q->q.id ? -1 : p->q.id > q->q.id;
}
static double ci_edge(double x, double z, int *who) {      /* distancia ate a parede mais perto (ate 24 m) e a construcao dela; negativa dentro */
    double d = 1e18; int b = -1; CI_NEAR(&g_cn.bb, x, z, k) { const CiSg *s = &g_cn.be[k]; const double q = ci_seg2(x, z, (CiPt){s->x0, s->z0}, (CiPt){s->x1, s->z1}, NULL); if (q < d) { d = q; b = s->st; } }
    if (who) *who = b;
    if (b < 0) return 1e9;
    d = sqrt(d); int last = -1; CI_NEAR(&g_cn.bb, x, z, k) { const int t = g_cn.be[k].st; if (t == last) continue; last = t; if (ci_in(&g_cn.bd[t], x, z)) { if (who) *who = t; return -d; } }
    return d;
}
static int ci_dcmp(const void *a, const void *b) { const double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }
#define CI_FOOT (1ll << 40)      /* numero do contorno: -CI_FOOT - linha; torres e predios medidos do alto a partir de -2 e -3 CI_FOOT; os supostos ficam entre -CI_FOOT e 0 */
static void ci_put_tag(const char *k, const char *v), ci_measure(void), ci_ages(const char *js); static const char *g_ci_js;
static int ci_infill(void); static void ci_pois(void), ci_feet(const char *path); static const char *ci_foot_path(void);
static void ci_edges(void) {      /* as paredes, repartidas por quadros */
    g_cn.nbe = 0; ci_bk_make(&g_cn.bb, 12, 30);
    for (int i = 0; i < g_cn.nbd; i++) for (int k = 0; k < g_cn.bd[i].nr; k++) for (int a = g_cn.bd[i].rs[k], n = g_cn.bd[i].rs[k + 1], m = a, j = n - 1; m < n; j = m++) { const CiPt *p = g_cn.bd[i].p; ci_bk_put(&g_cn.bb, g_cn.nbe, wo_min(p[j].x, p[m].x) - 24, wo_max(p[j].x, p[m].x) + 24, wo_min(p[j].z, p[m].z) - 24, wo_max(p[j].z, p[m].z) + 24); *WO_PUSH(g_cn.be, g_cn.nbe) = (CiSg){.x0 = p[j].x, .z0 = p[j].z, .x1 = p[m].x, .z1 = p[m].z, .st = i}; }
}
/* le do mapa tudo que a cena usa */
static void ci_collect(void) {
    int *seen = wo_alloc((size_t)(g_cm.nnd + 1) * sizeof *seen); CiPoly *q = NULL; int nq = 0;
    for (int i = 0; i < g_cm.nwy; i++) {
        const CiWay *w = &g_cm.wy[i]; if (!w->nt || w->nr < 2) continue;
        const int t0 = w->t0, nt = w->nt, closed = ci_closed(w); const char *h = ci_tag(t0, nt, "highway"), *rl = ci_tag(t0, nt, "railway");
        double a, b, c = 1e18, d = -1e18, e = 1e18, f = -1e18; for (int k = 0; k < w->nr; k++) { const CiNode *n = &g_cm.nd[g_cm.ref[w->r0 + k]]; a = (n->lon - g_cp.lon0) * CI_RAD * g_cp.k * g_cn.cosr; b = -(n->lat - g_cp.lat0) * CI_RAD * g_cp.k; c = wo_min(c, a); d = wo_max(d, a); e = wo_min(e, b); f = wo_max(f, b); }
        if (d < -g_cn.X / 2 - 60 || c > g_cn.X / 2 + 60 || f < -g_cn.Z / 2 - 60 || e > g_cn.Z / 2 + 60) continue;      /* conta barata, para nao projetar o que esta longe */
        if (h && !(closed && ci_is(t0, nt, "area", "yes"))) { const int k = ci_class(h); if (k >= 0) ci_street(i, k, seen); continue; }
        if (rl && !closed && ci_is(t0, nt, "railway", "rail|light_rail|tram|narrow_gauge")) { ci_street(i, CS_RAIL, seen); continue; }
        if (ci_is(t0, nt, "natural", "coastline")) { *WO_PUSH(g_cn.coast, g_cn.ncoast) = i; continue; }
        if (ci_is(t0, nt, "barrier", "*")) *WO_PUSH(g_cn.bar, g_cn.nbar) = i;
        if (ci_is(t0, nt, "power", "line|minor_line")) *WO_PUSH(g_cn.pow, g_cn.npow) = i;
        if (ci_is(t0, nt, "natural", "tree_row")) *WO_PUSH(g_cn.row, g_cn.nrow) = i;
        if (closed) { int n; CiRing r = {0}; r.p = ci_line(w, &n); r.n = n - 1; ci_poly_add(&q, &nq, &r, 1, w->id, 0, t0, nt); wo_free(r.p); }
    }
    for (int i = 0; i < g_cm.nre; i++) { const CiRel *r = &g_cm.re[i]; if (ci_is(r->t0, r->nt, "type", "multipolygon") && r->nt > 1) ci_relation(&q, &nq, r); }
    ci_shape(q, nq); if (g_cn.nld > 1) qsort(g_cn.ld, (size_t)g_cn.nld, sizeof *g_cn.ld, ci_land_cmp);
    wo_free(seen);
    for (int i = 0, nc = 0; i < g_cn.ncoast; i++) { int m; CiPt *p = ci_line(&g_cm.wy[g_cn.coast[i]], &m); for (int k = 0; k < m; k++) { *WO_PUSH(g_cn.cr, nc) = k == 0; *WO_PUSH(g_cn.cp, g_cn.ncp) = p[k]; } wo_free(p); }
    if (ci_foot_path()) ci_feet(ci_foot_path());
    ci_measure(); ci_edges();
    /* calcada quando o mapa nao diz: rua com construcoes perto, ou dentro de zona urbana. E a pista suposta cede para caber entre as fachadas */
    for (int i = 0; i < g_cn.nst; i++) {
        CiSt *s = &g_cn.st[i]; double *d = wo_alloc((size_t)s->nv * sizeof *d); int near = 0; for (int k = 0; k < s->nv; k++) { d[k] = fabs(ci_edge(ST_V(s, k)->x, ST_V(s, k)->z, NULL)); near += d[k] < 22; if (k) s->len += hypot(ST_V(s, k)->x - ST_V(s, k - 1)->x, ST_V(s, k)->z - ST_V(s, k - 1)->z); }
        int urban = near * 4 > s->nv || ci_is(g_cm.wy[s->way].t0, g_cm.wy[s->way].nt, "lit", "yes"); const CiV *mid = ST_V(s, s->nv / 2); for (int k = 0; k < g_cn.nld && !urban; k++) urban = g_cn.ld[k].built && ci_in(&g_cn.ld[k].q, mid->x, mid->z);
        for (int e = 0; e < 2; e++) if (s->sw[e] < 0) { s->sw[e] = urban && g_cs[s->cls].sw > 0 && s->mat != WM_DIRTROAD ? -s->sw[e] : 0; if (s->sw[e] > 0) s->curb = 1; }
        if (!s->wsrc && !s->bridge && s->cls != CS_RAIL) { qsort(d, (size_t)s->nv, sizeof *d, ci_dcmp); const double room = d[s->nv / 10] - 0.15, walk = wo_max(s->sw[0], s->sw[1]); if (room < s->hw + walk) { const double keep = wo_min(walk, 1.2); s->hw = wo_max(g_cs[s->cls].path ? 0.6 : 1.5, wo_min(s->hw, room - keep)); for (int e = 0; e < 2; e++) s->sw[e] = wo_min(s->sw[e], wo_max(0.6, room - s->hw)); if (s->hw < 2.5) s->lanes = 1; } }
        wo_free(d);
    }
    ci_ages(g_ci_js); ci_pois(); if (g_cn.infill && ci_infill()) ci_edges();
}

/* ---- agua: o nivel so desce no sentido da via (a regra do mapa: desenhada no sentido da corrente) ---- */
static void ci_water(void) {
    double *lv = wo_alloc((size_t)(g_cm.nnd + 1) * sizeof *lv); int *us = NULL, nu = 0; for (int i = 0; i <= g_cm.nnd; i++) lv[i] = 1e9;
    for (int i = 0; i < g_cm.nwy; i++) { const CiWay *w = &g_cm.wy[i]; if (!ci_is(w->t0, w->nt, "waterway", "river|stream|canal|ditch|drain|tidal_channel") || ci_is(w->t0, w->nt, "tunnel", "*") || ci_is(w->t0, w->nt, "intermittent", "yes")) continue; int in = 0; for (int k = 0; k < w->nr; k++) { double x, z; const CiNode *n = &g_cm.nd[g_cm.ref[w->r0 + k]]; ci_to_m(n->lat, n->lon, &x, &z); if (ci_inbox(x, z, 400)) { in = 1; lv[g_cm.ref[w->r0 + k]] = ci_nat(x, z) - 0.5; } } if (in) *WO_PUSH(us, nu) = i; }
    for (int it = 0, ch = 1; ch && it < 200; it++) { ch = 0; for (int i = 0; i < nu; i++) { const CiWay *w = &g_cm.wy[us[i]]; for (int k = 1; k < w->nr; k++) { double *a = &lv[g_cm.ref[w->r0 + k - 1]], *b = &lv[g_cm.ref[w->r0 + k]]; if (*a > 1e8 || *b > 1e8) continue; if (*b > *a) { *b = *a; ch = 1; } } } }
    for (int i = 0; i < nu; i++) {
        const CiWay *w = &g_cm.wy[us[i]]; const double def = ci_is(w->t0, w->nt, "waterway", "river") ? 14 : ci_is(w->t0, w->nt, "waterway", "canal") ? 8 : ci_is(w->t0, w->nt, "waterway", "stream") ? 2.6 : 1.4; double hw = ci_len(ci_tag(w->t0, w->nt, "width"), def) / 2; hw = wo_clamp(hw, 0.5, 300); int n; CiPt *p = ci_line(w, &n);
        for (int k = 1; k < n; k++) { const double a = lv[g_cm.ref[w->r0 + k - 1]], b = lv[g_cm.ref[w->r0 + k]]; if (a < 1e8 && b < 1e8) *WO_PUSH(g_cn.ws, g_cn.nws) = (CiWs){p[k - 1].x, p[k - 1].z, p[k].x, p[k].z, a, b, hw}; }
        wo_free(p);
    }
    for (int i = 0; i < g_cn.nwa; i++) {      /* lago: um nivel so, o ponto baixo da margem. Leito de rio: o nivel vem da linha que passa por ele */
        CiWa *a = &g_cn.wa[i]; for (int k = 0; k < g_cn.nws && !a->flows; k++) a->flows = ci_in(&a->q, (g_cn.ws[k].x0 + g_cn.ws[k].x1) / 2, (g_cn.ws[k].z0 + g_cn.ws[k].z1) / 2);
        double *h = wo_alloc((size_t)a->q.rs[1] * sizeof *h); int n = 0; for (int k = 0; k < a->q.rs[1]; k++) if (ci_inbox(a->q.p[k].x, a->q.p[k].z, 300)) h[n++] = ci_nat(a->q.p[k].x, a->q.p[k].z);
        if (n) { qsort(h, (size_t)n, sizeof *h, ci_dcmp); a->level = h[n / 10] - 0.35; } else a->level = ci_nat(wo_clamp((a->q.x0 + a->q.x1) / 2, -g_cn.X / 2, g_cn.X / 2), wo_clamp((a->q.z0 + a->q.z1) / 2, -g_cn.Z / 2, g_cn.Z / 2)) - 0.35;
        wo_free(h);
    }
    wo_free(lv); wo_free(us);
}
/* distancia ate a agua (negativa dentro) e o nivel dela ali */
static double ci_wet(double x, double z, double *level) {
    double best = 1e9, lv = 0, near = 1e9, nl = 0;
    for (int i = 0; i < g_cn.nws; i++) { const CiWs *s = &g_cn.ws[i]; if (wo_min(s->x0, s->x1) - s->hw - 60 > x || wo_max(s->x0, s->x1) + s->hw + 60 < x || wo_min(s->z0, s->z1) - s->hw - 60 > z || wo_max(s->z0, s->z1) + s->hw + 60 < z) continue; double t; const double c = sqrt(ci_seg2(x, z, (CiPt){s->x0, s->z0}, (CiPt){s->x1, s->z1}, &t)), l = wo_lerp(s->l0, s->l1, t); if (c - s->hw < best) { best = c - s->hw; lv = l; } if (c < near) { near = c; nl = l; } }
    for (int i = 0; i < g_cn.nwa; i++) { const CiPoly *q = &g_cn.wa[i].q; if (q->x0 - 12 > x || q->x1 + 12 < x || q->z0 - 12 > z || q->z1 + 12 < z) continue; const double d = ci_sdf(q, x, z); if (d < best) { best = d; lv = g_cn.wa[i].flows && near < 1e8 ? nl : g_cn.wa[i].level; } }
    if (g_cn.ncoast) {      /* litoral: terra a esquerda da linha. O lado e o do trecho mais perto */
        double d = 1e18, side = 0; const CiPt *cp = g_cn.cp; for (int k = 1; k < g_cn.ncp; k++) { if (g_cn.cr[k]) continue; double t; const double c = ci_seg2(x, z, cp[k - 1], cp[k], &t), l = hypot(cp[k].x - cp[k - 1].x, cp[k].z - cp[k - 1].z), sd = ((cp[k].x - cp[k - 1].x) * (z - cp[k - 1].z) - (cp[k].z - cp[k - 1].z) * (x - cp[k - 1].x)) / wo_max(l, 1e-6); if (c < d - 1e-9 || (c < d + 1e-9 && fabs(sd) > fabs(side))) { d = c; side = sd; } }
        d = side > 0 ? -sqrt(d) : sqrt(d); if (d < best) { best = d; lv = -g_cn.base; }      /* z cresce para o sul: a direita da linha e o mar */
    }
    if (level) *level = lv;
    return best;
}

/* ---- cota das ruas: cada vertice quer ficar no terreno, a linha quer ser lisa, a rampa tem limite, a ponte passa por cima ---- */
static void ci_levels(void) {
    for (int i = 0; i < g_cn.nv; i++) { CiV *v = &g_cn.v[i]; v->y = v->t = ci_nat(v->x, v->z); }
    char *fr = wo_alloc((size_t)g_cn.nv + 1);      /* 1: no ar (meio de ponte), o terreno nao puxa */
    for (int i = 0; i < g_cn.nst; i++) if (g_cn.st[i].bridge) { g_cn.bridges++; for (int k = 1; k + 1 < g_cn.st[i].nv; k++) fr[g_cn.vi[g_cn.st[i].v0 + k]] = 1; }
    typedef struct { int a, b, lo; double c; } Over; Over *ov = NULL; int no = 0;
    for (int i = 0; i < g_cn.nst; i++) {
        const CiSt *s = &g_cn.st[i]; if (!s->bridge) continue;
        for (int k = 0; k + 1 < s->nv; k++) {
            const CiV *a = ST_V(s, k), *b = ST_V(s, k + 1); double lv; for (int e = 0; e < 2; e++) { CiV *q = ST_V(s, k + e); if (ci_wet(q->x, q->z, &lv) < 1) { if (lv + 1.7 > q->lo) q->lo = lv + 1.7; } }
            for (int j = 0; j < g_cn.nst; j++) { const CiSt *o = &g_cn.st[j]; if (j == i || o->layer >= s->layer) continue; for (int m = 0; m + 1 < o->nv; m++) { const int c = g_cn.vi[o->v0 + m], d = g_cn.vi[o->v0 + m + 1]; if (fabs(g_cn.v[c].x - a->x) > 9 || fabs(g_cn.v[c].z - a->z) > 9) continue; double t, u; if (!ci_cross((CiPt){a->x, a->z}, (CiPt){b->x, b->z}, (CiPt){g_cn.v[c].x, g_cn.v[c].z}, (CiPt){g_cn.v[d].x, g_cn.v[d].z}, &t, &u) || a - g_cn.v == c || a - g_cn.v == d || b - g_cn.v == c || b - g_cn.v == d) continue; *WO_PUSH(ov, no) = (Over){g_cn.vi[s->v0 + k], g_cn.vi[s->v0 + k + 1], u < 0.5 ? c : d, (g_cs[o->cls].path && o->cls != CS_RAIL ? 2.6 : o->cls == CS_RAIL ? 6.2 : 5.0) + 0.55}; } }
        }
    }
    double *s = wo_alloc((size_t)g_cn.nv * sizeof *s), *w = wo_alloc((size_t)g_cn.nv * sizeof *w);
    for (int it = 0; it < 220; it++) {
        const int end = it >= 160;      /* no fim so a rampa e as alturas livres */
        if (!end) {
            memset(s, 0, (size_t)g_cn.nv * sizeof *s); memset(w, 0, (size_t)g_cn.nv * sizeof *w);
            for (int i = 0; i < g_cn.nst; i++) { const CiSt *q = &g_cn.st[i]; const double m = q->cls <= CS_SECONDARY ? 6 : q->cls == CS_RAIL ? 12 : q->cls < CS_TRACK ? 3 : 0.7; for (int k = 0; k + 1 < q->nv; k++) { const int a = g_cn.vi[q->v0 + k], b = g_cn.vi[q->v0 + k + 1]; const double l = m * 4 / wo_max(1, hypot(g_cn.v[a].x - g_cn.v[b].x, g_cn.v[a].z - g_cn.v[b].z)); s[a] += l * g_cn.v[b].y; w[a] += l; s[b] += l * g_cn.v[a].y; w[b] += l; } }
            for (int i = 0; i < g_cn.nv; i++) { CiV *v = &g_cn.v[i]; const double t = fr[i] ? 0 : v->lift ? 0.05 : 1; if (w[i] + t > 0) v->y = (s[i] + t * v->t) / (w[i] + t); }
        }
        for (int i = 0; i < no; i++) { const double y = g_cn.v[ov[i].lo].y + ov[i].c; for (int e = 0; e < 2; e++) { CiV *v = &g_cn.v[e ? ov[i].b : ov[i].a]; if (v->y < y) { v->y = y; v->lift = 1; } } }
        for (int i = 0; i < g_cn.nv; i++) if (g_cn.v[i].y < g_cn.v[i].lo) { g_cn.v[i].y = g_cn.v[i].lo; g_cn.v[i].lift = 1; }
        for (int i = 0; i < g_cn.nst; i++) { const CiSt *q = &g_cn.st[i]; for (int r = 0; r < 2; r++) for (int j = 0; j + 1 < q->nv; j++) {
            const int k = r ? q->nv - 2 - j : j; CiV *a = ST_V(q, k), *b = ST_V(q, k + 1); const double mx = g_cs[q->cls].grade * hypot(a->x - b->x, a->z - b->z), d = b->y - a->y, over = fabs(d) - mx; if (over <= 0) continue;
            const double sg = d > 0 ? 1 : -1; if (a->lift && !b->lift) { b->y -= sg * over; b->t = b->y; } else if (b->lift && !a->lift) { a->y += sg * over; a->t = a->y; } else { a->y += sg * over / 2; b->y -= sg * over / 2; } } }
    }
    g_cn.clear = 1e9; for (int i = 0; i < no; i++) { const double c = wo_min(g_cn.v[ov[i].a].y, g_cn.v[ov[i].b].y) - g_cn.v[ov[i].lo].y - 0.55; g_cn.clear = wo_min(g_cn.clear, c); if (c < ov[i].c - 0.55 - 0.25) g_cn.minclear_bad++; }
    wo_free(s); wo_free(w); wo_free(fr); wo_free(ov);
    /* trechos no chao em baldes, para as distancias */
    char *bj = wo_alloc((size_t)g_cn.nv + 1); for (int i = 0; i < g_cn.nst; i++) if (g_cn.st[i].bridge) { const CiSt *q = &g_cn.st[i]; bj[g_cn.vi[q->v0]] = bj[g_cn.vi[q->v0 + q->nv - 1]] = 1; }
    ci_bk_make(&g_cn.sb, 12, 40);
    for (int i = 0; i < g_cn.nst; i++) { const CiSt *q = &g_cn.st[i]; if (q->bridge) continue; for (int k = 0; k + 1 < q->nv; k++) { const CiV *a = ST_V(q, k), *b = ST_V(q, k + 1); const double R = 24; ci_bk_put(&g_cn.sb, g_cn.nsg, wo_min(a->x, b->x) - R, wo_max(a->x, b->x) + R, wo_min(a->z, b->z) - R, wo_max(a->z, b->z) + R); *WO_PUSH(g_cn.sg, g_cn.nsg) = (CiSg){a->x, a->z, b->x, b->z, a->y, b->y, q->hw, {q->sw[0], q->sw[1]}, i, (!k && bj[g_cn.vi[q->v0]]) | (k + 2 == q->nv && bj[g_cn.vi[q->v0 + q->nv - 1]]) << 1}; } }
    wo_free(bj);
}
