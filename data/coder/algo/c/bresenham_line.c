/* Reta de Bresenham: so inteiros, todos os octantes, inclui as duas pontas. */
#include <stdlib.h>

void line(int x0, int y0, int x1, int y1, void (*plot)(int x, int y, void *u), void *u) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1, err = dx + dy;
    for (;;) {
        plot(x0, y0, u);
        if (x0 == x1 && y0 == y1) return;
        int e = 2 * err;
        if (e >= dy) { err += dy; x0 += sx; }
        if (e <= dx) { err += dx; y0 += sy; }
    }
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
typedef struct { int x0, y0, x1, y1, n, px, py; } S;
static void see(int x, int y, void *u) {
    S *s = u; if (!s->n) assert(x == s->x0 && y == s->y0); else assert(abs(x - s->px) <= 1 && abs(y - s->py) <= 1);
    int dx = s->x1 - s->x0, dy = s->y1 - s->y0, m = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
    assert(2 * abs(dx * (y - s->y0) - dy * (x - s->x0)) <= m);         /* a no maximo meio pixel da reta */
    s->n++; s->px = x; s->py = y;
}
int main(void) {
    for (int x = -9; x <= 9; x++) for (int y = -9; y <= 9; y++) {
        S s = {3, -2, 3 + x, -2 + y, 0, 0, 0}; line(s.x0, s.y0, s.x1, s.y1, see, &s);
        assert(s.px == s.x1 && s.py == s.y1 && s.n == 1 + (abs(x) > abs(y) ? abs(x) : abs(y)));
    }
    puts("ok"); return 0;
}
