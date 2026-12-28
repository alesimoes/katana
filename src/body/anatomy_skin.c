/* ---------- body/anatomy_skin.c: pesos de pele, normais, textura e espelho ----------
 * Pesos por equilibrio de calor (Baran e Popovic, 2007): cada osso aquece os vertices que enxerga por dentro da carne, e o calor se
 * espalha pela superficie: (L + H) w = H p. A visao por dentro do campo impede que o braco puxe o tronco ou um dedo puxe o outro. */
typedef struct { int n; int *start, *nb; float *w; float *area; } AnGraph;
static void an_gfree(AnGraph *g) { free(g->start); free(g->nb); free(g->w); free(g->area); memset(g, 0, sizeof *g); }
/* laplaciano cotangente, com as cotangentes limitadas para o sistema ficar definido positivo */
static int an_graph(const AnV *v, int nv, const int (*t)[3], int nt, AnGraph *g) {
    memset(g, 0, sizeof *g); g->n = nv; g->start = calloc((size_t)nv + 2, sizeof(int)); g->area = calloc((size_t)nv, sizeof(float)); int *cap = calloc((size_t)nv + 1, sizeof(int));
    if (!g->start || !g->area || !cap) { free(cap); return 0; }
    for (int i = 0; i < nt; i++) for (int k = 0; k < 3; k++) cap[t[i][k]] += 2;
    for (int i = 0; i < nv; i++) g->start[i + 1] = g->start[i] + cap[i];
    const int N = g->start[nv]; g->nb = malloc(sizeof(int) * (size_t)(N + 1)); g->w = calloc((size_t)N + 1, sizeof(float)); int *len = calloc((size_t)nv, sizeof(int));
    if (!g->nb || !g->w || !len) { free(cap); free(len); return 0; }
    for (int i = 0; i < nt; i++) {
        const AnV c = an_cross(an_sub(v[t[i][1]], v[t[i][0]]), an_sub(v[t[i][2]], v[t[i][0]])); const double A2 = an_len(c); if (A2 < 1e-16) continue;
        for (int k = 0; k < 3; k++) {
            const int o = t[i][k], a = t[i][(k + 1) % 3], b = t[i][(k + 2) % 3]; g->area[o] += (float)(A2 / 6); const double cot = an_clamp(an_dot(an_sub(v[a], v[o]), an_sub(v[b], v[o])) / A2, .05, 6) * .5;
            for (int s = 0; s < 2; s++) { const int x = s ? b : a, y = s ? a : b; int j = 0; const int q = g->start[x]; while (j < len[x] && g->nb[q + j] != y) j++; if (j == len[x]) { g->nb[q + j] = y; len[x]++; } g->w[q + j] += (float)cot; }
        }
    }
    int m = 0; for (int i = 0; i < nv; i++) { const int q = g->start[i]; g->start[i] = m; for (int j = 0; j < len[i]; j++) { g->nb[m] = g->nb[q + j]; g->w[m++] = g->w[q + j]; } } g->start[nv] = m;
    free(cap); free(len); return 1;
}
static double an_segdist(AnV p, const AnBone *b, AnV *c) { const AnV a = an_f3(b->head), d = an_sub(an_f3(b->tail), a); const double t = an_clamp(an_dot(an_sub(p, a), d) / an_dot(d, d), 0, 1); *c = an_mad(a, d, t); return an_len(an_sub(p, *c)); }
/* fracao do caminho do vertice ao osso que corre por fora da carne */
static double an_outside(const AnField *f, AnV p, AnV c, const uint16_t *idx, int n) { double o = 0; for (int k = 1; k <= 8; k++) { const double e = an_eval_set(f, an_mix(p, c, k / 8.5), idx, n, -1, NULL); if (e > .0012) o += 1. / 8; } return o; }
/* w[nv][nb] para os ossos com use[b] != 0; resolve por gradiente conjugado. mir = vertice espelhado */
static int an_heat(const AnField *f, const AnBody *b, const AnGraph *g, const AnV *v, const uint8_t *use, const int *mirv, float *W) {
    const int nv = g->n, nb = b->nb; int *near = malloc(sizeof(int) * (size_t)nv); float *H = calloc((size_t)nv, sizeof(float)), *P = calloc((size_t)nv * (size_t)nb, sizeof(float)); double *r = malloc(sizeof(double) * (size_t)nv * 5); int ok = 0; uint16_t idx[AN_MAXPRIM];
    if (!near || !H || !P || !r) goto end;
    for (int i = 0; i < nv; i++) {
        double d[AN_MAXBONE], best = 1e9; AnV c;
        double ord[AN_MAXBONE]; for (int j = 0; j < nb; j++) { d[j] = use[j] ? an_segdist(v[i], &b->bone[j], &c) : 1e9; ord[j] = d[j]; }
        /* os ossos mais perto que enxergam o vertice; quem esta tapado paga caro mas nao some */
        for (int j = 0; j < nb; j++) if (ord[j] < 1e8) { double lim = 1e9; for (int k = 0; k < nb; k++) if (d[k] < lim) lim = d[k]; if (ord[j] < lim * 4 + .02) { an_segdist(v[i], &b->bone[j], &c); const int n = an_pick(f, an_mix(v[i], c, .5), d[j] * .5 + .01, idx); d[j] = ord[j] * (1 + 14 * an_outside(f, v[i], c, idx, n)); } }
        for (int j = 0; j < nb; j++) if (d[j] < best) best = d[j];
        double s = 0; for (int j = 0; j < nb; j++) if (d[j] <= best * 1.03 + 1e-6) { P[(size_t)i * nb + j] = 1; s++; }
        for (int j = 0; j < nb; j++) P[(size_t)i * nb + j] /= (float)s;
        /* vertice so com triangulos sem area (a reducao deixa alguns): sem um piso a linha do sistema seria 0 = 0 e o NaN tomaria todos os pesos */
        H[i] = (float)(fmax(g->area[i], 1e-10) * 1.6 / (best * best + 1e-7));
    }
    double *x = r, *q = r + nv, *z = r + 2 * nv, *dir = r + 3 * nv, *D = r + 4 * nv;
    for (int i = 0; i < nv; i++) { D[i] = H[i]; for (int k = g->start[i]; k < g->start[i + 1]; k++) D[i] += g->w[k]; }
    double *res = malloc(sizeof(double) * (size_t)nv); if (!res) goto end;
    for (int j = 0; j < nb; j++) {
        if (!use[j]) continue;
        const int L = (int)strlen(b->bone[j].name); if (L > 2 && !strcmp(b->bone[j].name + L - 2, "_R")) continue;      /* o direito e o espelho do esquerdo */
        double bb = 0, rz = 0; for (int i = 0; i < nv; i++) { x[i] = P[(size_t)i * nb + j]; }
        for (int i = 0; i < nv; i++) { double a = D[i] * x[i]; for (int k = g->start[i]; k < g->start[i + 1]; k++) a -= g->w[k] * x[g->nb[k]]; res[i] = H[i] * P[(size_t)i * nb + j] - a; bb += res[i] * res[i]; z[i] = res[i] / D[i]; dir[i] = z[i]; rz += res[i] * z[i]; }
        const double stop = bb * 1e-9;
        for (int it = 0; it < 400 && bb > stop && bb > 1e-22; it++) {
            double pq = 0; for (int i = 0; i < nv; i++) { double a = D[i] * dir[i]; for (int k = g->start[i]; k < g->start[i + 1]; k++) a -= g->w[k] * dir[g->nb[k]]; q[i] = a; pq += a * dir[i]; }
            if (pq <= 0) break;
            const double al = rz / pq; double nz = 0; bb = 0; for (int i = 0; i < nv; i++) { x[i] += al * dir[i]; res[i] -= al * q[i]; bb += res[i] * res[i]; z[i] = res[i] / D[i]; nz += res[i] * z[i]; }
            const double be = nz / rz; rz = nz; for (int i = 0; i < nv; i++) dir[i] = z[i] + be * dir[i];
        }
        for (int i = 0; i < nv; i++) W[(size_t)i * nb + j] = (float)an_clamp(x[i], 0, 1);
        if (L > 2 && !strcmp(b->bone[j].name + L - 2, "_L")) { char n[24]; snprintf(n, sizeof n, "%s", b->bone[j].name); n[L - 1] = 'R'; const int R = an_bone(b, n); if (R >= 0) for (int i = 0; i < nv; i++) W[(size_t)mirv[i] * nb + R] = W[(size_t)i * nb + j]; }
    }
    free(res); ok = 1;
end:
    free(near); free(H); free(P); free(r); return ok;
}
/* os quatro maiores, normalizados */
static void an_top4(const float *w, int nb, uint16_t *J, float *O) {
    for (int k = 0; k < 4; k++) { J[k] = 0; O[k] = 0; }
    for (int j = 0; j < nb; j++) { float x = w[j]; int q = j; if (x < .004f) continue; for (int k = 0; k < 4; k++) if (x > O[k]) { const float a = O[k]; const int c = J[k]; O[k] = x; J[k] = (uint16_t)q; x = a; q = c; } }
    const float s = O[0] + O[1] + O[2] + O[3]; if (s <= 0) { O[0] = 1; return; }
    for (int k = 0; k < 4; k++) { O[k] /= s; if (O[k] <= 0) J[k] = 0; }
}
/* ---- acumulador da malha final ---- */
static int an_mgrow(AnMesh *m, int nv, int nt) {
    #define AN_R(p, n, s) do { void *q_ = realloc(p, (size_t)(n) * (s) + 16); if (!q_) return 0; p = q_; } while (0)
    AN_R(m->pos, nv, 12); AN_R(m->nrm, nv, 12); AN_R(m->uv, nv, 8); AN_R(m->col, nv, 4); AN_R(m->joint, nv, 8); AN_R(m->weight, nv, 16); AN_R(m->fat, nv, 4); AN_R(m->idx, nt, 12); AN_R(m->part, nt, 1);
    #undef AN_R
    return 1;
}
static void an_free(AnBody *b) { AnMesh *m = &b->mesh; free(m->pos); free(m->nrm); free(m->uv); free(m->col); free(m->joint); free(m->weight); free(m->fat); free(m->idx); free(m->part); memset(m, 0, sizeof *m); }
/* as cores sao escritas em sRGB; o vertice do glTF leva a cor linear */
static uint8_t an_linear(uint8_t s) { const double c = s / 255.; return (uint8_t)(255 * (c <= .04045 ? c / 12.92 : pow((c + .055) / 1.055, 2.4)) + .5); }
/* esfera presa a um osso: olhos. front = direcao da iris */
static int an_addeye(AnBody *b, AnV c, double r, AnV front, int bone, const uint8_t iris[3], double irisr, double slit) {
    AnMesh *m = &b->mesh; enum { U = 16, V = 10 }; const int v0 = m->nv, n = V * U + 2, t = (V - 1) * U * 2 + 2 * U; if (!an_mgrow(m, m->nv + n, m->nt + t)) return 0;
    const AnV w = an_unit(front), u = an_perp(fabs(w.y) > .9 ? an_v(1, 0, 0) : an_v(0, 1, 0), w), s = an_cross(u, w);
    static const double PHI[V] = {.12, .27, .42, .56, .72, .95, 1.25, 1.65, 2.1, 2.6};
    for (int i = 0; i < n; i++) {
        AnV d; double ph = 0, th = 0; if (i == 0) d = w; else if (i == n - 1) { d = an_mul(w, -1); ph = M_PI; } else { ph = PHI[(i - 1) / U]; th = 2 * M_PI * ((i - 1) % U) / U; d = an_add(an_mul(w, cos(ph)), an_mul(an_add(an_mul(s, cos(th)), an_mul(u, sin(th))), sin(ph))); }
        const int k = v0 + i; an_to3(m->pos + 3 * k, an_mad(c, d, r)); an_to3(m->nrm + 3 * k, d); m->uv[2 * k] = (float)(.96 + .035 * sin(ph) * cos(th) * .5); m->uv[2 * k + 1] = (float)(.96 + .035 * sin(ph) * sin(th) * .5);
        const double pr = irisr * (slit > 0 ? an_lerp(slit, .85, fabs(sin(th))) : .42); const uint8_t W[3] = {232, 229, 226}, P[3] = {14, 14, 16}; const uint8_t *q = ph <= pr ? P : ph <= irisr ? iris : W;
        for (int j = 0; j < 3; j++) m->col[4 * k + j] = an_linear(q[j]);
        m->col[4 * k + 3] = 255; for (int j = 0; j < 4; j++) { m->joint[4 * k + j] = j ? 0 : (uint16_t)bone; m->weight[4 * k + j] = j ? 0 : 1; } m->fat[k] = 0;
    }
    uint32_t *q = m->idx + 3 * m->nt; int c0 = 0;
    #define AN_I(i, j) (uint32_t)(v0 + 1 + (i) * U + ((j) % U))
    #define AN_TR(a, b_, c_) do { q[3 * c0] = (a); q[3 * c0 + 1] = (b_); q[3 * c0 + 2] = (c_); c0++; } while (0)
    for (int j = 0; j < U; j++) { AN_TR((uint32_t)v0, AN_I(0, j), AN_I(0, j + 1)); for (int i = 0; i + 1 < V; i++) { AN_TR(AN_I(i, j), AN_I(i + 1, j), AN_I(i + 1, j + 1)); AN_TR(AN_I(i, j), AN_I(i + 1, j + 1), AN_I(i, j + 1)); } AN_TR((uint32_t)(v0 + n - 1), AN_I(V - 1, j + 1), AN_I(V - 1, j)); }
    #undef AN_I
    #undef AN_TR
    /* confere o sentido pela primeira face */
    { const AnV a = an_f3(m->pos + 3 * q[0]), b1 = an_f3(m->pos + 3 * q[1]), c1 = an_f3(m->pos + 3 * q[2]); if (an_dot(an_cross(an_sub(b1, a), an_sub(c1, a)), an_sub(a, c)) < 0) for (int i = 0; i < c0; i++) { const uint32_t x = q[3 * i + 1]; q[3 * i + 1] = q[3 * i + 2]; q[3 * i + 2] = x; } }
    memset(m->part + m->nt, 1, (size_t)c0); m->nv += n; m->nt += c0; return 1;
}
