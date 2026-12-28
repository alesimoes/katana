/* quadra de mentira para os testes do estudio (docs/studio/pack.md): sh tools/standin/build.sh && standin <pasta>
 * Grava parts/ (80 GLB, cada um com as proprias copias de poucas texturas, o problema que o empacotador resolve), people/ (12 GLB com
 * esqueleto e as animacoes idle e walk) e scene.json (onde cada coisa fica). A mesma versao grava sempre os mesmos bytes. */
#include <ctype.h>
#include <sys/stat.h>
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include <stddef.h>
static void die(const char *m) { fprintf(stderr, "standin: %s\n", m); exit(1); }
static void *xalloc(size_t n, size_t s) { void *p = calloc(n ? n : 1, s); if (!p) die("out of memory"); return p; }
#include "vision/png.c"
#include "vision/webp.c"
#include "vision/jpeg.c"
#include "compute/cybase.c"
#include "compute/deflate.c"
#define MTL_ALONE
#include "studio/mat/all.c"
#include "studio/geo/all.c"

#define TEX 512
enum { T_BRICK, T_PLASTER, T_CONCRETE, T_TIN, T_WOOD, T_GROUND, T_BRICK_N, T_FLAT_N, T_ROUGH, T_METAL, T_SKIN, T_CLOTH, NTEX };
static CyBuf g_tex[NTEX];
static uint64_t g_r = 1;
static uint32_t rnd(void) { g_r = g_r * 6364136223846793005ull + 1442695040888963407ull; return (uint32_t)(g_r >> 33); }
static double rf(double a, double b) { return a + (b - a) * (rnd() % 10001) / 10000.0; }
static GV3 v3(double x, double y, double z) { GV3 p = {x, y, z}; return p; }
/* ruido em inteiros que se repete nas bordas */
static int cell(int x, int y, int n, int s) { uint32_t h = (uint32_t)((x % n) * 73856093 ^ (y % n) * 19349663 ^ s * 83492791); h ^= h >> 13; h *= 0x5bd1e995u; return (int)((h ^ h >> 15) & 255); }
static int noise(int x, int y, int n, int s) {
    const int c = TEX / n, X = x / c, Y = y / c, fx = x % c, fy = y % c;
    return ((cell(X, Y, n, s) * (c - fx) + cell(X + 1, Y, n, s) * fx) * (c - fy) + (cell(X, Y + 1, n, s) * (c - fx) + cell(X + 1, Y + 1, n, s) * fx) * fy) / (c * c);
}
static void textures(void) {
    static const int col[NTEX][3] = {{150,78,56},{206,190,160},{140,140,136},{120,128,134},{124,86,52},{104,98,88},{128,128,255},{128,128,255},{255,200,0},{255,90,230},{176,124,96},{70,96,140}};
    uint8_t *px = xalloc(TEX * TEX, 3);
    for (int t = 0; t < NTEX; t++) {
        for (int y = 0; y < TEX; y++) for (int x = 0; x < TEX; x++) {
            const int n = (noise(x, y, 8, t) * 4 + noise(x, y, 32, t) * 2 + noise(x, y, 128, t)) / 7 - 128, row = y / 32, bx = (x + (row & 1) * 32) % 64, by = y % 32, joint = bx < 4 || by < 4; uint8_t *p = px + (y * TEX + x) * 3;
            for (int c = 0; c < 3; c++) {
                int v = col[t][c];
                if (t == T_BRICK) v = joint ? 170 + n / 6 : v + n / 3 + cell(row, (x + (row & 1) * 32) / 64, 64, 9) / 8 - 16;
                else if (t == T_BRICK_N) v = c == 0 && bx < 4 ? 90 : c == 1 && by < 4 ? 90 : v;
                else if (t == T_FLAT_N) v += c < 2 ? n / 16 : 0;
                else if (t == T_ROUGH || t == T_METAL) v += c == 1 ? n / 4 : 0;
                else if (t == T_TIN) v += n / 5 + (x % 32 < 16 ? 18 : -18);
                else if (t == T_WOOD) v += noise(x / 8 * 8, y / 64 * 64, 64, 3) / 6 - 20 + n / 8;
                else v += n / 3;
                p[c] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
            }
        }
        mtl_png(&g_tex[t], px, TEX, TEX, 3, 8);
    }
    free(px);
}
/* cada material leva copias proprias das imagens, como nos arquivos de verdade */
static int mat(GeoScene *s, const char *name, int base, int nrm, int orm, float r, float g, float b, float metal) {
    const float c[4] = {r, g, b, 1}; const int m = geo_scene_mat(s, name, c, metal, 1);
    const int a = geo_scene_image(s, g_tex[base].p, g_tex[base].n, "image/png"), n = geo_scene_image(s, g_tex[nrm].p, g_tex[nrm].n, "image/png"), o = geo_scene_image(s, g_tex[orm].p, g_tex[orm].n, "image/png");
    s->mat[m].tex_base = a; s->mat[m].tex_normal = n; s->mat[m].tex_mr = o; s->mat[m].normal_scale = 1; return m;
}
static void put(GeoMesh *m, GeoMesh *p, double x, double y, double z, int mt) {
    if (!p) die(geo_err());
    for (int i = 0; i < p->nt; i++) p->mat[i] = mt;
    const GeoXf t = geo_xf_trs(v3(x, y, z), NULL, v3(1, 1, 1)); geo_append(m, p, &t); geo_free(p);
}
static GeoMesh *wheel(double r, double w) { GeoMesh *m = geo_cylinder(r, w, 24); if (m) geo_transform(m, geo_xf_axis(v3(0, 0, 1), GEO_PI / 2)); return m; }
static void save(GeoScene *s, GeoMesh *m, const char *id, const char *path, int skin) {
    if (!skin) { geo_uv_box(m, 1.5); geo_normals(m, 40); }
    if (!geo_tangents(m)) die(geo_err());
    const int nd = geo_scene_node(s, id, -1, geo_scene_mesh(s, m, id)); if (skin) s->node[nd].skin = 0;
    if (!geo_glb_save(s, path)) die(geo_err());
    geo_scene_free(s);
}

enum { K_HOUSE, K_WALL, K_SHED, K_TANK, K_CAR, K_CRATE, K_STAIR, K_GROUND, NKIND };
static const char *const KN[NKIND] = {"house", "wall", "shed", "tank", "car", "crate", "stair", "ground"};
static const int KQ[NKIND] = {28, 16, 10, 8, 4, 10, 3, 1};      /* 80 pecas; casas, muros e barracos somam 54 */
static void part(int k, int i, const char *id, const char *path) {
    GeoScene *s = geo_scene(); GeoMesh *m = geo_new(); const float t = (float)rf(.75, 1);
    if (k == K_HOUSE) {
        const double w = rf(4, 6), h = rf(2.8, 3.2) * (1 + rnd() % 3), d = rf(5, 7); const int a = mat(s, "wall", i % 3 ? T_BRICK : T_PLASTER, i % 3 ? T_BRICK_N : T_FLAT_N, T_ROUGH, 1, t, t, 0), b = mat(s, "slab", T_CONCRETE, T_FLAT_N, T_ROUGH, 1, 1, 1, 0), c = mat(s, "door", T_WOOD, T_FLAT_N, T_ROUGH, t, 1, 1, 0), e = mat(s, "frame", T_TIN, T_FLAT_N, T_METAL, 1, 1, 1, 1);
        put(m, geo_box(w, h, d, 6), 0, 0, 0, a); put(m, geo_round_box(w + .4, .2, d + .4, .04, 3), 0, h, 0, b); put(m, geo_round_box(.9, 2.1, .12, .02, 2), -w / 4, 0, d / 2, c);
        for (double y = 1; y < h - 1; y += 3) for (int q = 0; q < 2; q++) put(m, geo_round_box(1, 1, .1, .03, 3), (q ? .25 : y > 2 ? -.25 : .02) * w, y, d / 2, e);
        put(m, geo_tube(.6, .55, .9, 32), w / 5, h + .2, -d / 5, e);
    } else if (k == K_WALL) { const double l = rf(2, 5); put(m, geo_box(l, 2.2, .2, 4), 0, 0, 0, mat(s, "wall", T_BRICK, T_BRICK_N, T_ROUGH, t, t, 1, 0)); put(m, geo_round_box(l, .1, .3, .03, 2), 0, 2.2, 0, mat(s, "cap", T_CONCRETE, T_FLAT_N, T_ROUGH, 1, 1, 1, 0)); }
    else if (k == K_SHED) { const double w = rf(2.5, 4); put(m, geo_box(w, 2.4, w, 4), 0, 0, 0, mat(s, "boards", T_WOOD, T_FLAT_N, T_ROUGH, 1, t, t, 0)); put(m, geo_wedge(w + .5, .5, w + .5), 0, 2.4, 0, mat(s, "roof", T_TIN, T_FLAT_N, T_METAL, t, t, 1, 1)); }
    else if (k == K_TANK) { const double r = rf(.5, .9); put(m, geo_lathe((const GV2[]){{0, 0}, {r * .8, 0}, {r, r * 1.6}, {r * .3, r * 1.9}, {0, r * 1.9}}, 5, 40, 0), 0, 0, 0, mat(s, "tank", T_PLASTER, T_FLAT_N, T_ROUGH, .4f, .55f * t, .9f, 0)); }
    else if (k == K_CAR) {
        const int a = mat(s, "paint", T_TIN, T_FLAT_N, T_METAL, i & 1 ? 1 : .2f, .3f, i & 1 ? .2f : 1, 1), b = mat(s, "tyre", T_CONCRETE, T_FLAT_N, T_ROUGH, .1f, .1f, .1f, 0);
        put(m, geo_round_box(1.7, .7, 4.1, .2, 8), 0, .35, 0, a); put(m, geo_round_box(1.5, .6, 2.1, .2, 8), 0, 1, -.2, a);
        for (int q = 0; q < 4; q++) put(m, wheel(.33, .2), (q & 1 ? .85 : -.65), .33, (q & 2 ? 1.3 : -1.3), b);
    } else if (k == K_CRATE) { const double w = rf(.5, 1); put(m, geo_round_box(w, w, w, .03, 3), 0, 0, 0, mat(s, "boards", T_WOOD, T_FLAT_N, T_ROUGH, t, t, t, 0)); }
    else if (k == K_STAIR) put(m, geo_stairs(3, 3, 6, 18), 0, 0, 0, mat(s, "steps", T_CONCRETE, T_FLAT_N, T_ROUGH, t, t, t, 0));
    else put(m, geo_box(60, 1, 90, 24), 0, 0, 0, mat(s, "ground", T_GROUND, T_FLAT_N, T_ROUGH, 1, 1, 1, 0));
    save(s, m, id, path, 0);
}

/* pessoa: um esqueleto de 15 juntas, um membro por osso, com mistura de pesos perto da junta de cima */
#define NJ 15
static const struct { const char *name; int up; double p[3], len, r; } J[NJ] = {      /* p: a partir da junta de cima; len: para baixo (negativo: para cima) */
    {"hips", -1, {0, 1, 0}, .12, .15}, {"spine", 0, {0, .08, 0}, -.26, .15}, {"chest", 1, {0, .24, 0}, -.26, .17}, {"neck", 2, {0, .28, 0}, -.1, .06}, {"head", 3, {0, .1, 0}, -.24, .11},
    {"arm_l", 2, {.22, .22, 0}, .28, .055}, {"forearm_l", 5, {0, -.28, 0}, .25, .045}, {"hand_l", 6, {0, -.25, 0}, .16, .045}, {"arm_r", 2, {-.22, .22, 0}, .28, .055}, {"forearm_r", 8, {0, -.28, 0}, .25, .045}, {"hand_r", 9, {0, -.25, 0}, .16, .045},
    {"thigh_l", 0, {.1, -.05, 0}, .42, .08}, {"shin_l", 11, {0, -.42, 0}, .47, .06}, {"thigh_r", 0, {-.1, -.05, 0}, .42, .08}, {"shin_r", 13, {0, -.42, 0}, .47, .06}};
static void person(const char *id, const char *path) {
    GeoScene *s = geo_scene(); GeoMesh *m = geo_new(); geo_attr(m, GEO_SKIN); GV3 at[NJ]; float ibm[NJ][16]; int joint[NJ]; const double k = rf(.92, 1.08);
    const int skin = mat(s, "skin", T_SKIN, T_FLAT_N, T_ROUGH, (float)rf(.5, 1), (float)rf(.5, .9), (float)rf(.5, .8), 0), top = mat(s, "shirt", T_CLOTH, T_FLAT_N, T_ROUGH, (float)rf(.3, 1), (float)rf(.3, 1), (float)rf(.3, 1), 0), leg = mat(s, "trousers", T_CLOTH, T_FLAT_N, T_ROUGH, .5f, .5f, .6f, 0);
    for (int j = 0; j < NJ; j++) {
        const GV3 u = J[j].up < 0 ? v3(0, 0, 0) : at[J[j].up]; at[j] = v3(u.x + J[j].p[0] * k, u.y + J[j].p[1] * k, u.z + J[j].p[2] * k);
        joint[j] = geo_scene_node(s, J[j].name, J[j].up < 0 ? -1 : joint[J[j].up], -1); for (int c = 0; c < 3; c++) s->node[joint[j]].t[c] = J[j].p[c] * k;
        memset(ibm[j], 0, 64); ibm[j][0] = ibm[j][5] = ibm[j][10] = ibm[j][15] = 1; ibm[j][12] = (float)-at[j].x; ibm[j][13] = (float)-at[j].y; ibm[j][14] = (float)-at[j].z;
        const double L = fabs(J[j].len) * k, r = J[j].r * k; GeoMesh *c = geo_capsule(r, L + 2 * r, 40); if (!c) die(geo_err());
        const int v0 = m->nv, mt = j >= 11 || j == 0 ? leg : j == 1 || j == 2 || j == 5 || j == 8 ? top : skin; geo_attr(c, GEO_SKIN);
        for (int v = 0; v < c->nv; v++) {
            const double y = J[j].len > 0 ? at[j].y - L - r + c->p[v].y : at[j].y - r + c->p[v].y, far = fabs(y - at[j].y) / (2 * r), w = J[j].up < 0 || far > 1 ? 1 : .5 + .5 * far;
            c->jn[v][0] = (uint16_t)j; c->jn[v][1] = (uint16_t)(J[j].up < 0 ? 0 : J[j].up); c->wt[v][0] = (float)w; c->wt[v][1] = (float)(1 - w);
        }
        put(m, c, at[j].x, J[j].len > 0 ? at[j].y - L - r : at[j].y - r, at[j].z, mt); (void)v0;
    }
    geo_scene_skin(s, "body", joint, (const float (*)[16])ibm, NJ);
    for (int a = 0; a < 2; a++) {      /* idle: respira; walk: pernas e bracos em oposicao, joelho dobra para tras */
        const int an = geo_scene_anim(s, a ? "walk" : "idle"); float t[17], q[17][4];
        for (int j = 0; j < NJ; j++) {
            for (int f = 0; f < 17; f++) {
                const double ph = 2 * GEO_PI * f / 16, sg = J[j].name[strlen(J[j].name) - 1] == 'l' ? 1 : -1, S = sin(ph) * sg; double x = 0;
                if (!a) x = j == 2 ? .03 * sin(ph) : j == 5 || j == 8 ? .04 * sin(ph) : 0;
                else if (j == 11 || j == 13) x = -.45 * S; else if (j == 12 || j == 14) x = .35 + .35 * cos(ph) * sg; else if (j == 5 || j == 8) x = .4 * S; else if (j == 6 || j == 9) x = -.3;
                t[f] = (float)(f * (a ? 1.0 : 3.0) / 16); q[f][0] = (float)sin(x / 2); q[f][1] = q[f][2] = 0; q[f][3] = (float)cos(x / 2);
            }
            geo_anim_chan(s, an, joint[j], 1, 0, t, q[0], 17);
        }
    }
    geo_uv_box(m, .5); geo_normals(m, 60); save(s, m, id, path, 1);
}

static FILE *g_js; static int g_n;
static void inst(const char *id, const char *glb, double x, double y, double z, double yaw, const char *more) { fprintf(g_js, "%s\n  {\"id\":\"%s_%03d\",\"glb\":\"%s\",\"pos\":[%.3f,%.3f,%.3f],\"yaw\":%.1f%s}", g_n ? "," : "", id, g_n, glb, x, y, z, yaw, more); g_n++; }
int main(int argc, char **argv) {
    if (argc != 2) { fprintf(stderr, "usage: standin <folder>\n"); return 2; }
    char p[1200], id[64], glb[96]; mkdir(argv[1], 0755); snprintf(p, sizeof p, "%s/parts", argv[1]); mkdir(p, 0755); snprintf(p, sizeof p, "%s/people", argv[1]); mkdir(p, 0755);
    snprintf(p, sizeof p, "%s/scene.json", argv[1]); if (!(g_js = fopen(p, "wb"))) die("cannot write the folder");
    textures(); int np = 0; fprintf(g_js, "{\"format\":1,\"title\":\"stand-in block\",\"instances\":[");
    for (int k = 0; k < NKIND; k++) for (int i = 0; i < KQ[k]; i++, np++) {
        snprintf(id, sizeof id, "%s_%02d", KN[k], i); snprintf(glb, sizeof glb, "parts/%s.glb", id); snprintf(p, sizeof p, "%s/%s", argv[1], glb); g_r = (uint64_t)np * 7919 + 1; part(k, i, id, p);
        const double sd = i & 1 ? 1 : -1, row = i / 2;      /* a rua corre em Z, com 8 m de largura; a escada sobe no fim dela */
        if (k == K_HOUSE) inst(id, glb, sd * (8 + 3.5 * (i % 4 > 1)), 0, -38 + row * 5.8, -90 * sd, "");
        else if (k == K_WALL) { inst(id, glb, sd * 4.6, 0, -36 + row * 9, 90, ""); inst(id, glb, sd * 16, 0, -36 + row * 9, 90, ""); }
        else if (k == K_SHED) inst(id, glb, sd * 20, 0, -34 + row * 15, -90 * sd, "");
        else if (k == K_TANK) { inst(id, glb, sd * 17.5, 0, -30 + row * 16, 0, ""); inst(id, glb, sd * 22.5, 0, -26 + row * 16, 0, ""); }
        else if (k == K_CAR) inst(id, glb, sd * 2.6, 0, -24 + i * 13, sd > 0 ? 0 : 180, "");
        else if (k == K_CRATE) { inst(id, glb, sd * 3.7, 0, -33 + row * 14, i * 17, ""); inst(id, glb, sd * 3.6, 0, -31 + row * 14, i * 31, ""); }
        else if (k == K_STAIR) inst(id, glb, (i - 1) * 3, 0, 41, 0, ",\"stair\":true");
        else inst(id, glb, 0, -1, 0, 0, "");
    }
    for (int i = 0; i < 12; i++) {
        snprintf(id, sizeof id, "person_%02d", i); snprintf(glb, sizeof glb, "people/%s.glb", id); snprintf(p, sizeof p, "%s/%s", argv[1], glb); g_r = (uint64_t)i * 104729 + 17; person(id, p);
        inst(id, glb, -1 + i % 3, 0, -35 + i * 6, i * 47 % 360, i % 3 ? ",\"actor\":true,\"clip\":\"walk\"" : ",\"actor\":true,\"clip\":\"idle\"");
    }
    fprintf(g_js, "\n],\"marks\":[\n  {\"id\":\"start\",\"kind\":\"start\",\"pos\":[0,0,-42],\"radius\":1}");
    for (int i = 0; i < 8; i++) fprintf(g_js, ",\n  {\"id\":\"place_%d\",\"kind\":\"place\",\"pos\":[%d,0,%d],\"radius\":1.5}", i + 1, i & 1 ? 1 : -1, -34 + i * 9);
    fprintf(g_js, ",\n  {\"id\":\"goal\",\"kind\":\"goal\",\"pos\":[0,3,43.5],\"radius\":1.5}\n]}\n"); if (fclose(g_js)) die("cannot write scene.json");
    printf("standin: %d parts, 12 people, %d instances, %d distinct textures of %d x %d\n", np, g_n, NTEX, TEX, TEX); return 0;
}
