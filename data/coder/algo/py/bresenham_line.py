"""Reta de Bresenham: so inteiros, todos os octantes, inclui as pontas."""


def line(x0, y0, x1, y1):
    dx, sx, dy, sy = abs(x1 - x0), 1 if x0 < x1 else -1, -abs(y1 - y0), 1 if y0 < y1 else -1
    err = dx + dy
    while True:
        yield x0, y0
        if (x0, y0) == (x1, y1):
            return
        e = 2 * err
        if e >= dy:
            err += dy; x0 += sx
        if e <= dx:
            err += dx; y0 += sy


# --- tests ---
if __name__ == "__main__":
    for x in range(-9, 10):
        for y in range(-9, 10):
            p, m = list(line(3, -2, 3 + x, y - 2)), max(abs(x), abs(y))
            assert p[0] == (3, -2) and p[-1] == (3 + x, y - 2) and len(p) == m + 1
            assert all(max(abs(a[0] - b[0]), abs(a[1] - b[1])) == 1 for a, b in zip(p, p[1:]))
            assert all(2 * abs(x * (b + 2) - y * (a - 3)) <= m for a, b in p)      # a no maximo meio pixel da reta
