/* ---------- studio/fivem/ped.c: pessoa inteira (.ydd .yft .ytd .ymt), roupa e armadura do ped freemode, objetos presos no corpo ----------
 * A pessoa e cortada em pecas (cabeca, bracos, calca...), uma por componente do jogo; cada peca e um desenho dentro de um dicionario.
 * Na pessoa propria todas ficam num .ydd e as texturas num .ytd; na roupa do freemode cada peca tem seu .ydd, com relevo e brilho dentro,
 * e um .ytd por variacao de cor. */
static int fv_isname(const char *s); static int fv_end(FvSay *s, const char *next); static int fv_beside(const char *glb, const char *tail, char *o, size_t cap);      /* cmd.c */
#define PD_SKIN (-2)
#define PD_PROP 100      /* + lugar do corpo */
#define PD_BUDGET 64000      /* triangulos de uma pessoa vestida, com cabelo */
#define PD_WEAR 18000        /* de uma peca de roupa */
typedef struct { const char *slot, *sex, *only, *bone, *fit, *label; int two; } PdOpt;
typedef struct { int slot; char key[16]; FvSrc g; FvLod lod[4], far[4]; FvUse *u; FvTexs tx; int main; long tris; } PdPart;
static const struct { const char *k; int v; const char *of; } PD_SLOT[] = {{"head", 0, "head"}, {"berd", 1, "mask"}, {"hair", 2, "hair"}, {"uppr", 3, "arms and torso"}, {"lowr", 4, "legs"}, {"hand", 5, "bag"}, {"feet", 6, "shoes"}, {"teef", 7, "scarf, chain"}, {"accs", 8, "undershirt"}, {"task", 9, "armour, vest"}, {"decl", 10, "decal"}, {"jbib", 11, "top"},
    {"p_head", PD_PROP, "hat, helmet"}, {"p_eyes", PD_PROP + 1, "glasses"}, {"p_ears", PD_PROP + 2, "earring"}, {"p_lwrist", PD_PROP + 6, "left wrist"}, {"p_rwrist", PD_PROP + 7, "right wrist"}};
#define PD_NSLOT ((int)(sizeof PD_SLOT / sizeof *PD_SLOT))
static int pd_slot(const char *k) { for (int i = 0; i < PD_NSLOT; i++) if (!strcmp(PD_SLOT[i].k, k)) return PD_SLOT[i].v; return -1; }
static const char *pd_key(int v) { for (int i = 0; i < PD_NSLOT; i++) if (PD_SLOT[i].v == v) return PD_SLOT[i].k; return "?"; }
/* a peca pelo nome do material ou da malha; a palavra tem de comecar ali. -1 = o nome nao diz */
static int pd_class(const char *name) {
    static const struct { const char *w; int v; } W[] = {{"hair", 2}, {"ponytail", 2}, {"eyebrow", 0}, {"eyelash", 0}, {"brow", 0}, {"lash", 0}, {"beard", 0}, {"moustache", 0}, {"eye", 0}, {"teeth", 0}, {"tooth", 0}, {"tongue", 0}, {"mouth", 0}, {"gum", 0}, {"cornea", 0}, {"cape", 11}, {"helm", PD_PROP}, {"hat", PD_PROP}, {"beret", PD_PROP}, {"cap", PD_PROP}, {"beanie", PD_PROP}, {"crown", PD_PROP}, {"circlet", PD_PROP}, {"hoodie", 11}, {"hood", 1}, {"coif", 1}, {"glasses", PD_PROP + 1}, {"goggles", PD_PROP + 1}, {"earring", PD_PROP + 2},
        {"shoe", 6}, {"boot", 6}, {"sneaker", 6}, {"sandal", 6}, {"sock", 6}, {"heel", 6}, {"jean", 4}, {"pant", 4}, {"trouser", 4}, {"chino", 4}, {"legging", 4}, {"shorts", 4}, {"skirt", 4}, {"greave", 4}, {"hose", 4}, {"breeches", 4}, {"greave", 4}, {"sabaton", 6}, {"pauldron", 9}, {"armor", 9}, {"armour", 9}, {"kevlar", 9}, {"cuirass", 9}, {"breastplate", 9}, {"plate", 9}, {"backpack", 5}, {"bag", 5}, {"mask", 1}, {"balaclava", 1}, {"scarf", 7}, {"necklace", 7}, {"undershirt", 8},
        {"tee", 11}, {"tshirt", 11}, {"shirt", 11}, {"top", 11}, {"jacket", 11}, {"coat", 11}, {"hoodie", 11}, {"sweater", 11}, {"blouse", 11}, {"long_sleeve", 11}, {"sleeve", 11}, {"overall", 11}, {"under", 11}, {"tunic", 11}, {"cloak", 11}, {"robe", 11}, {"surcoat", 11}, {"gambeson", 11}, {"hauberk", 11}, {"cardigan", 11}, {"poncho", 11}, {"apron", 11}, {"belt", 11}, {"bracer", 11}, {"glove", 11}, {"gauntlet", 11}, {"armguard", 11}, {"dress", 11}, {"suit", 11}, {"vest", 11}, {"skin", PD_SKIN}, {"body", PD_SKIN}, {"face", PD_SKIN}};
    for (size_t i = 0; i < sizeof W / sizeof *W; i++) for (const char *p = name; *p; p++) if ((p == name || !isalpha((unsigned char)p[-1])) && !strncasecmp(p, W[i].w, strlen(W[i].w))) return W[i].v; return -1;
}
static int pd_region(int bone) { const char *n = FK_GTA[bone].n; if (strstr(n, "Head") || strstr(n, "Neck") || !strncmp(n, "FB_", 3) || !strncmp(n, "FACIAL", 6)) return 0; if (strstr(n, "Foot") || strstr(n, "Toe")) return 6; return strstr(n, "Thigh") || strstr(n, "Calf") ? 4 : 11; }
static int pd_named(const char *list, const char *a, const char *b) {      /* a ou b contem uma das palavras da lista separada por virgula */
    char w[80]; while (*list) { size_t n = strcspn(list, ","); if (n && n < sizeof w) { memcpy(w, list, n); w[n] = 0; if (strcasestr(a, w) || strcasestr(b, w)) return 1; } list += n; if (*list) list++; } return 0;
}
static void pd_drop(PdPart *p, int n) { for (int i = 0; i < n; i++) { for (int L = 0; L < 4; L++) { fdl_free(&p[i].lod[L]); fdl_free(&p[i].far[L]); } free(p[i].g.p); free(p[i].g.m); free(p[i].u); ft_free(&p[i].tx); } free(p); }
static void pd_rename(PdPart *p, char *field, size_t off, const char *to) {      /* a textura principal com o nome que o jogo procura */
    char old[64]; snprintf(old, sizeof old, "%s", field); const int t = old[0] ? ft_find(&p->tx, old) : -1; if (t < 0) return; snprintf(p->tx.t[t].name, 64, "%s", to); for (int m = 0; m < p->g.nm; m++) { char *f = (char *)&p->u[m] + off; if (!strcmp(f, old)) snprintf(f, 64, "%s", to); }
}
static void pd_cap(FvTexs *t) { for (int i = 0; i < t->n; i++) { FvTex *x = &t->t[i]; const int max = x->linear ? 1024 : 2048; int w = x->w, h = x->h; while (w > max || h > max) { w /= 2; h /= 2; } if (w == x->w && h == x->h) continue; if (w < 4) w = 4; if (h < 4) h = 4; uint8_t *p = malloc((size_t)w * (size_t)h * 4); if (!p) abort(); ft_scale(x->px, x->w, x->h, p, w, h, x->linear); free(x->px); x->px = p; x->w = w; x->h = h; } }
/* corta o modelo em pecas. ped: a pessoa inteira; senao so roupa. at: lugar de cada osso na lista do arquivo; one: tudo preso nesse osso */
static PdPart *pd_parts(SkSrc *S, int ped, const PdOpt *q, int slot, int one, const int *at, int *np, FvSay *s) {
    const FvSrc *g = &S->g; int *base = malloc(((size_t)g->np + 1) * sizeof *base), **tri = calloc((size_t)g->np + 1, sizeof *tri); uint8_t (**w)[8] = calloc((size_t)g->np + 1, sizeof *w); if (!base || !tri || !w) abort(); GeoMesh *near = NULL; GeoBvh *bvh = NULL; int *cls = NULL; StB left = {0}; PdPart *P = calloc((size_t)PD_NSLOT, sizeof *P); if (!P) abort(); *np = 0;
    for (int i = 0; i < g->np; i++) {
        if (g->p[i].level) {      /* copia para longe: cada triangulo vai com a peca da malha de perto que esta ali; o material dela e um so para varias */
            const FvPrim *p = &g->p[i]; if (!near) { near = geo_new(); int n = 0; for (int j = 0; j < i; j++) n += (int)(g->p[j].ni / 3); cls = malloc(((size_t)n + 1) * sizeof *cls); if (!cls) abort(); for (int j = 0; j < i; j++) { if (!tri[j]) continue; const FvPrim *o = &g->p[j]; const int b = near->nv; for (uint32_t v = 0; v < o->nv; v++) geo_vert(near, (GV3){o->v[v].p[0], o->v[v].p[1], o->v[v].p[2]}); for (uint32_t t = 0; t < o->ni / 3; t++) { cls[near->nt] = tri[j][t]; geo_tri(near, b + (int)o->ix[3 * t], b + (int)o->ix[3 * t + 1], b + (int)o->ix[3 * t + 2], 0); } } bvh = near->nt ? geo_bvh(near) : NULL; }
            if (!bvh) continue; w[i] = malloc(((size_t)p->nv + 1) * 8); tri[i] = malloc(((size_t)p->ni / 3 + 1) * sizeof **tri); if (!w[i] || !tri[i]) abort(); for (uint32_t v = 0; v < p->nv; v++) sk_pack(S, i, v, at, one, w[i][v]);
            for (uint32_t t = 0; t < p->ni / 3; t++) { GV3 q = {0, 0, 0}; for (int e = 0; e < 3; e++) { const float *x = p->v[p->ix[3 * t + (uint32_t)e]].p; q.x += x[0] / 3.; q.y += x[1] / 3.; q.z += x[2] / 3.; } GeoHit h; tri[i][t] = geo_nearest(bvh, q, 0, &h) >= 0 ? cls[h.tri] : 11; } continue;
        }
        const FvPrim *p = &g->p[i]; const char *mn = g->m[p->mat].name, *no = S->m.n[p->node].name; int c = pd_class(mn), in = 1; if (c == -1) c = pd_class(no); const int skin = c == PD_SKIN || c == 0 || c == 2;
        if (q->only) in = pd_named(q->only, mn, no); else if (!ped && skin && S->skinned) in = 0; if (!in) { if (!strstr(left.p ? left.p : "", mn)) sb_f(&left, " %s", mn); continue; } if (ped && c >= PD_PROP) c = 0; if (slot >= 0) c = slot;
        w[i] = malloc(((size_t)p->nv + 1) * 8); tri[i] = malloc(((size_t)p->ni / 3 + 1) * sizeof **tri); uint8_t *top = malloc((size_t)p->nv + 1); if (!w[i] || !tri[i] || !top) abort(); for (uint32_t v = 0; v < p->nv; v++) top[v] = (uint8_t)sk_pack(S, i, v, at, one, w[i][v]);
        for (uint32_t t = 0; t < p->ni / 3; t++) { int k = c; if (k < 0) { int n0 = 0, r[3]; for (int e = 0; e < 3; e++) n0 += !(r[e] = pd_region(top[p->ix[3 * t + (uint32_t)e]])); const int hd = n0 > 1; k = c == PD_SKIN ? hd ? 0 : 3 : hd ? ped ? 0 : 11 : r[0] ? r[0] : 11;      /* so roupa: a gola presa no pescoco nao e uma cabeca nova */ } tri[i][t] = k; } free(top);
    }
    geo_bvh_free(bvh); if (near) geo_free(near); free(cls);
    if (left.n) fv_say(s, 0, "left out (not clothing; --only takes names):%s", left.p); free(left.p);
    for (int z = 0; z < PD_NSLOT; z++) {
        const int sl = PD_SLOT[z].v; PdPart *o = &P[*np]; o->g = *g; o->g.np = 0; o->g.p = calloc((size_t)g->np + 1, sizeof *o->g.p); o->g.m = malloc(((size_t)g->nm + 1) * sizeof *o->g.m); double *area = calloc((size_t)g->nm + 1, sizeof *area); if (!o->g.p || !o->g.m || !area) abort(); memcpy(o->g.m, g->m, (size_t)g->nm * sizeof *g->m); memset(&o->tx, 0, sizeof o->tx);
        for (int m = 0; m < g->nm; m++) {
            FvGeo *e = NULL; uint32_t need = 0; for (int i = 0; i < g->np; i++) if (tri[i] && g->p[i].mat == m) for (uint32_t t = 0; t < g->p[i].ni / 3; t++) need += tri[i][t] == sl ? 3 : 0; if (!need) continue; 
            for (int i = 0; i < g->np; i++) {
                const FvPrim *p = &g->p[i]; if (!tri[i] || p->mat != m) continue; int any = 0; for (uint32_t t = 0; t < p->ni / 3 && !any; t++) any = tri[i][t] == sl; if (!any) continue; o->g.p[o->g.np++] = *p; const size_t tn = ((size_t)p->nv + 1) * 4; uint32_t *to = malloc(tn); if (!to) abort();
                memset(to, 255, tn);
                    for (uint32_t t = 0; t < p->ni / 3; t++) { if (tri[i][t] != sl) continue; if (!e || e->nv + 3 > 65535) { e = fdl_new(p->level ? &o->far[p->level - 1] : &o->lod[0], m, 0, 65535, need); e->w = malloc(65536 * sizeof *e->w); if (!e->w) abort(); memset(to, 255, tn); }
                        const FvVx *a = p->v; const uint32_t *x = p->ix + 3 * t; float u[3], v[3], n[3]; for (int k = 0; k < 3; k++) { u[k] = a[x[1]].p[k] - a[x[0]].p[k]; v[k] = a[x[2]].p[k] - a[x[0]].p[k]; } f3_cross(u, v, n); if (!p->level) area[m] += sqrtf(f3_dot(n, n));
                        for (int c = 0; c < 3; c++) { const uint32_t j = x[c]; if (to[j] == UINT32_MAX) { to[j] = e->nv; e->v[e->nv] = p->v[j]; memcpy(e->w[e->nv], w[i][j], 8); e->bone[e->nv++] = 0; } e->ix[e->ni++] = to[j]; } need -= 3; o->tris += !p->level; }
                free(to);
            }
        }
        if (!o->tris) { free(o->g.p); free(o->g.m); free(area); memset(o, 0, sizeof *o); continue; }
        o->slot = sl; snprintf(o->key, sizeof o->key, "%s", PD_SLOT[z].k); for (int m = 1; m < g->nm; m++) if (area[m] > area[o->main]) o->main = m; free(area); (*np)++;
        if (sl >= PD_PROP) for (int i = 0; i < o->lod[0].n; i++) { FvGeo *e = &o->lod[0].g[i]; const int a = sl - PD_PROP, b = a == 6 ? fk_gta("SKEL_L_Hand") : a == 7 ? fk_gta("SKEL_R_Hand") : fk_gta("SKEL_Head"); const FvXf *x = &S->pose.w[b]; for (uint32_t v = 0; v < e->nv; v++) { fx_inv(x, e->v[v].p, e->v[v].p); fx_inv_dir(x, e->v[v].n, e->v[v].n); fx_inv_dir(x, e->v[v].t, e->v[v].t); } free(e->w); e->w = NULL; }
        for (int m = 0; m < g->nm; m++) if (strncmp(o->g.m[m].sh, "ped", 3) || !fh_find(o->g.m[m].sh)) snprintf(o->g.m[m].sh, sizeof o->g.m[m].sh, "%s", o->g.m[m].cut ? "ped_default_cutout" : o->g.m[m].blend ? "ped_alpha" : "ped");
        o->u = calloc((size_t)g->nm + 1, sizeof *o->u); if (!o->u) abort(); fh_uses(&o->g, o->key, 0, NULL, o->u, &o->tx, s); char t[64]; FvUse *u = &o->u[o->main];
        snprintf(t, sizeof t, sl >= PD_PROP ? "%s_diff_000_a" : "%s_diff_000_a_uni", o->key); pd_rename(o, u->diff, offsetof(FvUse, diff), t); snprintf(t, sizeof t, "%s_normal_000", o->key); pd_rename(o, u->bump, offsetof(FvUse, bump), t); snprintf(t, sizeof t, "%s_spec_000", o->key); pd_rename(o, u->spec, offsetof(FvUse, spec), t); pd_cap(&o->tx);
    }
    for (int i = 0; i < g->np; i++) { free(tri[i]); free(w[i]); } free(tri); free(w); free(base); return P;
}
static void pd_same(const FvLod *a, FvLod *o) {
    memset(o, 0, sizeof *o); for (int i = 0; i < a->n; i++) { const FvGeo *g = &a->g[i]; FvGeo *e = sl_new(o, g->mat, g->nv, g->ni, g->w != NULL); e->use = g->use; e->nv = g->nv; e->ni = g->ni; memcpy(e->v, g->v, g->nv * sizeof *g->v); memcpy(e->bone, g->bone, g->nv); if (g->w) memcpy(e->w, g->w, (size_t)g->nv * 8); memcpy(e->ix, g->ix, g->ni * sizeof *g->ix); }
}
/* as copias que vieram com o modelo tomam o lugar das feitas aqui: a malha daqui e reduzida sem nova textura, e numa figura assada, cortada em milhares de
 * recortes, a mao sumia e o resto nao descia de peso. So entra a que e mais leve que a de antes; a ultima vale ate o fim. Uma peca que ela nao tem fica com a daqui */
static void pd_levels(PdPart *P, int np, int back) {
    long prev = 0; int k = 1; for (int i = 0; i < np; i++) prev += sl_tris(&P[i].lod[0]);
    for (int c = 0; c < 4 && k < 4; c++) {
        long n = 0; for (int i = 0; i < np; i++) n += sl_tris(&P[i].far[c]); if (!n || n > .75 * (double)prev) continue; prev = n;
        FvLod (*t)[4] = calloc((size_t)np + 1, sizeof *t), **l = malloc(((size_t)np + 1) * sizeof *l); if (!t || !l) abort(); for (int i = 0; i < np; i++) { l[i] = t[i]; t[i][0] = P[i].far[c]; memset(&P[i].far[c], 0, sizeof P[i].far[c]); } if (back) sl_inside(l, np, n / 8);
        for (int i = 0; i < np; i++) if (t[i][0].n) { fdl_free(&P[i].lod[k]); P[i].lod[k] = t[i][0]; } free(t); free(l); k++;
    }
    for (; k > 1 && k < 4; k++) for (int i = 0; i < np; i++) { fdl_free(&P[i].lod[k]); pd_same(&P[i].lod[k - 1], &P[i].lod[k]); }
}
/* deixa as pecas juntas com no maximo `total` triangulos, contando o cabelo em faixas, que ja sai no peso certo. A cabeca se ve de perto e conta mais */
static void pd_slim(PdPart *P, int np, long total, int two, int back, FvSay *s) {      /* back: o avesso que se ve de fora ganha triangulos, dentro do mesmo total */
    FvLod *l[PD_NSLOT]; int nm[PD_NSLOT], far = 0; double k[PD_NSLOT]; long fix = 0, was = 0, now = 0, c[4] = {0}; for (int i = 0; i < np; i++) { PdPart *o = &P[i]; l[i] = o->lod; nm[i] = o->g.nm; k[i] = o->slot == 0 ? 1.5 : 1; was += o->tris; for (int g = 0; g < o->lod[0].n; g++) if (sl_cards(&o->lod[0].g[g])) fix += o->lod[0].g[g].ni / 3; }
    const double err = sl_levels(l, nm, k, np, (long)fmax((double)(total - fix), .5 * (double)total) - (back ? total / 8 : 0)); const long in = back && was > 2000 ? sl_inside(l, np, total / 8) : 0; pd_levels(P, np, back); for (int i = 0; i < np; i++) { PdPart *o = &P[i]; const long n0 = o->tris; if (two) for (int L = 0; L < 4; L++) sl_two(&o->lod[L]); o->tris = sl_tris(&o->lod[0]); now += o->tris; far |= o->lod[1].n; if (o->tris < n0) fv_say(s, 0, "%s: %ld triangles became %ld", o->key, n0, o->tris); }
    for (int i = 0; i < np; i++) for (int L = 0; L < 4; L++) c[L] += sl_tris(&P[i].lod[P[i].lod[L].n ? L : 0]); if (in) fv_say(s, 0, "inside: %ld triangles for the back of open plates and cloth that can be seen", in); if (far) fv_say(s, 0, "weight: %ld triangles in the model, %ld in the game, at most %.1f mm from the original, and copies for distance with %ld (from %.0f m), %ld (%.0f m) and %ld (%.0f m)", was, now, 1000 * err, c[1], SL_DIST[0], c[2], SL_DIST[1], c[3], SL_DIST[2]);
}
/* o cabelo de uma pessoa daqui e em curvas e fica num arquivo ao lado (.kgroom): o modulo do cabelo o refaz em triangulos, e ele entra preso na cabeca;
 * o que passa do queixo segue tambem o pescoco e o peito */
static void pd_hair(SkSrc *S, const char *glb, const char *out, FvSay *s) {
    char g[4400], t[4400], sp[4400]; if (!fv_beside(glb, ".kgroom", g, sizeof g)) return; snprintf(t, sizeof t, "%s.hair%d.glb", out, (int)getpid()); snprintf(sp, sizeof sp, "%s.skin%d.png", out, (int)getpid()); const char *const a[] = {"studio", "draw", "--glb", glb, "--groom", g, "--triangles", t, "--paint", sp, NULL}; int rc = 1; char *o = sh_run(a, &rc);
    if (rc || access(t, R_OK)) { const char *e = o ? strstr(o, "error") : NULL; fv_say(s, 1, "the hair is in curves (%s) and did not become triangles, so the person goes without it: %.160s", g, e ? e : "the module studio_gpu, which does it, is off or not in this katana"); free(o); remove(t); remove(sp); return; } free(o);
    { size_t n = 0; char *f = stu_slurp(sp, &n); remove(sp); int k = -1; for (int i = 0; i < S->g.np && k < 0; i++) { const FvMat *m = &S->g.m[S->g.p[i].mat]; if (pd_class(m->name) == PD_SKIN && m->img[0] >= 0 && m->img[0] < S->g.nim) k = m->img[0]; } if (f && k >= 0) { free(S->g.im[k].f); S->g.im[k].f = (uint8_t *)f; S->g.im[k].n = n; } else free(f); }      /* a pele com o comeco dos fios pintado (studio/gpu/paint.c) */
    SkSrc H; FvSay q = {{0}, 0, 0}; const int ok = sk_load(t, &H, &q); remove(t); free(q.out.p); if (!ok) { fv_say(s, 1, "the hair in triangles does not open: the person goes without it"); sk_free(&H); return; }
    int nd[3] = {-1, -1, -1}; static const char *const B[3] = {"SKEL_Head", "SKEL_Neck_1", "SKEL_Spine3"}; for (int i = 0; i < S->m.nn; i++) for (int k = 0; k < 3; k++) if (nd[k] < 0 && S->role[i] == fk_gta(B[k])) nd[k] = i; if (nd[0] < 0) { sk_free(&H); return; } const float hz = S->pose.p[fk_gta(B[0])][2], nz = nd[1] >= 0 ? S->pose.p[fk_gta(B[1])][2] : hz - .1f; long n = 0;
    S->w = realloc(S->w, (size_t)(S->g.np + H.g.np + 1) * sizeof *S->w); if (!S->w) abort();
    for (int i = 0; i < H.g.np; i++) {
        FvPrim *p = &H.g.p[i]; SkW *w = H.w[i]; const int face = pd_class(H.g.m[p->mat].name) == 0; n += p->ni / 3; p->node = nd[0];
        for (uint32_t v = 0; v < p->nv; v++) { const float z = p->v[v].p[2]; float k = face ? 0 : fminf(1, fmaxf(0, (hz + .01f - z) / fmaxf(.05f, hz - nz + .03f))); k = k * k * (3 - 2 * k); const float d = fminf(1, fmaxf(0, (nz - z) / .14f)); memset(&w[v], 0, sizeof w[v]); w[v].j[0] = nd[0]; w[v].w[0] = 1; if (nd[1] < 0 || nd[2] < 0) continue; const float c = .85f * d, b = (1 - c) * .75f * k; w[v].w[0] = 1 - b - c; w[v].j[1] = nd[1]; w[v].w[1] = b; w[v].j[2] = nd[2]; w[v].w[2] = c; }
        }
    uint8_t *face = calloc((size_t)H.g.np + 1, 1); if (!face) abort(); for (int i = 0; i < H.g.np; i++) face[i] = pd_class(H.g.m[H.g.p[i].mat].name) == 0; if (nd[1] >= 0 && nd[2] >= 0) fy_hair(S, &H, face); free(face);      /* o comprido balanca */
    for (int i = 0; i < H.g.np; i++) { S->w[S->g.np + i] = H.w[i]; H.w[i] = NULL; }
    fs_join(&S->g, &H.g, 0); sk_free(&H); fv_say(s, 0, "hair: %ld triangles made from the curves of %s: an inner mass and strips with strands, eyebrows, lashes and beard with the head", n, strrchr(g, '/') ? strrchr(g, '/') + 1 : g);
}
/* as copias para longe ao lado do modelo (<m>_lod1.glb...). Os pesos vem do ponto mais perto da malha inteira, que ja esta com a capa, a saia e o cabelo nos
 * ossos que balancam. Os materiais ganham nome proprio: a imagem das copias e outra, com outra UV */
static void pd_far(SkSrc *S, const char *glb, FvSay *s) {
    SkSrc X[4]; int n = 0, got = 0; double prev = 0; char p[4400]; for (int i = 0; i < S->g.np; i++) prev += S->g.p[i].ni / 3; prev = fmin(prev, PD_BUDGET - PD_BUDGET / 8);      /* a de perto ainda vai descer ate o peso de um jogo */
    while (got < 4 && stu_far(glb, got + 1, p, sizeof p)) { got++; FvSay q = {{0}, 0, 0}; const int ok = sk_load(p, &X[n], &q); free(q.out.p); if (!ok || !X[n].g.np) { fv_say(s, 1, "%s does not open: it is left out", p); sk_free(&X[n]); break; } double t = 0; for (int i = 0; i < X[n].g.np; i++) t += X[n].g.p[i].ni / 3; if (t > .75 * prev) { sk_free(&X[n]); continue; } prev = t; n++; }
    if (!got) { fv_say(s, 1, "no copies for distance beside the model: they are made here from the near one, and hands and face get rough far away (katana studio finish lods <model.glb> <folder/name> makes good ones)"); return; }
    if (!n) return; GeoMesh *m = geo_new(); size_t all = 0; for (int i = 0; i < S->g.np; i++) all += S->g.p[i].nv; int (*of)[2] = malloc((all + 1) * sizeof *of); if (!of) abort(); const int node = S->g.np ? S->g.p[0].node : 0;
    for (int i = 0; i < S->g.np; i++) { const FvPrim *o = &S->g.p[i]; const int b = m->nv; for (uint32_t v = 0; v < o->nv; v++) { of[m->nv][0] = i; of[m->nv][1] = (int)v; geo_vert(m, (GV3){o->v[v].p[0], o->v[v].p[1], o->v[v].p[2]}); } for (uint32_t t = 0; t + 2 < o->ni; t += 3) geo_tri(m, b + (int)o->ix[t], b + (int)o->ix[t + 1], b + (int)o->ix[t + 2], 0); }
    GeoBvh *b = m->nt ? geo_bvh(m) : NULL;
    for (int L = 0; L < n; L++) {
        FvSrc *g = &X[L].g; for (int i = 0; i < g->nm; i++) { char w[64]; snprintf(w, sizeof w, "far%d_%.50s", L + 1, g->m[i].name); memcpy(g->m[i].name, w, sizeof w); }
        for (int i = 0; i < g->np; i++) { FvPrim *o = &g->p[i]; o->node = node; for (uint32_t v = 0; b && v < o->nv; v++) { const GV3 q = {o->v[v].p[0], o->v[v].p[1], o->v[v].p[2]}; GeoHit h; if (geo_nearest(b, q, 0, &h) < 0) continue; int a = m->t[h.tri][0]; for (int e = 1; e < 3; e++) if (gv_dist(m->p[m->t[h.tri][e]], q) < gv_dist(m->p[a], q)) a = m->t[h.tri][e]; X[L].w[i][v] = S->w[of[a][0]][of[a][1]]; } }
        S->w = realloc(S->w, (size_t)(S->g.np + g->np + 1) * sizeof *S->w); if (!S->w) abort(); for (int i = 0; i < g->np; i++) { S->w[S->g.np + i] = X[L].w[i]; X[L].w[i] = NULL; } fs_join(&S->g, g, L + 1); sk_free(&X[L]);
    }
    geo_bvh_free(b); geo_free(m); free(of); fv_say(s, 0, "copies for distance beside the model: %d, %d of them lighter enough than the near one of the game to be used", got, n);
}
/* ---- gravar ---- */
static void pd_inside(FrOut *r, int x0, int sg, const FvTexs *t) {      /* texturas dentro do desenho: os materiais apontam para elas, nao so para o nome */
    if (!t->n) return; const int x1 = r->nx; fr_ptr(r, sg, 8, ft_table(r, t), 0); const int x2 = r->nx;
    for (int i = x0; i < x1; i++) if (r->x[i].off == 0x28 && r->b[r->x[i].b].n == 0x50) for (int j = x1; j < x2; j++) if (r->x[j].off == 0x28 && r->b[r->x[j].b].n == 0x90 && !strcmp((char *)r->b[r->x[i].tb].p, (char *)r->b[r->x[j].tb].p)) { for (int k = x0; k < x1; k++) if (r->x[k].tb == r->x[i].b) r->x[k].tb = r->x[j].b; break; }
}
/* n desenhos num dicionario. k: esqueleto, so no da cabeca; bones: quantos ossos tem a lista; in: texturas que ficam dentro de cada um */
static size_t pd_ydd(const char *path, PdPart *p, char (*name)[32], int n, const FvSkel *k, int bones, int in, char *err, size_t cap) {
    FrOut r = {0}; const int d = fr_new(&r, 0x40, 0), hs = fr_new(&r, 4 * (size_t)n, 0), ls = fr_new(&r, 8 * (size_t)n, 0); FtKey *q = malloc(((size_t)n + 1) * sizeof *q); if (!q) abort(); for (int i = 0; i < n; i++) q[i] = (FtKey){fr_hash(name[i]), i}; qsort(q, (size_t)n, sizeof *q, ft_cmp);
    fr_head(&r, d, 0x40573588); fr_u32(&r, d, 0x18, 1); fr_list(&r, d, 0x20, hs, 0, n); fr_list(&r, d, 0x30, ls, 0, n);
    for (int i = 0; i < n; i++) {
        PdPart *o = &p[q[i].i]; const int x0 = r.nx, w = fr_new(&r, 0xD0, 0); int *use = malloc(((size_t)o->g.nm + 1) * sizeof *use); if (!use) abort(); const int ns = fg_use(&o->g, o->lod, 4, o->u, use); float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f}; for (int L = 0; L < 4; L++) fdl_box(&o->lod[L], lo, hi);      char dn[48];      /* a caixa vale para os quatro niveis: de longe as faixas de cabelo sao mais largas */
        snprintf(dn, sizeof dn, "%s.#dd", name[q[i].i]);
        fr_u32(&r, hs, 4 * (size_t)i, q[i].h); fr_ptr(&r, ls, 8 * (size_t)i, w, 0); fr_head(&r, w, 1079456120); const int sg = fd_shaders(&r, w, &o->g, o->u, use, ns); if (in) pd_inside(&r, x0, sg, &o->tx); if (k && o->slot == 0) fd_skeleton(&r, w, k);
        fd_base(&r, w, lo, hi); fr_u16(&r, w, 0x9A, (unsigned)fd_models(&r, w, o->lod, o->u, &o->g, o->slot >= PD_PROP ? 0 : bones, o->lod[1].n ? SL_DIST : NULL)); fr_ptr(&r, w, 0xA8, fr_str(&r, dn), 0); free(use);
    }
    free(q); const size_t z = fr_save(&r, 165, path, err, cap); fr_free(&r); return z;
}
static size_t pd_yft(const char *path, const char *name, const FvSkel *k, const float *lo, const float *hi, char *err, size_t cap) {      /* so o esqueleto: a malha esta no .ydd; sem corpo fisico */
    FrOut r = {0}; const int f = fr_new(&r, 0x130, 0), d = fr_new(&r, 0x150, 0), bt = fr_new(&r, 0x20 + 48 * (size_t)k->n, 0); fr_head(&r, d, 1079456120); fd_skeleton(&r, d, k); fd_base(&r, d, lo, hi); for (int L = 0; L < 4; L++) fr_f(&r, d, 0x70 + 4 * (size_t)L, 9998); fd_bind(&r, d); fr_ptr(&r, d, 0x130, fr_str(&r, "skel"), 0);
    char pn[80]; snprintf(pn, sizeof pn, "pack:/%s", name); float c[3], e = 0; for (int a = 0; a < 3; a++) { c[a] = (lo[a] + hi[a]) / 2; e += (hi[a] - c[a]) * (hi[a] - c[a]); } fr_head(&r, f, 1079456040); fr_v3(&r, f, 0x20, c); fr_f(&r, f, 0x2C, sqrtf(e)); fr_ptr(&r, f, 0x30, d, 0); fr_u32(&r, f, 0x4C, 0xFFFFFFFFu); fr_ptr(&r, f, 0x58, fr_str(&r, pn), 0);
    fr_u8(&r, bt, 0x10, (unsigned)k->n); fr_u8(&r, bt, 0x11, (unsigned)k->n); fr_u16(&r, bt, 0x12, 1); for (int i = 0; i < k->n; i++) for (int row = 0; row < 3; row++) { const FvXf *w = &k->b[i].w; const float v[4] = {w->r[0][row], w->r[1][row], w->r[2][row], w->t[row]}; for (int a = 0; a < 4; a++) fr_f(&r, bt, 0x20 + 48 * (size_t)i + 16 * (size_t)row + 4 * (size_t)a, v[a]); } fr_ptr(&r, f, 0xA8, bt, 0);
    fr_u32(&r, f, 0xC0, 0xFF00); fr_u32(&r, f, 0xC8, 0xFFFFFFFFu); fr_f(&r, f, 0xD0, 1); fr_f(&r, f, 0xD4, 1); const size_t n = fr_save(&r, 162, path, err, cap); fr_free(&r); return n;
}
/* ---- textos ---- */
static void pd_meta(StB *b, const char *name, int fem, int swing) {      /* swing: ha o .yed dela, com as molas; ele toma o lugar das expressoes do jogo */
    static const struct { const char *k, *m, *f; } T[] = {{"ClipDictionaryName", "move_m@generic", "move_f@generic"}, {"BlendShapeFileName", "null", 0}, {"ExpressionSetName", "expr_set_ambient_male", "expr_set_ambient_female"}, {"ExpressionDictionaryName", "null", 0}, {"ExpressionName", "null", 0}, {"Pedtype", "CIVMALE", "CIVFEMALE"}, {"MovementClipSet", "move_m@generic", "move_f@generic"}, {"StrafeClipSet", "move_ped_strafing", 0}, {"MovementToStrafeClipSet", "move_ped_to_strafe", 0}, {"InjuredStrafeClipSet", "move_strafe_injured", 0},
        {"FullBodyDamageClipSet", "dam_ko", 0}, {"AdditiveDamageClipSet", "dam_ad", 0}, {"DefaultGestureClipSet", "ANIM_GROUP_GESTURE_M_GENERIC", "ANIM_GROUP_GESTURE_F_GENERIC"}, {"FacialClipsetGroupName", "facial_clipset_group_gen_male", "facial_clipset_group_gen_female"}, {"DefaultVisemeClipSet", "ANIM_GROUP_VISEMES_M_LO", "ANIM_GROUP_VISEMES_F_LO"}, {"SidestepClipSet", "CLIP_SET_ID_INVALID", 0}, {"PoseMatcherName", "male", "female"}, {"PoseMatcherProneName", "male_prone", "female_prone"}, {"GetupSetHash", "NMBS_SLOW_GETUPS", 0},
        {"CreatureMetadataName", "null", 0}, {"DecisionMakerName", "DEFAULT", 0}, {"MotionTaskDataSetName", "STANDARD_PED", 0}, {"DefaultTaskDataSetName", "STANDARD_PED", 0}, {"PedCapsuleName", "STANDARD_MALE", "STANDARD_FEMALE"}, {"PedLayoutName", "", 0}, {"PedComponentSetName", "", 0}, {"PedComponentClothName", "", 0}, {"PedIKSettingsName", "", 0}, {"TaskDataName", "", 0}, {"RelationshipGroup", "CIVMALE", "CIVFEMALE"}, {"NavCapabilitiesName", "STANDARD_PED", 0}, {"PerceptionInfo", "DEFAULT_PERCEPTION", 0}, {"DefaultBrawlingStyle", "BS_AI", 0}, {"DefaultUnarmedWeapon", "WEAPON_UNARMED", 0},
        {"Personality", "youngaverageweakman", "youngaverageweakwoman"}, {"CombatInfo", "DEFAULT", 0}, {"VfxInfoName", "VFXPEDINFO_HUMAN_GENERIC", 0}, {"AmbientClipsForFlee", "FLEE", 0}, {"AbilityType", "SAT_NONE", 0}, {"ThermalBehaviour", "TB_WARM", 0}, {"SuperlodType", "SLOD_HUMAN", 0}, {"ScenarioPopStreamingSlot", "SCENARIO_POP_STREAMING_NORMAL", 0}, {"DefaultSpawningPreference", "DSP_NORMAL", 0}};
    static const char *const V[] = {"FUpOffset=0", "RUpOffset=0", "FFrontOffset=0", "RFrontOffset=0.147", "MinActivationImpulse=20", "Stubble=0", "HDDist=3", "TargetingThreatModifier=1", "KilledPerceptionRangeModifer=-1", "Sexiness=", "Age=0", "MaxPassengersInCar=0", "DefaultRemoveRangeMultiplier=1", "AllowCloseSpawning=false", "IsStreamedGfx=false", "AmbulanceShouldRespondTo=true", "CanRideBikeWithNoHelmet=false", "CanSpawnInCar=true", "IsHeadBlendPed=false", "bOnlyBulkyItemVariations=false"};
    sb_f(b, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<CPedModelInfo__InitDataList>\n  <residentTxd>comp_peds_generic</residentTxd>\n  <residentAnims />\n  <InitDatas>\n    <Item>\n      <Name>%s</Name>\n      <PropsName>null</PropsName>\n", name);
    for (size_t i = 0; i < sizeof T / sizeof *T; i++) { const char *v = fem && T[i].f ? T[i].f : T[i].m; if (swing && !strncmp(T[i].k, "Expression", 10)) v = !strcmp(T[i].k, "ExpressionSetName") ? "null" : name; if (v[0]) sb_f(b, "      <%s>%s</%s>\n", T[i].k, v, T[i].k); else sb_f(b, "      <%s />\n", T[i].k); }
    for (size_t i = 0; i < sizeof V / sizeof *V; i++) { const char *e = strchr(V[i], '='); if (e[1]) sb_f(b, "      <%.*s value=\"%s\" />\n", (int)(e - V[i]), V[i], e + 1); else sb_f(b, "      <%.*s />\n", (int)(e - V[i]), V[i]); }
    sb_s(b, "    </Item>\n  </InitDatas>\n  <txdRelationships />\n  <multiTxdRelationships />\n</CPedModelInfo__InitDataList>\n");
}
static void pd_client(StB *b, const char *n) {
    sb_f(b, "-- /%s: the player becomes this person; /%s_npc: one appears in front of the player\nlocal function load(model)\n    RequestModel(model)\n    while not HasModelLoaded(model) do Wait(0) end\nend\n\nRegisterCommand('%s', function()\n    local model = GetHashKey('%s')\n    load(model)\n    SetPlayerModel(PlayerId(), model)\n    SetPedDefaultComponentVariation(PlayerPedId())\n    SetModelAsNoLongerNeeded(model)\nend, false)\n\n", n, n, n, n);
    sb_f(b, "RegisterCommand('%s_npc', function()\n    local model = GetHashKey('%s')\n    load(model)\n    local p = GetOffsetFromEntityInWorldCoords(PlayerPedId(), 0.0, 2.0, 0.0)\n    local ped = CreatePed(4, model, p.x, p.y, p.z, GetEntityHeading(PlayerPedId()) + 180.0, true, true)\n    SetPedDefaultComponentVariation(ped)\n    SetModelAsNoLongerNeeded(model)\nend, false)\n", n, n);
}
static void fv_hold_script(StB *b, const char *n) {      /* objeto na mao direita; nao atira */
    sb_f(b, "\n-- /%s_hold: takes it in the right hand, and puts it away. Origin of the model = grip, barrel to +X; tune the six numbers if it sits wrong\nlocal held\nRegisterCommand('%s_hold', function()\n    if held then DeleteEntity(held) held = nil return end\n    local model, ped = GetHashKey('%s'), PlayerPedId()\n    RequestModel(model)\n    while not HasModelLoaded(model) do Wait(0) end\n    local p = GetEntityCoords(ped)\n    held = CreateObject(model, p.x, p.y, p.z, true, true, false)\n", n, n, n);
    sb_s(b, "    AttachEntityToEntity(held, ped, GetPedBoneIndex(ped, 28422), 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, true, true, false, true, 1, true)\n    SetModelAsNoLongerNeeded(model)\nend, false)\n");
}
/* ---- conferir ---- */
static int pd_person(FrIn *r) {      /* 1 = o .yft e de uma pessoa: o primeiro osso e SKEL_ROOT */
    const uint8_t *f = fi_at(r, FR_SYS, 0x130), *d = f && fi_u64(f + 0x30) ? fi_at(r, fi_u64(f + 0x30), 0x150) : NULL, *k = d && fi_u64(d + 0x18) ? fi_at(r, fi_u64(d + 0x18), 0x70) : NULL, *b = k ? fi_at(r, fi_u64(k + 0x20), 0x50) : NULL; char n[64] = ""; if (b) fi_name(r, fi_u64(b + 0x38), n, sizeof n); return !strcmp(n, "SKEL_ROOT");
}
static void pd_bones(FrIn *r, uint64_t a, FiGot *g, const char *what, FvSay *s) {
    int tags[512]; const int n = fi_bones(r, a, 0, tags, g, what, s); g->skel = n; for (int i = 0; i < 128; i++) g->tag[i] = i < n ? tags[i] : -1; static const char *const K[] = {"SKEL_ROOT", "SKEL_Pelvis", "SKEL_Spine3", "SKEL_Head", "SKEL_L_Hand", "SKEL_R_Hand", "SKEL_L_Foot", "SKEL_R_Foot", "IK_Root"}; for (size_t i = 0; n && i < sizeof K / sizeof *K; i++) { int has = 0; for (int j = 0; j < n; j++) has |= tags[j] == fk_tag(K[i]); if (!has) fv_say(s, 2, "%s: the bone %s is missing", what, K[i]); }
}
static void pd_read(FrIn *r, const char *what, int yft, int keep, FiGot *g, FvSay *s) {      /* .ydd, ou .yft de pessoa */
    if (yft) { const uint8_t *f = fi_at(r, FR_SYS, 0x130), *d = f ? fi_at(r, fi_u64(f + 0x30), 0x150) : NULL; if (!d) return; pd_bones(r, fi_u64(d + 0x18), g, what, s); if (!fi_u64(f + 0xF0)) fv_say(s, 0, "%s: no physical body: the person animates and walks, but does not fall as a rag doll", what); fv_say(s, 0, "%s read back: person with %d bones", what, g->skel); return; }
    const uint8_t *d = fi_at(r, FR_SYS, 0x40); const int n = d ? (int)fi_u16(d + 0x28) : 0; const uint8_t *h = n ? fi_at(r, fi_u64(d + 0x20), 4 * (size_t)n) : NULL, *l = n ? fi_at(r, fi_u64(d + 0x30), 8 * (size_t)n) : NULL; if (!h || !l || (int)fi_u16(d + 0x38) != n) { fv_say(s, 2, "%s holds no models", what); return; } g->childs = n;
    for (int i = 0; i < n; i++) { const uint8_t *w = fi_at(r, fi_u64(l + 8 * i), 0xD0); if (w && fi_u64(w + 0x18)) pd_bones(r, fi_u64(w + 0x18), g, what, s); }
    for (int i = 0; i < n; i++) {
        const uint64_t a = fi_u64(l + 8 * i); const uint8_t *w = fi_at(r, a, 0xD0); if (!w) continue; char nm[64], wh[200]; fi_name(r, fi_u64(w + 0xA8), nm, sizeof nm); char *e = strstr(nm, ".#"); if (e) *e = 0; snprintf(wh, sizeof wh, "%s (%s)", what, nm); if (nm[0] && fr_hash(nm) != sg_u32(h + 4 * i)) fv_say(s, 2, "%s: the model %s is filed under another name", what, nm); if (i && sg_u32(h + 4 * i) <= sg_u32(h + 4 * i - 4)) fv_say(s, 2, "%s: the names are out of order: the game will not find %s", what, nm);
        fi_draw(r, a, 0, g->skel ? g->skel : FK_N, 0, keep, g, wh, s); const uint8_t *sg = fi_u64(w + 0x10) ? fi_at(r, fi_u64(w + 0x10), 0x40) : NULL, *t = sg && fi_u64(sg + 8) ? fi_at(r, fi_u64(sg + 8), 0x40) : NULL; const int nt = t ? (int)fi_u16(t + 0x28) : 0; const uint8_t *tl = nt ? fi_at(r, fi_u64(t + 0x30), 8 * (size_t)nt) : NULL;
        for (int k = 0; tl && k < nt; k++) { const uint8_t *x = fi_at(r, fi_u64(tl + 8 * k), 0x90); if (!x) continue; char q[64]; fi_name(r, fi_u64(x + 0x28), q, sizeof q); fi_at(r, fi_u64(x + 0x70), 16); for (int j = 0; j < g->nneed; j++) if (!strcmp(g->need[j], q)) { memcpy(g->need[j], g->need[--g->nneed], 64); break; } }
    }
    for (int j = 0; j < g->nneed; j++) if (!strcmp(g->need[j], "givemechecker")) { memcpy(g->need[j], g->need[--g->nneed], 64); break; }      /* textura do proprio jogo */
    char far[90] = ""; if (g->tris[1]) snprintf(far, sizeof far, " (far copies: %ld, %ld, %ld)", g->tris[1], g->tris[2], g->tris[3]); fv_say(s, 0, "%s read back: %d models, %ld triangles%s, %d geometries%s", what, n, g->tris[0], far, g->geos, g->skel ? ", with skeleton" : "");
}
static uint32_t pd_names(const char *path, uint32_t *o, int cap, int *n) {      /* os resumos dos desenhos do dicionario */
    FrIn r; char er[200]; *n = 0; if (!fi_open(path, &r, er, sizeof er)) return 0; const uint8_t *d = fi_at(&r, FR_SYS, 0x40); const int k = d ? (int)fi_u16(d + 0x28) : 0; const uint8_t *h = k ? fi_at(&r, fi_u64(d + 0x20), 4 * (size_t)k) : NULL; for (int i = 0; h && i < k && i < cap; i++) o[(*n)++] = sg_u32(h + 4 * i); fi_free(&r); return 1;
}
static int pd_has(const char *w, const uint32_t *h, int n) { for (int i = 0; i < n; i++) if (h[i] == fr_hash(w)) return 1; return 0; }
static void pd_tag(const char *t, const char *k, char *o, size_t cap) { char a[60]; snprintf(a, sizeof a, "<%s>", k); const char *p = t ? strstr(t, a) : NULL; size_t n = 0; if (p) for (p += strlen(a); *p && *p != '<' && n + 1 < cap; p++) o[n++] = *p; o[n] = 0; }
static void pd_ckped(const char *dir, FiGot *all, FvTexs *tx, FvSay *s) {
    size_t z; char *t = stu_slurp(stu_path(dir, "peds.meta"), &z), name[64], q[160], w[40], yed[64], set[64], ex[64]; pd_tag(t, "Name", name, sizeof name); pd_tag(t, "ExpressionDictionaryName", yed, sizeof yed); pd_tag(t, "ExpressionName", ex, sizeof ex); pd_tag(t, "ExpressionSetName", set, sizeof set); free(t); if (!fv_isname(name)) { fv_say(s, 2, "peds.meta does not name a model"); return; }
    char (*nm)[64] = calloc(512, 64); if (!nm) abort(); snprintf(q, sizeof q, "stream/%s.ytd", name); const int nt = fi_ytd(stu_path(dir, q), q, tx, nm, 512, s); if (nt < 0) fv_say(s, 2, "%s is missing", q); FiGot g, y; memset(&g, 0, sizeof g); memset(&y, 0, sizeof y); PvSet v; uint32_t h[64]; int nh = 0;
    snprintf(q, sizeof q, "stream/%s.yft", name); if (!fi_check(stu_path(dir, q), q, 0, &y, s)) fv_say(s, 2, "%s is missing or damaged: a person needs it for the skeleton", q);
    if (!strcmp(yed, name)) { snprintf(q, sizeof q, "stream/%s.yed", name); fy_check(stu_path(dir, q), q, y.tag, y.skel < 128 ? y.skel : 128, s); if (strcmp(ex, name) || strcmp(set, "null")) fv_say(s, 2, "peds.meta: with %s, ExpressionName is %s and ExpressionSetName is null, or the springs do not run", q, name); }
    snprintf(q, sizeof q, "stream/%s.ydd", name); if (!fi_check(stu_path(dir, q), q, all != NULL, all ? all : &g, s)) fv_say(s, 2, "%s is missing or damaged", q); else { FiGot *e = all ? all : &g; fi_needs(e, nm, nt > 0 ? nt : 0, q, s); pd_names(stu_path(dir, q), h, 64, &nh); if (!e->skel) fv_say(s, 2, "%s: the head has no skeleton: the game closes when it creates the person", q); else if (y.skel && e->skel != y.skel) fv_say(s, 2, "%s has %d bones and the .yft %d", q, e->skel, y.skel); }
    snprintf(q, sizeof q, "stream/%s.ymt", name); if (!pv_read(stu_path(dir, q), q, &v, s)) fv_say(s, 2, "%s is missing or damaged", q); else { int cnt = 0; if (!v.c[0].n) fv_say(s, 2, "%s: the person has no head", q);
        for (int c = 0; c < 12; c++) for (int d = 0; d < v.c[c].n; d++) { const int r = v.c[c].d[d].mask & 16; cnt++; snprintf(w, sizeof w, "%s_%03d_%c", pd_key(c), d, r ? 'r' : 'u'); if (!pd_has(w, h, nh)) fv_say(s, 2, "%s lists %s, which is not in the .ydd", q, w); for (int k = 0; k < v.c[c].d[d].tex; k++) { snprintf(w, sizeof w, "%s_diff_%03d_%c_%s", pd_key(c), d, 'a' + k, r ? "whi" : "uni"); int has = 0; for (int j = 0; j < nt; j++) has |= !strcasecmp(nm[j], w); if (!has) fv_say(s, 2, "%s lists the texture %s, which is not in the .ytd", q, w); } } if (cnt != nh) fv_say(s, 1, "the .ydd holds %d models and the .ymt lists %d", nh, cnt); }
    fi_drop(&g); fi_drop(&y); free(nm);
}
/* passa as malhas de uma peca para o conjunto; `open` mostra um corpo so, senao homem e mulher sairiam um dentro do outro */
static void pd_join(FiGot *all, FiGot *g) {
    if (!g->nm) return; if (all->nm + g->nm > all->cm) { all->cm = all->nm + g->nm; all->m = realloc(all->m, (size_t)all->cm * sizeof *all->m); if (!all->m) abort(); }
    memcpy(all->m + all->nm, g->m, (size_t)g->nm * sizeof *g->m); all->nm += g->nm; g->nm = 0;
}
static void pd_ckwear(const char *dir, const char *man, FiGot *all, FvTexs *tx, FvSay *s) {
    const char *p = man; int seen = 0; while ((p = strstr(p, "'SHOP_PED_APPAREL_META_FILE'"))) {
        char f[200] = "", ped[64], dlc[64], full[130], q[300], k[64], w[80]; sscanf(p + 28, " '%199[^']", f); p += 28; if (!f[0] || strstr(f, "..")) continue; seen++; size_t z; char *t = stu_slurp(stu_path(dir, f), &z); if (!t) { fv_say(s, 2, "%s is missing", f); continue; } pd_tag(t, "pedName", ped, sizeof ped); pd_tag(t, "dlcName", dlc, sizeof dlc); pd_tag(t, "fullDlcName", full, sizeof full); free(t);
        snprintf(q, sizeof q, "%s_%s", ped, dlc); if (strcmp(q, full)) fv_say(s, 2, "%s: fullDlcName must be %s", f, q); PvSet v; snprintf(q, sizeof q, "stream/%s.ymt", full); if (!pv_read(stu_path(dir, q), q, &v, s)) { fv_say(s, 2, "%s is missing or damaged", q); continue; } if (v.dlc != fr_hash(dlc)) fv_say(s, 2, "%s is about another collection than %s", q, f);
        for (int c = 0; c < 12 + v.np; c++) {
            const int prop = c >= 12; int no = 0; if (prop) for (int j = 12; j < c; j++) no += v.p[j - 12].anchor == v.p[c - 12].anchor;
            for (int d = 0; d < (prop ? 1 : v.c[c].n); d++) {
                const int r = !prop && v.c[c].d[d].mask & 16, nt = prop ? v.p[c - 12].tex : v.c[c].d[d].tex, i = prop ? no : d; char stem[160]; snprintf(k, sizeof k, "%s", pd_key(prop ? PD_PROP + v.p[c - 12].anchor : c)); snprintf(stem, sizeof stem, prop ? "%s_p_%s" : "%s_%s", ped, dlc); if (prop) snprintf(w, sizeof w, "%s_%03d", k, i); else snprintf(w, sizeof w, "%s_%03d_%c", k, i, r ? 'r' : 'u');
                snprintf(q, sizeof q, "stream/%s^%s.ydd", stem, w); FiGot g, *e = &g; memset(&g, 0, sizeof g); const int show = all && seen == 1, ok = fi_check(stu_path(dir, q), q, show, e, s); if (!ok) { fi_drop(&g); fv_say(s, 2, "%s is missing or damaged", q); continue; } uint32_t h[8]; int nh; pd_names(stu_path(dir, q), h, 8, &nh); if (!pd_has(w, h, nh)) fv_say(s, 2, "%s does not hold the model %s", q, w);
                char (*nm)[64] = calloc(64, 64); if (!nm) abort(); int got = 0; for (int x = 0; x < nt; x++) { char tn[80]; if (prop) snprintf(tn, sizeof tn, "%s_diff_%03d_%c", k, i, 'a' + x); else snprintf(tn, sizeof tn, "%s_diff_%03d_%c_%s", k, i, 'a' + x, r ? "whi" : "uni"); char y[300]; snprintf(y, sizeof y, "stream/%s^%s.ytd", stem, tn); const int m = fi_ytd(stu_path(dir, y), y, show && !x ? tx : NULL, nm + got, 64 - got, s); if (m < 0) { fv_say(s, 2, "%s is missing", y); continue; } int has = 0; for (int j = 0; j < m; j++) has |= !strcasecmp(nm[got + j], tn); if (!has) fv_say(s, 2, "%s does not hold the texture %s", y, tn); got += m; }
                fi_needs(e, nm, got, q, s); free(nm); if (show) pd_join(all, &g); fi_drop(&g);
            }
        }
    }
    if (!seen) fv_say(s, 2, "fxmanifest.lua registers no clothes");
}
/* a pasta e de pessoa ou de roupa? -1 = nenhuma das duas */
static int pd_folder(const char *dir, FiGot *all, FvTexs *tx, FvSay *s) {
    size_t n; char *m = stu_slurp(stu_path(dir, "fxmanifest.lua"), &n); const int ped = m && strstr(m, "'PED_METADATA_FILE'"), wear = m && strstr(m, "'SHOP_PED_APPAREL_META_FILE'"); if (ped) pd_ckped(dir, all, tx, s); else if (wear) pd_ckwear(dir, m, all, tx, s); free(m); return ped ? 1 : wear ? 0 : -1;
}
/* ---- fazer ---- */
/* as animacoes do jogo poem a bacia a ~1 m do chao: a pessoa inteira muda de tamanho para o pe nao flutuar nem afundar */
static void pd_height(SkSrc *S, FvSay *s) {
    const float h = -S->ground; if (fabsf(h - 1) < .02f) return; if (h < .8f || h > 1.25f) { fv_say(s, 1, "the hip is %.2f m above the ground and people of the game have it at about 1.00 m: too far to resize alone, so the feet will %s", h, h < 1 ? "float" : "sink"); return; }
    const float k = 1 / h; for (int i = 0; i < FK_N; i++) for (int c = 0; c < 3; c++) S->pose.p[i][c] *= k; for (int i = 0; i < S->nx; i++) for (int c = 0; c < 3; c++) { S->x[i].p[c] *= k; S->x[i].q[c] *= k; } for (int i = 0; i < S->g.np; i++) for (uint32_t v = 0; v < S->g.p[i].nv; v++) for (int c = 0; c < 3; c++) S->g.p[i].v[v].p[c] *= k;
    S->ground = -1; fk_pose(&S->pose); fv_say(s, 0, "resized x %.3f: the hip was %.2f m above the ground and the animations of the game have it at about 1.00 m", k, h);
}
/* um dicionario so para a pessoa, ate 16 MB na placa: corta pela metade a textura que mais pesa, relevo e brilho antes da cor e o rosto (as `face`
 * primeiras) por ultimo. As paginas do arquivo arredondam para cima, entao a conta que vale e a do arquivo gravado */
static size_t pd_ytd(FvTexs *tx, int face, const char *path, FvSay *s, char *er, size_t cap) {
    double was = 0, size = 0; int cut = 0; for (int i = 0; i < tx->n; i++) was += (double)ft_size(tx->t[i].w, tx->t[i].h, tx->t[i].alpha) * 4 / 3; size = was;
    for (double most = 15.5 * (1 << 20);; most -= 1.5 * (1 << 20)) {
        while (size > most) {
            int k = -1; double top = 0; for (int i = 0; i < tx->n; i++) { const FvTex *t = &tx->t[i]; if (t->w < 256 || t->h < 256) continue; const double v = (double)ft_size(t->w, t->h, t->alpha) * (t->linear ? 4.5 : t->cut ? .3 : 1) * (i < face ? .2 : 1); if (v > top) { top = v; k = i; } } if (k < 0) break;
            FvTex *t = &tx->t[k]; size -= (double)ft_size(t->w, t->h, t->alpha) * 4 / 3; fz_resize(t, t->w / 2, t->h / 2); size += (double)ft_size(t->w, t->h, t->alpha) * 4 / 3; cut++;
        }
        const size_t n = ft_dict(tx, path, er, cap); if (!n) return 0; if (fz_mem(path, 1) > FZ_FILE && most > 4.0 * (1 << 20)) continue;
        if (cut) fv_say(s, 0, "textures: %d, reduced from %.1f to %.1f MB to stay under the 16 MB of a file (relief and shine first, the face last)", tx->n, was / 1048576, size / 1048576); return n;
    }
}
static int pd_ped(const char *glb, const char *out, const char *name, const PdOpt *q, FvSay *s) {
    SkSrc S; if (!sk_load(glb, &S, s)) { sk_free(&S); return 0; } const int fem = q->sex && q->sex[0] == 'f'; int at[FK_N + FY_MAX], np = 0, ok = 0; FvSkel k = {0}; PdPart *P = NULL; const int nj = sk_roles(&S); if (S.skinned) { fy_cloth(&S); sk_cloth(&S, 0); pd_hair(&S, glb, out, s); pd_far(&S, glb, s); } if (!S.skinned) fv_say(s, 2, "%s has no skin (JOINTS_0 and WEIGHTS_0): a person needs bones and weights", glb);
    if (!s->bad && sk_stand(&S, glb, s)) {
        fv_say(s, 0, "skeleton: %d joints tied to bones of the game, the others of its 98 placed by rule", nj); pd_height(&S, s);
        fk_ped(&S.pose, &k, at); fy_skel(&S, &k, at); P = pd_parts(&S, 1, q, -1, -1, at, &np, s); pd_slim(P, np, PD_BUDGET, 0, 1, s); PvSet v; memset(&v, 0, sizeof v); char nm[PD_NSLOT][32], f[80], er[200] = ""; FvTexs tx = {0}; long tris = 0; float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f}; int head = 0, face = 0;
        for (int i = 0; i < np; i++) { snprintf(nm[i], 32, "%s_000_u", P[i].key); head |= P[i].slot == 0; v.c[P[i].slot].n = 1; v.c[P[i].slot].d[0].mask = 1; v.c[P[i].slot].d[0].tex = 1; tris += P[i].tris; fdl_box(&P[i].lod[0], lo, hi); for (int t = 0; t < P[i].tx.n; t++) { if (ft_find(&tx, P[i].tx.t[t].name) >= 0) { free(P[i].tx.t[t].px); continue; } if (tx.n == tx.cap) { tx.cap = tx.cap * 2 + 16; tx.t = realloc(tx.t, (size_t)tx.cap * sizeof *tx.t); if (!tx.t) abort(); } tx.t[tx.n++] = P[i].tx.t[t]; } P[i].tx.n = 0; if (!P[i].slot) face = tx.n; fv_say(s, 0, "%s: %ld triangles, %d geometries, main material %s", nm[i], P[i].tris, P[i].lod[0].n, P[i].g.m[P[i].main].name); }
        if (!head) fv_say(s, 2, "nothing of the model is the head: the game needs it"); if (tris > 70000) fv_say(s, 1, "%ld triangles is heavy for a person on a server (advice: up to 70000)", tris);
        if (!s->bad) {
            StB b = {0}; ok = 1; snprintf(f, sizeof f, "stream/%s.ydd", name); if (!pd_ydd(stu_path(out, f), P, nm, np, &k, k.n, 0, er, sizeof er)) { fv_say(s, 2, "%s: %s", f, er); ok = 0; } snprintf(f, sizeof f, "stream/%s.yft", name); if (!pd_yft(stu_path(out, f), name, &k, lo, hi, er, sizeof er)) { fv_say(s, 2, "%s: %s", f, er); ok = 0; } snprintf(f, sizeof f, "stream/%s.ytd", name); if (!pd_ytd(&tx, face, stu_path(out, f), s, er, sizeof er)) { fv_say(s, 2, "%s: %s", f, er); ok = 0; }
            v.dlc = 0; snprintf(f, sizeof f, "stream/%s.ymt", name); if (!pv_save(&v, stu_path(out, f), er, sizeof er)) { fv_say(s, 2, "%s: %s", f, er); ok = 0; } if (S.nx) { int c[3] = {0}; for (int i = 0; i < S.nx; i++) c[S.x[i].kind]++; snprintf(f, sizeof f, "stream/%s.yed", name); if (!fy_save(stu_path(out, f), name, S.x, S.nx, er, sizeof er)) { fv_say(s, 2, "%s: %s", f, er); ok = 0; } fv_say(s, 0, "swing: %d bones with springs in %s (cape %d, skirt %d, long hair %d): no wind and no collision there, the angles are limited so that they stay out of the body", S.nx, f, c[0], c[1], c[2]); } pd_meta(&b, name, fem, S.nx > 0); fv_put(out, "peds.meta", &b, s); pd_client(&b, name); fv_put(out, "client.lua", &b, s);
            sb_f(&b, "fx_version 'cerulean'\ngame 'gta5'\n\nname '%s'\ndescription 'Person %s'\nversion '1.0.0'\n\nfiles {\n    'peds.meta',\n}\n\ndata_file 'PED_METADATA_FILE' 'peds.meta'\n\nclient_script 'client.lua'\n", name, name); fv_put(out, "fxmanifest.lua", &b, s);
        }
        ft_free(&tx);
    }
    if (P) pd_drop(P, np); free(k.b); sk_free(&S); return ok;
}
static int pd_wear1(const char *glb, const char *out, const char *name, int fem, const PdOpt *q, int slot, int one, StB *lua, StB *files, StB *data, FvSay *s) {
    SkSrc S; FkPose body; if (!sk_load(glb, &S, s)) { sk_free(&S); return 0; } const int ns = s->bad; int np = 0, ok = 0; PdPart *P = NULL; const int rigid = !S.skinned;
    if (!sk_target(q->fit, &body, s)) { sk_free(&S); return 0; }
    if (rigid) {      /* sem pele: objeto com a origem no osso da cabeca, ou peca dura no lugar dela no corpo, presa num osso so */
        if (slot < PD_PROP && one < 0) fv_say(s, 2, "%s has no skin: say which bone holds it (--bone SKEL_Spine3), with the piece where it is worn on a person standing at the origin; or make it a prop (--slot p_head)", glb); else if (slot >= PD_PROP + 6) fv_say(s, 2, "a wrist piece needs the arm it is worn on: a model with skin and bones");
        S.pose = body; const float up = slot >= PD_PROP ? 0 : 1; const float *h = body.p[fk_gta("SKEL_Head")]; for (int i = 0; i < S.g.np; i++) for (uint32_t v = 0; v < S.g.p[i].nv; v++) { FvVx *x = &S.g.p[i].v[v]; for (int k = 0; k < 2; k++) { x->p[k] *= -1; x->n[k] *= -1; x->t[k] *= -1; } x->p[2] -= up; if (slot >= PD_PROP) for (int k = 0; k < 3; k++) x->p[k] += h[k]; }
    } else { sk_roles(&S); if (sk_cloth(&S, 0)) fv_say(s, 1, "the cape and the skirt swing in the .glb, but not in the game: clothes of the freemode person use the bones of the game, so they follow the body and the legs"); if (sk_stand(&S, glb, s)) { if (S.native) fv_say(s, 0, "the model already uses the bones of the game: its shape is not changed"); else if (slot < PD_PROP) sk_fit(&S, &body, s); } }
    if (s->bad == ns) P = pd_parts(&S, 0, q, slot, one, NULL, &np, s); if (s->bad == ns) for (int i = 0; i < np; i++) pd_slim(P + i, 1, q->two ? PD_WEAR / 2 : PD_WEAR, q->two, !q->two, s); if (s->bad == ns && !np) fv_say(s, 2, "no clothing in the model: name what to take with --only (materials or meshes) and --slot");
    if (s->bad == ns) {
        const char *ped = fem ? "mp_f_freemode_01" : "mp_m_freemode_01"; char dlc[60], f[300], er[200] = "", side[4300], tail[60]; snprintf(dlc, sizeof dlc, "mp_%c_%s", fem ? 'f' : 'm', name); PvSet v; memset(&v, 0, sizeof v); v.dlc = fr_hash(dlc); ok = 1; sb_f(lua, "    [GetHashKey('%s')] = { '%s', {", ped, dlc);
        for (int i = 0; i < np; i++) {
            PdPart *o = &P[i]; const int prop = o->slot >= PD_PROP; char nm[1][32], stem[140], tn[64]; snprintf(nm[0], 32, prop ? "%s_000" : "%s_000_u", o->key); snprintf(stem, sizeof stem, prop ? "%s_p_%s" : "%s_%s", ped, dlc); snprintf(tn, sizeof tn, prop ? "%s_diff_000_a" : "%s_diff_000_a_uni", o->key); int nt = 0;
            FvTexs one1 = {0}; const int t = ft_find(&o->tx, tn); if (t >= 0) { one1.t = malloc(sizeof *one1.t); if (!one1.t) abort(); one1.t[0] = o->tx.t[t]; one1.n = one1.cap = 1; o->tx.t[t] = o->tx.t[--o->tx.n]; }
            for (; nt < 26; nt++) {      /* a = a do modelo; as outras cores estao ao lado dele: <modelo>_jbib_b.png, ou <modelo>_b.png se a peca e uma so */
                char L = (char)('a' + nt); if (nt) { snprintf(tail, sizeof tail, "_%s_%c.png", o->key, L); int has = fv_beside(glb, tail, side, sizeof side); if (!has && np == 1) { snprintf(tail, sizeof tail, "_%c.png", L); has = fv_beside(glb, tail, side, sizeof side); } if (!has) break; ft_free(&one1); snprintf(tn, sizeof tn, prop ? "%s_diff_000_%c" : "%s_diff_000_%c_uni", o->key, L); size_t z; char *im = stu_slurp(side, &z); if (!im || !ft_image(&one1, tn, (const uint8_t *)im, z, 0, er, sizeof er)) { fv_say(s, 2, "%s: %s", side, er); free(im); break; } free(im); pd_cap(&one1); }
                snprintf(f, sizeof f, "stream/%s^%s.ytd", stem, tn); if (!ft_dict(&one1, stu_path(out, f), er, sizeof er)) { fv_say(s, 2, "%s: %s", f, er); ok = 0; }
            }
            ft_free(&one1); snprintf(f, sizeof f, "stream/%s^%s.ydd", stem, nm[0]); if (!pd_ydd(stu_path(out, f), o, nm, 1, NULL, FK_N, 1, er, sizeof er)) { fv_say(s, 2, "%s: %s", f, er); ok = 0; } if (o->tris > 20000) fv_say(s, 1, "%s: %ld triangles is heavy for one piece of clothing (advice: up to 20000)", nm[0], o->tris);
            if (prop) { v.p[v.np].anchor = o->slot - PD_PROP; v.p[v.np].flags = o->u[o->main].s->bucket == 1 ? 1 : o->u[o->main].s->bucket == 3 ? 4 : 0; v.p[v.np++].tex = nt; } else { v.c[o->slot].n = 1; v.c[o->slot].d[0].mask = 1; v.c[o->slot].d[0].tex = nt; } sb_f(lua, " { %d, %s },", prop ? o->slot - PD_PROP : o->slot, prop ? "true" : "false"); fv_say(s, 0, "%s: %ld triangles, %d colors, main material %s", nm[0], o->tris, nt, o->g.m[o->main].name);
        }
        sb_s(lua, " } },\n"); snprintf(f, sizeof f, "stream/%s_%s.ymt", ped, dlc); if (!pv_save(&v, stu_path(out, f), er, sizeof er)) { fv_say(s, 2, "%s: %s", f, er); ok = 0; }
        StB b = {0}; sb_f(&b, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<ShopPedApparel>\n  <pedName>%s</pedName>\n  <dlcName>%s</dlcName>\n  <fullDlcName>%s_%s</fullDlcName>\n  <eCharacter>SCR_CHAR_MULTIPLAYER%s</eCharacter>\n  <creatureMetaData></creatureMetaData>\n  <pedOutfits>\n  </pedOutfits>\n  <pedComponents>\n  </pedComponents>\n  <pedProps>\n  </pedProps>\n</ShopPedApparel>\n", ped, dlc, ped, dlc, fem ? "_F" : ""); snprintf(f, sizeof f, "%s_%s.meta", ped, dlc); fv_put(out, f, &b, s); sb_f(files, "    '%s',\n", f); sb_f(data, "data_file 'SHOP_PED_APPAREL_META_FILE' '%s'\n", f);
    }
    if (P) pd_drop(P, np); sk_free(&S); return ok;
}
static int pd_wear(const char *glb, const char *out, const char *name, const PdOpt *q, int slot, int one, FvSay *s) {
    StB lua = {0}, files = {0}, data = {0}, b = {0}; int ok = 1; if (!q->fit) fv_say(s, 1, "the body of the freemode person is estimated: put the piece on in the game and, if it sits wrong, give the real joints with --fit"); for (int f = 0; f < 2 && ok; f++) if (!q->sex || !strcmp(q->sex, "both") || q->sex[0] == "mf"[f]) ok = pd_wear1(glb, out, name, f, q, slot, one, &lua, &files, &data, s);
    if (ok) {
        sb_f(&b, "-- /%s [color]: puts the pieces of this resource on the player, who must be a freemode person (mp_m_freemode_01 or mp_f_freemode_01)\nlocal SETS = {\n%s}\n\nRegisterCommand('%s', function(_, args)\n    local ped = PlayerPedId()\n    local set = SETS[GetEntityModel(ped)]\n    if not set then print('%s: this model does not wear it') return end\n    local color = tonumber(args[1]) or 0\n    for _, p in ipairs(set[2]) do\n        if p[2] then SetPedCollectionPropIndex(ped, p[1], set[1], 0, color, true)\n        else SetPedCollectionComponentVariation(ped, p[1], set[1], 0, color, 0) end\n    end\nend, false)\n", name, lua.p, name, name); fv_put(out, "client.lua", &b, s);
        sb_f(&b, "fx_version 'cerulean'\ngame 'gta5'\n\nname '%s'\ndescription 'Clothes %s'\nversion '1.0.0'\n\nfiles {\n%s}\n\n%s\nclient_script 'client.lua'\n", name, name, files.p, data.p); fv_put(out, "fxmanifest.lua", &b, s);
    }
    free(lua.p); free(files.p); free(data.p); return ok;
}
static int pd_make(const char *glb, const char *out, const char *name, int ped, const PdOpt *q) {
    int slot = -1, one = -1; if (q->sex && strcmp(q->sex, "m") && strcmp(q->sex, "f") && (ped || strcmp(q->sex, "both"))) { fprintf(stderr, "error: --sex takes m or f%s\n", ped ? "" : " or both"); return 2; }
    if (ped && (q->slot || q->bone || q->fit)) { fprintf(stderr, "error: --slot, --bone and --fit are for clothes: a person keeps its own body\n"); return 2; }
    if (q->slot && strcmp(q->slot, "auto") && (slot = pd_slot(q->slot)) < 0) { StB b = {0}; for (int i = 0; i < PD_NSLOT; i++) sb_f(&b, "%s%s (%s)", i ? ", " : "", PD_SLOT[i].k, PD_SLOT[i].of); fprintf(stderr, "error: --slot takes auto or %s\n", b.p); free(b.p); return 2; }
    if (q->bone && ((one = fk_gta(q->bone)) < 0 || !FK_GTA[one].ped)) { fprintf(stderr, "error: --bone takes a bone of the game, like SKEL_Spine3 (chest), SKEL_Head or SKEL_L_Forearm\n"); return 2; }
    FvSay s = {{0}, 0, 0}; const int ok = ped ? pd_ped(glb, out, name, q, &s) : pd_wear(glb, out, name, q, slot, one, &s); if (ok) { pd_folder(out, NULL, NULL, &s); fv_say(&s, 0, "written: %s (fxmanifest.lua, client.lua, %s, stream/)", out, ped ? "peds.meta" : "*.meta"); } else fv_say(&s, 0, "the resource is not complete");
    return fv_end(&s, s.bad ? "fix the defects above" : ped ? "copy the folder to the server's resources, add `ensure <folder>` to server.cfg and type /<name> in the chat" : "copy the folder to the server's resources, add `ensure <folder>` to server.cfg and, as a freemode person, type /<name> in the chat");
}
