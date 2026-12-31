/* ---------- body/wear_swing.c: ossos de pano: correntes na capa e em volta da saia, para o pano balancar em vez de esticar com as pernas (docs/body/wardrobe.md) ----------
 * A capa ganha quatro correntes nas costas, presas ao peito; a saia, oito em volta, presas a bacia. Cada ponto do pano segue as duas correntes mais perto
 * dele. Parado, nada muda: os ossos nascem em cima do pano ja caido. Quem as move e studio/motion/swing.c, que grava o balanco em cada movimento. */
enum { WG_CC = 4, WG_CL = 4, WG_SC = 8, WG_SL = 3 };      /* colunas e elos: capa, saia */
static int wg_long(const WrPart *s) { return !strcmp(s->type, "cloth") && s->v[WP_leg] <= 0 && s->v[WP_hem] >= 2.05 && !wr_hard(s->mat); }      /* so saia abaixo do joelho; a mais curta segue as coxas: simulada, a calca atravessava */
/* poe os ossos no fim da lista, ainda sem lugar certo; devolve quantos ossos ha */
static int wg_bones(HuBone *B, int nb, const WrList *l) {
    int cape = 0, skirt = 0; for (int i = 0; i < l->n; i++) for (int k = 0; k < l->v[i].n; k++) { cape |= !strcmp(l->v[i].p[k].type, "cape"); skirt |= wg_long(&l->v[i].p[k]); }
    for (int z = 0; z < 2; z++) { if (!(z ? skirt : cape)) continue; int up = 0; for (int i = 0; i < nb; i++) if (!strcmp(B[i].name, z ? "pelvis" : "chest")) up = i; const int nc = z ? WG_SC : WG_CC, nl = z ? WG_SL : WG_CL;
        for (int c = 0; c < nc; c++) for (int e = 0; e < nl; e++) { if (nb >= HU_NB) return nb; HuBone *o = B + nb; memset(o, 0, sizeof *o); snprintf(o->name, sizeof o->name, "%s_%d_%d", z ? "skirt" : "cape", c, e); snprintf(o->role, sizeof o->role, "cloth"); o->parent = e ? nb - 1 : up; o->src = -1; o->a = B[up].a; o->b = bv_add(o->a, bv(0, -.1, 0)); o->m = bm_trs(o->a, bq(1, 0, 0, 0), bv(1, 1, 1)); nb++; } }
    return nb;
}
typedef struct { double top, end, cz; int skirt, nc, nl; double half[33]; } WgMap;      /* half: meia largura da capa por altura */
static void wg_at(const WgMap *g, BdV p, double *c, double *t) {      /* coluna e elo de um ponto, em numero quebrado */
    *t = (g->top - p.y) / fmax(g->top - g->end, .05) * g->nl; if (g->skirt) { double a = atan2(p.x, p.z - g->cz) / (2 * BD_PI); if (a < 0) a += 1; *c = a * g->nc; return; }
    const double q = bd_clamp(*t / g->nl, 0, 1) * 32; const int i = (int)fmin(q, 31); const double h = g->half[i] + (g->half[i + 1] - g->half[i]) * (q - i); *c = bd_clamp((p.x / fmax(h, .05) + 1) / 2, 0, 1) * (g->nc - 1);
}
/* depois de tudo vestido: os ossos vao para cima do pano, e o pano passa a segui-los */
static void wr_swing(WrBody *b, HuBone *B, WrSuit *S) {
    for (int z = 0; z < 2; z++) {
        int first = -1; for (int i = 0; i < b->nb && first < 0; i++) if (!strcmp(B[i].name, z ? "skirt_0_0" : "cape_0_0")) first = i; if (first < 0) continue;
        WgMap g; memset(&g, 0, sizeof g); g.skirt = z; g.nc = z ? WG_SC : WG_CC; g.nl = z ? WG_SL : WG_CL; const WrMesh *big = NULL; double low = 9; for (int i = 0; i < S->n; i++) { const WrDone *d = S->d + i; if (!d->m || (z ? !wg_long(d->s) : strcmp(d->s->type, "cape") != 0)) continue; double y = 9; for (int v = 0; v < d->m->n; v++) y = fmin(y, d->m->p[v].y); if (y < low) { low = y; big = d->m; } } if (!big) continue;
        g.top = z ? b->crotch + .10 : b->arm[0][0].y - .10; g.end = low; g.cz = wr_zc(b, b->crotch + .1); if (g.end > g.top - .15) continue;
        if (!z) { for (int i = 0; i < 33; i++) { const double y = g.top + (g.end - g.top) * i / 32; for (int v = 0; v < big->n; v++) if (fabs(big->p[v].y - y) < .03) g.half[i] = fmax(g.half[i], fabs(big->p[v].x)); } for (int i = 1; i < 33; i++) if (g.half[i] < .05) g.half[i] = g.half[i - 1]; }
        /* cada no fica no meio do pano que esta perto dele */
        BdV P[WG_SC][WG_CL + 1]; for (int c = 0; c < g.nc; c++) for (int e = 0; e <= g.nl; e++) { BdV q = bv(0, 0, 0); double w = 0; for (int v = 0; v < big->n; v++) { double cc, t; wg_at(&g, big->p[v], &cc, &t); double dc = fabs(cc - c); if (z) dc = fmin(dc, g.nc - dc); const double k = exp(-pow(dc / .22, 2) - pow((t - e) / .10, 2)); if (k > 1e-4) { q = bv_mad(q, big->p[v], k); w += k; } } if (w > 1e-3) q = bv_mul(q, 1 / w); else { const double a = 2 * BD_PI * c / g.nc; q = e ? P[c][e - 1] : z ? bv(.16 * sin(a), 0, g.cz + .13 * cos(a)) : bv(g.half[0] * (2. * c / (g.nc - 1) - 1), 0, g.cz - .15); } q.y = g.top + (g.end - g.top) * e / g.nl; P[c][e] = q; }
        for (int c = 0; c < g.nc; c++) for (int e = 0; e < g.nl; e++) { HuBone *o = B + first + c * g.nl + e; o->a = P[c][e]; o->b = P[c][e + 1]; o->m = hu_axes(o->a, o->b, 0); }
        for (int i = 0; i < S->n; i++) {
            WrDone *d = S->d + i; if (!d->m || (z ? !wg_long(d->s) : strcmp(d->s->type, "cape") != 0)) continue;
            for (int v = 0; v < d->m->n; v++) {
                float *w = wm_w(d->m, v); double cc, t; wg_at(&g, d->m->p[v], &cc, &t); if (z && wr_grp(b, w, WR_ARMS) > .3) continue; const double in = bd_smooth(0, 1.05, t); if (in <= 0) continue; for (int q = 0; q < b->nb; q++) w[q] *= (float)(1 - in);
                const int c0 = (int)floor(cc), c1 = z ? (c0 + 1) % g.nc : c0 + 1 < g.nc ? c0 + 1 : c0; const double f = bd_smooth(.1, .9, cc - c0), u = bd_clamp(t - .5, 0, g.nl - 1); const int e0 = (int)fmin(u, g.nl - 1), e1 = e0 + 1 < g.nl ? e0 + 1 : e0; const double h = bd_smooth(.1, .9, u - e0);
                w[first + (c0 % g.nc) * g.nl + e0] += (float)(in * (1 - f) * (1 - h)); w[first + (c0 % g.nc) * g.nl + e1] += (float)(in * (1 - f) * h); w[first + c1 * g.nl + e0] += (float)(in * f * (1 - h)); w[first + c1 * g.nl + e1] += (float)(in * f * h);
            }
        }
    }
}
