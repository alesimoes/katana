/* Rasterizacao de triangulo por funcoes de aresta, com regra superior-esquerda (triangulos vizinhos nao repetem nem
 * pulam pixel) e z-buffer. Vertices em ponto fixo 1/16 de pixel; y para baixo. Ordem dos vertices livre. */
#include <stdint.h>

typedef struct { int x, y; float z; } RsVert;                /* x, y em 1/16 de pixel, em modulo ate 2^20 */

static int64_t rs_edge(RsVert a, RsVert b, int64_t x, int64_t y) { return (int64_t)(b.x - a.x) * (y - a.y) - (int64_t)(b.y - a.y) * (x - a.x); }
/* na borda exata, o pixel e do triangulo que tem a aresta em cima ou a esquerda */
static int rs_top_left(RsVert a, RsVert b) { return b.y < a.y || (b.y == a.y && b.x > a.x); }

/* zbuf comeca em +infinito; menor z = mais perto. Devolve quantos pixels gravou */
int raster_triangle(RsVert a, RsVert b, RsVert c, uint32_t color, uint32_t *img, float *zbuf, int w, int h) {
    int64_t area = rs_edge(a, b, c.x, c.y); int n = 0;
    if (!area) return 0;
    if (area < 0) { RsVert t = b; b = c; c = t; area = -area; }
    int x0 = a.x, x1 = a.x, y0 = a.y, y1 = a.y;
    if (b.x < x0) x0 = b.x;
    if (c.x < x0) x0 = c.x;
    if (b.x > x1) x1 = b.x;
    if (c.x > x1) x1 = c.x;
    if (b.y < y0) y0 = b.y;
    if (c.y < y0) y0 = c.y;
    if (b.y > y1) y1 = b.y;
    if (c.y > y1) y1 = c.y;
    x0 = x0 < 0 ? 0 : x0 / 16; y0 = y0 < 0 ? 0 : y0 / 16;
    x1 = x1 < 0 ? -1 : x1 / 16; y1 = y1 < 0 ? -1 : y1 / 16;
    if (x1 >= w) x1 = w - 1;
    if (y1 >= h) y1 = h - 1;
    int ta = rs_top_left(b, c) ? 0 : 1, tb = rs_top_left(c, a) ? 0 : 1, tc = rs_top_left(a, b) ? 0 : 1;
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
        int64_t px = x * 16 + 8, py = y * 16 + 8;            /* centro do pixel */
        int64_t wa = rs_edge(b, c, px, py), wb = rs_edge(c, a, px, py), wc = rs_edge(a, b, px, py);
        if (wa < ta || wb < tb || wc < tc) continue;
        float z = ((float)wa * a.z + (float)wb * b.z + (float)wc * c.z) / (float)area;
        if (z >= zbuf[y * w + x]) continue;
        zbuf[y * w + x] = z; img[y * w + x] = color; n++;
    }
    return n;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
enum { W = 32, H = 32 };
static uint32_t img[W * H]; static float z[W * H];
static void clear(void) { for (int i = 0; i < W * H; i++) { img[i] = 0; z[i] = INFINITY; } }
int main(void) {
    unsigned s = 1;
    for (int t = 0; t < 500; t++) {                          /* leque em volta de um ponto interno: cada pixel uma vez so */
        s = s * 1103515245u + 12345u; RsVert m = {16 + (int)((s >> 8) % 480), 16 + (int)((s >> 18) % 480), 1};
        RsVert q[4] = {{0, 0, 1}, {512, 0, 1}, {512, 512, 1}, {0, 512, 1}}; int n = 0;
        for (int i = 0; i < 4; i++) { clear(); n += t & 1 ? raster_triangle(m, q[i], q[(i + 1) % 4], 1, img, z, W, H) : raster_triangle(q[(i + 1) % 4], q[i], m, 1, img, z, W, H); }
        assert(n == W * H);
    }
    clear(); RsVert a = {0, 0, 5}, b = {512, 0, 5}, c = {0, 512, 5}; int full = raster_triangle(a, b, c, 1, img, z, W, H);
    a.z = b.z = c.z = 9; assert(raster_triangle(a, b, c, 2, img, z, W, H) == 0);            /* atras: nada */
    a.z = b.z = c.z = 1; assert(raster_triangle(a, b, c, 3, img, z, W, H) == full && img[0] == 3);
    clear(); RsVert o = {-4000, -4000, 1}, p = {9000, -4000, 1}, r = {-4000, 9000, 1}; assert(raster_triangle(o, p, r, 1, img, z, W, H) > 0);   /* recorte */
    RsVert out = {-100, -100, 1}, u = {-50, -100, 1}, v = {-100, -50, 1}; assert(!raster_triangle(out, u, v, 1, img, z, W, H));
    puts("ok"); return 0;
}
