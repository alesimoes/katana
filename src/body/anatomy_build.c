/* ---------- body/anatomy_build.c: junta as etapas: pedido, esqueleto, campo, massa, malha, pesos ---------- */
typedef struct { AnField f; AnPatch cut[4]; int ncut; AnPatch all; AnV lo, hi; double vh;      /* vh: passo do volume */
    double (*fatat)(const void *ctx, AnV p, int bone); void (*color)(const void *ctx, AnV p, AnV n, int bone, uint8_t *rgb); const void *ctx; int (*partat)(const void *ctx, AnV p, int bone);
    struct { AnV c, front; double r; int bone; uint8_t iris[3]; double ir, slit; } eye[2]; int neye; double density; double keep; } AnPlan;

/* massa e centro de massa por osso, pela carne que cada peca do campo ocupa; a densidade media fecha a massa pedida */
static double an_masses(AnBody *b, AnPlan *pl) {
    double v[AN_MAXBONE]; AnV c[AN_MAXBONE]; const double V = an_volume(&pl->f, pl->lo, pl->hi, pl->vh, v, c, b->nb); if (V <= 0) return 0;
    const double rho = b->mass / V;
    for (int i = 0; i < b->nb; i++) {
        AnBone *o = &b->bone[i]; if (v[i] <= 0) continue;
        const size_t n = strlen(o->name); const int left = n > 2 && !strcmp(o->name + n - 2, "_L"); const double k = left ? .5 : 1; AnV m = an_mul(c[i], 1 / v[i]);
        if (left) { char r[24]; snprintf(r, sizeof r, "%s", o->name); r[n - 1] = 'R'; const int j = an_bone(b, r); if (j >= 0) { b->bone[j].mass = (float)(v[i] * k * rho); an_to3(b->bone[j].com, an_tolocal(&b->bone[j], an_side(m, -1))); const double L = an_blen(o); b->bone[j].radius = (float)sqrt(v[i] * k / (M_PI * fmax(L, .004))); } } else m.x = 0;
        o->mass = (float)(v[i] * k * rho); an_to3(o->com, an_tolocal(o, m)); o->radius = (float)sqrt(v[i] * k / (M_PI * fmax(an_blen(o), .004)));
    }
    b->density = rho; return V;
}
/* carta de textura do osso: cabeca, tronco, bracos, maos, pernas e pes, cada uma num retangulo da imagem */
static int an_chart(const AnBody *b, int bone) {
    const char *r = b->bone[bone].role, *n = b->bone[bone].name; const int R = strlen(n) > 2 && !strcmp(n + strlen(n) - 2, "_R");
    if (!strcmp(r, "head") || !strcmp(r, "jaw") || !strcmp(r, "eye") || !strcmp(r, "ear")) return 0;
    if (!strncmp(r, "fore_1", 6) || !strncmp(r, "fore_2", 6)) return 2 + R;
    if (!strncmp(r, "fore_", 5) || !strcmp(r, "finger")) return 4 + R;
    if (!strncmp(r, "hind_1", 6) || !strncmp(r, "hind_2", 6)) return 6 + R;
    if (!strncmp(r, "hind_", 5)) return 8 + R;
    if (!strcmp(r, "tail")) return 10;
    return 1;
}
static const float AN_RECT[11][4] = {{0, .5f, .46f, .46f}, {.5f, .5f, .42f, .46f}, {0, .26f, .22f, .22f}, {.24f, .26f, .22f, .22f}, {0, .02f, .22f, .22f}, {.24f, .02f, .22f, .22f}, {.5f, .26f, .20f, .22f}, {.72f, .26f, .20f, .22f}, {.5f, .02f, .16f, .22f}, {.68f, .02f, .16f, .22f}, {.86f, .02f, .10f, .22f}};
/* eixo cilindrico da carta: origem, direcao e frente (a costura fica atras) */
typedef struct { AnV o, w, f, s; double lo, hi; } AnCyl;
static int an_finish(AnBody *b, AnPlan *pl, AnWork *w, char *err, size_t cap) {
    /* espelha a metade: vertices do plano sao unicos */
    const int nh = w->nv; int *mir = malloc(sizeof(int) * (size_t)nh), n = nh, ok = 0; AnV *v = malloc(sizeof *v * (size_t)nh * 2); int (*t)[3] = malloc(sizeof *t * (size_t)w->nt * 2), *mv = malloc(sizeof(int) * (size_t)nh * 2); float *W = NULL; AnGraph g = {0}; int *vm = NULL; uint8_t *tc = NULL; uint16_t *J = NULL; float *O = NULL; AnV *fn = NULL;
    if (!mir || !v || !t || !mv) goto end;
    memcpy(v, w->v, sizeof *v * (size_t)nh);
    for (int i = 0; i < nh; i++) { if (w->sym[i]) { mir[i] = i; mv[i] = i; } else { mir[i] = n; v[n] = an_side(v[i], -1); mv[i] = n; mv[n] = i; n++; } }
    for (int i = 0; i < w->nt; i++) { for (int k = 0; k < 3; k++) t[i][k] = w->t[i][k]; t[w->nt + i][0] = mir[w->t[i][0]]; t[w->nt + i][1] = mir[w->t[i][2]]; t[w->nt + i][2] = mir[w->t[i][1]]; }
    const int nt = w->nt * 2, nb = b->nb;
    uint8_t use[AN_MAXBONE]; for (int i = 0; i < nb; i++) use[i] = strcmp(b->bone[i].role, "root") && strcmp(b->bone[i].role, "eye");
    W = calloc((size_t)n * (size_t)nb, sizeof(float)); J = malloc(sizeof(uint16_t) * 4 * (size_t)n); O = malloc(sizeof(float) * 4 * (size_t)n); vm = malloc(sizeof(int) * (size_t)n * 24); tc = malloc((size_t)nt); fn = calloc((size_t)n, sizeof *fn);
    if (!W || !J || !O || !vm || !tc || !fn || !an_graph(v, n, (const int (*)[3])t, nt, &g) || !an_heat(&pl->f, b, &g, v, use, mv, W)) goto end;
    for (int i = 0; i < n; i++) an_top4(W + (size_t)i * nb, nb, J + 4 * i, O + 4 * i);
    for (int i = 0; i < nt; i++) { const AnV a = an_cross(an_sub(v[t[i][1]], v[t[i][0]]), an_sub(v[t[i][2]], v[t[i][0]])); for (int k = 0; k < 3; k++) fn[t[i][k]] = an_add(fn[t[i][k]], a); }
    /* cartas de textura */
    AnCyl cy[11]; for (int c = 0; c < 11; c++) { cy[c].w = an_v(0, 0, 0); cy[c].o = an_v(0, 0, 0); cy[c].lo = 1e9; cy[c].hi = -1e9; }
    { double k[11] = {0}; for (int i = 0; i < nb; i++) { if (!use[i]) continue; const int c = an_chart(b, i); const AnBone *q = &b->bone[i]; if (c == 0 && strcmp(q->role, "head")) continue; cy[c].w = an_add(cy[c].w, an_sub(an_f3(q->tail), an_f3(q->head))); const double l = an_blen(q); cy[c].o = an_mad(cy[c].o, an_mix(an_f3(q->head), an_f3(q->tail), .5), l); k[c] += l; }
      for (int c = 0; c < 11; c++) { if (k[c] > 0) cy[c].o = an_mul(cy[c].o, 1 / k[c]); cy[c].w = an_unit(cy[c].w); cy[c].f = an_perp(fabs(cy[c].w.z) > .7 ? an_v(0, 1, 0) : an_v(0, 0, 1), cy[c].w); cy[c].s = an_cross(cy[c].w, cy[c].f); } }
    for (int i = 0; i < nt; i++) { double s[11] = {0}; for (int k = 0; k < 3; k++) for (int j = 0; j < 4; j++) s[an_chart(b, J[4 * t[i][k] + j])] += O[4 * t[i][k] + j]; int c = 0; for (int k = 1; k < 11; k++) if (s[k] > s[c]) c = k; tc[i] = (uint8_t)c; for (int k = 0; k < 3; k++) { const double h = an_dot(an_sub(v[t[i][k]], cy[c].o), cy[c].w); cy[c].lo = fmin(cy[c].lo, h); cy[c].hi = fmax(cy[c].hi, h); } }
    AnMesh *m = &b->mesh; if (!an_mgrow(m, n * 3 + 64, nt)) goto end; int nv = 0; for (int i = 0; i < n * 24; i++) vm[i] = -1;
    for (int i = 0; i < nt; i++) {
        const AnCyl *c = &cy[tc[i]]; double u[3], h[3];
        for (int k = 0; k < 3; k++) { const AnV d = an_sub(v[t[i][k]], c->o); u[k] = atan2(an_dot(d, c->s), an_dot(d, c->f)) / (2 * M_PI) + .5; h[k] = (an_dot(d, c->w) - c->lo) / fmax(c->hi - c->lo, 1e-6); }
        const double mx = fmax(u[0], fmax(u[1], u[2]));
        for (int k = 0; k < 3; k++) {
            const int wrap = mx - u[k] > .5, a = t[i][k], key = a * 24 + tc[i] * 2 + wrap;
            if (vm[key] < 0) {
                if (nv >= n * 3) { if (!an_mgrow(m, nv + 4096, nt)) goto end; }
                const float *r = AN_RECT[tc[i]]; vm[key] = nv; an_to3(m->pos + 3 * nv, v[a]); m->uv[2 * nv] = (float)(r[0] + r[2] * (u[k] + wrap) / 1.5); m->uv[2 * nv + 1] = (float)(1 - (r[1] + r[3] * h[k]));
                uint16_t idx[AN_MAXPRIM]; AnV q = v[a]; q.x = fabs(q.x); const int np = an_pick(&pl->f, q, .012, idx); AnV gr = an_unit(an_grad(&pl->f, q, idx, np, .0012)); if (v[a].x < 0) gr.x = -gr.x; { const AnV mn = an_unit(fn[a]); if (an_dot(mn, gr) < .4) gr = mn; /* fundo de fresta: a normal do campo troca de lado */ } an_to3(m->nrm + 3 * nv, gr);
                memcpy(m->joint + 4 * nv, J + 4 * a, 8); memcpy(m->weight + 4 * nv, O + 4 * a, 16); const int own = J[4 * a]; m->fat[nv] = (float)pl->fatat(pl->ctx, q, own); m->col[4 * nv + 3] = 255; pl->color(pl->ctx, q, gr, own, m->col + 4 * nv); for (int c1 = 0; c1 < 3; c1++) m->col[4 * nv + c1] = an_linear(m->col[4 * nv + c1]); nv++;
            }
            m->idx[3 * i + k] = (uint32_t)vm[key];
        }
        { const AnV q = an_mul(an_add(an_add(v[t[i][0]], v[t[i][1]]), v[t[i][2]]), 1 / 3.); m->part[i] = pl->partat ? (uint8_t)pl->partat(pl->ctx, an_v(fabs(q.x), q.y, q.z), J[4 * t[i][0]]) : 0; }
    }
    m->nv = nv; m->nt = nt; ok = 1;
    for (int i = 0; i < pl->neye && ok; i++) ok = an_addeye(b, pl->eye[i].c, pl->eye[i].r, pl->eye[i].front, pl->eye[i].bone, pl->eye[i].iris, pl->eye[i].ir, pl->eye[i].slit);
end:
    if (!ok) snprintf(err, cap, "out of memory while skinning");
    free(mir); free(v); free(t); free(mv); free(W); free(J); free(O); free(vm); free(tc); free(fn); an_gfree(&g); return ok;
}
static int an_meshit(AnBody *b, AnPlan *pl, long tris, char *err, size_t cap) {
    AnWork w = {0}; an_bounds(&pl->f);
    an_nets(&pl->f, &pl->all, pl->cut, pl->ncut, 1, &w); const int split = w.nv; int ok = w.nt > 0;
    for (int i = 0; i < pl->ncut; i++) an_nets(&pl->f, &pl->cut[i], NULL, 0, pl->cut[i].lo[0] <= -1e6 ? 0 : fabs(pl->cut[i].x.x) > .999 && pl->cut[i].lo[0] <= 0 && fabs(pl->cut[i].o.x) < 1e-9, &w);
    if (!w.bad && !an_stitch(&w, split)) { snprintf(err, cap, "could not join the head or the hands to the body: proportions too extreme"); ok = 0; }
    long half = (tris - 1000 * (pl->neye > 0)) / 2; if (half < 400) half = 400;
    if (ok && !w.bad) { an_decimate(&w, (int)half); an_unpinch(&w); an_relax(&pl->f, &w, 3); }
    if (w.bad) { snprintf(err, cap, "out of memory while meshing"); ok = 0; }
    if (ok) ok = an_finish(b, pl, &w, err, cap);
    an_wfree(&w); return ok;
}

/* leva o corpo montado em escala de 1 para o tamanho real; massas ja estao na escala pedida pelo volume */
static void an_rescale(AnBody *b, double k) {
    const float s = (float)k, s3 = (float)(k * k * k); AnMesh *m = &b->mesh;
    for (int i = 0; i < b->nb; i++) { AnBone *o = &b->bone[i]; for (int a = 0; a < 3; a++) { o->head[a] *= s; o->tail[a] *= s; o->com[a] *= s; } o->radius *= s; o->mass *= s3; }
    for (int i = 0; i < b->nm; i++) { AnMuscle *u = &b->musc[i]; for (int a = 0; a < 3; a++) { u->p0[a] *= s; u->p1[a] *= s; } u->vol *= s3; u->len *= s; u->belly *= s; }
    for (int i = 0; i < b->nk; i++) { for (int a = 0; a < 3; a++) b->mark[i].p[a] *= s; b->mark[i].girth *= s; }
    for (int i = 0; i < m->nv; i++) { for (int a = 0; a < 3; a++) m->pos[3 * i + a] *= s; m->fat[i] *= s; }
}

/* ---- humano ---- */
typedef struct { AnDims d; AnHum h; uint8_t skin[3]; const AnBody *b; } AnHctx;
static double an_human_fat(const void *c, AnV p, int bone) {
    const AnHctx *x = c; const AnDims *d = &x->d; const char *r = x->b->bone[bone].role, *n = x->b->bone[bone].name; int s = AF_CHEST; double k = 1;
    if (!strcmp(r, "pelvis")) s = p.z < 0 ? AF_HIP : AF_ABD; else if (!strcmp(n, "spine_1")) { s = AF_ABD; k = p.z > 0 ? 1 : .7; } else if (!strcmp(n, "spine_2")) { s = AF_ABD; k = p.z > 0 ? .85 : .55; }
    else if (!strcmp(r, "neck")) s = AF_NECK; else if (!strcmp(r, "head") || !strcmp(r, "jaw")) { s = AF_FACE; k = p.y > d->H - .55 * d->headh ? .5 : 1.3; }
    else if (!strcmp(r, "fore_1")) { s = AF_TRICEPS; k = p.z < 0 ? 1 : .55; } else if (!strcmp(r, "fore_2")) s = AF_FOREARM; else if (!strcmp(r, "fore_3") || !strcmp(r, "finger")) { s = AF_FACE; k = .6; }
    else if (!strcmp(r, "hind_1")) s = AF_THIGH; else if (!strcmp(r, "hind_2")) s = AF_CALF; else if (!strncmp(r, "hind_", 5)) { s = AF_FACE; k = .9; }
    return an_satmm(d, s, d->fat) * k;
}
static void an_human_color(const void *c, AnV p, AnV n, int bone, uint8_t *rgb) {
    const AnHctx *x = c; const AnDims *d = &x->d; const double fs = d->headh / .228, chin = d->H - d->headh, low = an_lerp(1, .86, d->child); double k[3] = {1, 1, 1}; (void)n; const char *r = x->b->bone[bone].role;
    const double my = chin + .0475 * fs * low, e = pow(p.x / (.0215 * fs), 2) + pow((p.y - my) / (.0105 * fs), 2);
    if (e < 1.2 && p.z > x->h.zt + .05 * fs) { const double t = an_smooth(1.2, .8, e) * (.7 + .3 * d->fem); k[0] = 1 - .10 * t; k[1] = 1 - .42 * t; k[2] = 1 - .36 * t; }
    else if (!strcmp(r, "finger") || !strcmp(r, "hind_4")) { k[1] = .93; k[2] = .92; }
    for (int i = 0; i < 3; i++) rgb[i] = (uint8_t)an_clamp(x->skin[i] * k[i] + .5, 0, 255);
}
static int an_human(AnBody *b, const AnParams *p, const uint8_t *skin, char *err, size_t cap) {
    AnHctx *x = calloc(1, sizeof *x); AnPlan *pl = calloc(1, sizeof *pl); int ok = 0; if (!x || !pl) { snprintf(err, cap, "out of memory"); goto end; }
    x->b = b; memcpy(x->skin, skin, 3); an_dims(p, &x->d); const AnDims *d = &x->d; AnHum *h = &x->h; const double s = d->H / 1.756; AnV eye; double er;
    an_human_bones(b, d, h); const double miss = an_human_field(b, &pl->f, d, h, &eye, &er); if (miss < 0) { snprintf(err, cap, "internal: too many parts"); goto end; }
    { const int hd = an_bone(b, "head"); int L, R; an_pair(b, "eye", "eye", hd, hd, eye, an_mad(eye, an_v(0, 0, 1), er), an_v(1, 0, 0), &L, &R); an_lim2(b, L, R, -35, 35, 0, 0, -40, 40, AN_SRC_CHOSEN); }
    b->height = d->H; b->mass = d->M; b->fat_kg = d->fat * d->M; b->muscle_kg = d->muscle_kg; b->other_kg = b->mass - b->fat_kg - b->muscle_kg;
    /* densidade do corpo pela gordura [SIRI]: gordura = 4,95 / D - 4,50 */
    pl->density = 4950 / (d->fat + 4.50); const double want = d->M / pl->density, R = .62 * fmax(1, sqrt(d->M / 85));
    pl->lo = an_v(0, 0, -.40 * s * R / .62); pl->hi = an_v(h->wj.x + .30 * s, d->H + .02 * s, .45 * s * R / .62); pl->vh = d->H / 170;
    /* a massa fecha pela escala radial do tronco e dos membros, ate 12 %; os perimetros cedem metade disso */
    double V = 0; for (int it = 0; it < 4; it++) { an_bounds(&pl->f); V = an_volume(&pl->f, pl->lo, pl->hi, pl->vh, NULL, NULL, 0); const double q = sqrt(want / V); if (it == 0) pl->keep = want / V; if (fabs(want / V - 1) < .004) break; for (int i = 0; i < pl->f.nw; i++) { AnWarp *w = &pl->f.wp[i]; if (i == h->wn) continue; for (int k = 0; k < w->n; k++) w->s[k] *= an_clamp(1 + (q - 1) * 1.05, .94, 1.06); } }
    an_bounds(&pl->f); an_masses(b, pl);
    const double rm = .7 * fmax(1, sqrt(d->M / 85)) * s;
    #define AN_G_(id, grp, t) an_girth(&pl->f, grp, an_mad(pl->f.wp[id].o, pl->f.wp[id].w, (t) * pl->f.wp[id].L), pl->f.wp[id].w, pl->f.wp[id].u, rm)
    #define AN_ML(nm, bn, id, grp, t) an_mark(b, nm, an_bone(b, bn), an_mad(pl->f.wp[id].o, pl->f.wp[id].w, (t) * pl->f.wp[id].L), AN_G_(id, grp, t))
    const AnWarp *wt = &pl->f.wp[h->wt]; an_mark(b, "vertex", an_bone(b, "head"), an_v(0, d->H, h->zt), 0);
    AN_ML("neck", "neck_1", h->wn, h->gn, .45); AN_ML("chest", "chest", h->wt, h->gt, wt->t[3]); AN_ML("waist", "spine_1", h->wt, h->gt, wt->t[2]); AN_ML("hip", "pelvis", h->wt, h->gt, wt->t[1]);
    AN_ML("upper_arm_L", "upper_arm_L", h->wua, h->ga, .58); AN_ML("forearm_L", "forearm_L", h->wfa, h->ga, .26); AN_ML("wrist_L", "forearm_L", h->wfa, h->ga, .96); AN_ML("thigh_L", "thigh_L", h->wth, h->gl, .17); AN_ML("knee_L", "shin_L", h->wsh, h->gl, 0); AN_ML("calf_L", "shin_L", h->wsh, h->gl, .31); AN_ML("ankle_L", "shin_L", h->wsh, h->gl, .90);
    an_mark(b, "shoulder_L", an_bone(b, "clavicle_L"), an_v(d->a[AD_BIACROMIALBREADTH] / 2, d->a[AD_ACROMIALHEIGHT], h->sj.z), 0); an_mark(b, "crotch", an_bone(b, "pelvis"), an_v(0, d->a[AD_CROTCHHEIGHT], 0), 0); an_mark(b, "eye_L", an_bone(b, "head"), eye, 0); an_mark(b, "chin", an_bone(b, "jaw"), an_v(0, d->H - d->headh, h->zt + .09 * s), 0); an_mark(b, "heel_L", an_bone(b, "foot_L"), h->heel, 0); an_mark(b, "toe_L", an_bone(b, "toes_L"), h->toe, 0);
    { const int nk = b->nk; for (int i = 0; i < nk; i++) { const size_t l = strlen(b->mark[i].name); if (strcmp(b->mark[i].name + l - 2, "_L")) continue; char nm[24], bn[24]; snprintf(nm, sizeof nm, "%s", b->mark[i].name); nm[l - 1] = 'R'; snprintf(bn, sizeof bn, "%s", b->bone[b->mark[i].bone].name); const size_t q = strlen(bn); if (q > 2 && !strcmp(bn + q - 2, "_L")) bn[q - 1] = 'R'; an_mark(b, nm, an_bone(b, bn), an_side(an_f3(b->mark[i].p), -1), b->mark[i].girth); } }
    if (p->no_mesh) { ok = 1; goto end; }
    /* regioes: cabeca e mao com grade propria e mais fina */
    pl->all = (AnPatch){.o = {0, 0, 0}, .x = {1, 0, 0}, .y = {0, 1, 0}, .z = {0, 0, 1}, .lo = {0, -.02 * s, pl->lo.z}, .hi = {pl->hi.x, pl->hi.y, pl->hi.z}, .h = .0062 * s, .imp = 1};
    { const double hs = d->headh / .228; pl->cut[0] = (AnPatch){.o = {0, 0, 0}, .x = {1, 0, 0}, .y = {0, 1, 0}, .z = {0, 0, 1}, .lo = {-.01, h->ysk - .055 * s, h->zt - .20 * hs}, .hi = {.14 * hs, d->H + .012, h->zt + .19 * hs}, .h = .0021 * hs, .imp = 14}; }
    { const AnV w = an_unit(an_sub(h->wj, h->ej)); const AnV fr = an_perp(an_v(0, 0, 1), w), u = an_cross(w, fr); const double hl = d->a[AD_HANDLENGTH]; pl->cut[1] = (AnPatch){.o = h->wj, .x = fr, .y = u, .z = w, .lo = {-hl * .55, -hl * .40, -.035 * s}, .hi = {hl * .85, hl * .40, hl * 1.12}, .h = .0023 * hl / .193, .imp = 30}; }
    pl->ncut = 2; pl->fatat = an_human_fat; pl->color = an_human_color; pl->ctx = x;
    for (int i = 0; i < 2; i++) { pl->eye[i].c = an_side(eye, i ? -1 : 1); pl->eye[i].front = an_v(0, 0, 1); pl->eye[i].r = er; pl->eye[i].bone = an_bone(b, i ? "eye_R" : "eye_L"); pl->eye[i].iris[0] = 110; pl->eye[i].iris[1] = 80; pl->eye[i].iris[2] = 54; pl->eye[i].ir = .50; }
    pl->neye = 2; ok = an_meshit(b, pl, p->max_tris, err, cap);
end:
    free(x); free(pl); return ok;
}
