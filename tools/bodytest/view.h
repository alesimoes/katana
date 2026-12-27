/* renderizador de conferencia: ortografico, processador, sem dependencia. Uma folha com varias vistas em PPM */
typedef struct { double yaw, cx, cy, cz, half; } View;      /* yaw em graus: 0 = de frente; meia altura em metros */
static void view_sheet(const AnBody *b, const View *vw, int nv, int W, int H, int mode, const char *path) {
    const AnMesh *m = &b->mesh; uint8_t *im = malloc((size_t)W * nv * H * 3); float *zb = malloc(sizeof(float) * (size_t)W * H);
    for (int v = 0; v < nv; v++) {
        const double a = vw[v].yaw * M_PI / 180, ca = cos(a), sa = sin(a), k = H / 2. / vw[v].half;
        for (int i = 0; i < W * H; i++) zb[i] = -1e9f;
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { uint8_t *q = im + 3 * ((size_t)y * W * nv + v * W + x); q[0] = 58; q[1] = 62; q[2] = 70; }
        for (int t = 0; t < m->nt; t++) {
            double X[3], Y[3], Z[3]; const uint32_t *ix = m->idx + 3 * t;
            for (int j = 0; j < 3; j++) { const float *p = m->pos + 3 * ix[j]; const double px = p[0] - vw[v].cx, pz = p[2] - vw[v].cz; X[j] = W / 2. + (px * ca - pz * sa) * k; Z[j] = px * sa + pz * ca; Y[j] = H / 2. - (p[1] - vw[v].cy) * k; }
            const double A = (X[1] - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (Y[1] - Y[0]); if (A >= 0) continue;      /* so a frente (anti-horario em Y para cima) */
            int x0 = (int)floor(fmin(X[0], fmin(X[1], X[2]))), x1 = (int)ceil(fmax(X[0], fmax(X[1], X[2]))), y0 = (int)floor(fmin(Y[0], fmin(Y[1], Y[2]))), y1 = (int)ceil(fmax(Y[0], fmax(Y[1], Y[2])));
            if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 >= W) x1 = W - 1; if (y1 >= H) y1 = H - 1;
            for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
                const double px = x + .5, py = y + .5, w0 = ((X[1] - px) * (Y[2] - py) - (X[2] - px) * (Y[1] - py)) / A, w1 = ((X[2] - px) * (Y[0] - py) - (X[0] - px) * (Y[2] - py)) / A, w2 = 1 - w0 - w1; if (w0 < 0 || w1 < 0 || w2 < 0) continue;
                const float z = (float)(w0 * Z[0] + w1 * Z[1] + w2 * Z[2]); if (z <= zb[y * W + x]) continue; zb[y * W + x] = z;
                const double w[3] = {w0, w1, w2}; double n[3] = {0, 0, 0}, c[3] = {0, 0, 0};
                for (int j = 0; j < 3; j++) for (int e = 0; e < 3; e++) { n[e] += w[j] * m->nrm[3 * ix[j] + e]; c[e] += w[j] * m->col[4 * ix[j] + e] / 255.; }
                if (mode == 1) { c[0] = c[1] = c[2] = 0; for (int j = 0; j < 3; j++) for (int e = 0; e < 4; e++) { const unsigned q = m->joint[4 * ix[j] + e] * 2654435761u; const double ww = w[j] * m->weight[4 * ix[j] + e]; c[0] += ww * ((q >> 24 & 255) / 255.); c[1] += ww * ((q >> 16 & 255) / 255.); c[2] += ww * ((q >> 8 & 255) / 255.); } }
                const double nx = n[0] * ca - n[2] * sa, ny = n[1], nz = n[0] * sa + n[2] * ca, l = sqrt(nx * nx + ny * ny + nz * nz) + 1e-9;
                double L = .16 + .75 * fmax(0, (-.45 * nx + .55 * ny + .70 * nz) / l) + .25 * fmax(0, (.8 * nx + .1 * ny + .3 * nz) / l);
                if (mode == 2) { const double e = fmin(w0, fmin(w1, w2)); if (e < .06) L *= .35; }
                uint8_t *q = im + 3 * ((size_t)y * W * nv + v * W + x); for (int e = 0; e < 3; e++) q[e] = (uint8_t)(255 * pow(fmin(1, c[e] * L * 1.25), 1 / 2.2));
            }
        }
    }
    FILE *f = fopen(path, "wb"); if (f) { fprintf(f, "P6\n%d %d\n255\n", W * nv, H); fwrite(im, 3, (size_t)W * nv * H, f); fclose(f); } free(im); free(zb);
}
