/* ---------- studio/motion/rig.c: marchas e acoes no esqueleto de um modelo realista do usuario (docs/body/engines.md, secao 10) ----------
 * O modelo entra pelo leitor do modulo de importacao, com a malha inteira. Os ossos sao reconhecidos pela forma do esqueleto (quais correntes chegam ao chao,
 * o que fica no meio), e os nomes so ajudam; depois viram um MoSkel, a animacao e calculada nele e volta como giro de cada osso do arquivo.
 * O giro e sempre a diferenca para o descanso, entao serve para ossos com qualquer eixo. */
#define SMM_MAXB 512
typedef struct { MoSkel s; int of[MO_MAXB]; double gy; char what[300]; } SmRig;      /* of: osso do arquivo de cada osso daqui, -1 no osso 0, a raiz no chao, que o arquivo pode nao ter; gy: altura do chao no arquivo */
static inline MoV smm_v(SiV a) { return mo_v(a.x, a.y, a.z); }
static inline SiV smm_s(MoV a) { return si_v(a.x, a.y, a.z); }
static int smm_has(const char *name, const char *list) {      /* o nome tem uma das palavras, separadas por | */
    char w[32]; for (const char *p = list; *p;) { size_t n = strcspn(p, "|"); snprintf(w, sizeof w, "%.*s", (int)n, p); if (strcasestr(name, w)) return 1; p += n; if (*p) p++; } return 0;
}
static int smm_under(const SiModel *m, int b, int a) { for (; b >= 0; b = m->B[b].parent) if (b == a) return 1; return 0; }
static int smm_common(const SiModel *m, int a, int b) { for (; a >= 0; a = m->B[a].parent) if (smm_under(m, b, a)) return a; return -1; }
static int smm_add(SmRig *r, const SiModel *m, const SiV *J, int bone, const char *role) {
    MoSkel *s = &r->s; if (bone < 0 || s->n >= MO_MAXB) return 0;
    for (int i = 0; i < s->n; i++) if (r->of[i] == bone) return 0;
    MoBone *b = &s->b[s->n]; memset(b, 0, sizeof *b); snprintf(b->name, sizeof b->name, "%.23s", m->B[bone].name); snprintf(b->role, sizeof b->role, "%s", role);
    b->p = smm_v(J[bone]); b->p.y -= r->gy; r->of[s->n++] = bone; return 1;
}
/* pais antes dos filhos, pai = ancestral mais proximo que entrou, ponta e grossura tiradas da pele */
static void smm_close(SmRig *r, const SiModel *m, const SiV *J) {
    MoSkel *s = &r->s; int ix[SMM_MAXB]; for (int i = 0; i < SMM_MAXB; i++) ix[i] = -1;
    for (int i = 1; i < s->n; i++) for (int k = i; k > 0 && r->of[k] < r->of[k - 1]; k--) { const MoBone t = s->b[k]; s->b[k] = s->b[k - 1]; s->b[k - 1] = t; const int o = r->of[k]; r->of[k] = r->of[k - 1]; r->of[k - 1] = o; }
    for (int i = 1; i < s->n; i++) ix[r->of[i]] = i;
    int own[SMM_MAXB]; for (int i = 0; i < m->nb; i++) { int p = i; while (p >= 0 && ix[p] < 0) p = m->B[p].parent; own[i] = p < 0 ? -1 : ix[p]; }
    s->b[0].parent = -1; for (int i = 1; i < s->n; i++) { const int p = m->B[r->of[i]].parent; s->b[i].parent = p < 0 || own[p] < 0 ? 0 : own[p]; }
    double far[MO_MAXB] = {0}, w[MO_MAXB] = {0}, sum[MO_MAXB] = {0}; MoV tip[MO_MAXB];
    for (int i = 0; i < s->n; i++) { tip[i] = s->b[i].p; for (int k = i + 1; k < s->n; k++) if (s->b[k].parent == i) { const double d = mo_len(mo_sub(s->b[k].p, s->b[i].p)); if (d > far[i] && !strncmp(s->b[k].role, s->b[i].role, 4)) { far[i] = d; tip[i] = s->b[k].p; } } }
    for (int i = 0; i < s->n; i++) if (!(far[i] > 0)) for (int k = i + 1; k < s->n; k++) if (s->b[k].parent == i && strcmp(s->b[k].role, "girdle")) { const double d = mo_len(mo_sub(s->b[k].p, s->b[i].p)); if (d > far[i]) { far[i] = d; tip[i] = s->b[k].p; } }
    int leaf[MO_MAXB]; for (int i = 0; i < s->n; i++) leaf[i] = i && !(far[i] > 0);
    for (int v = 0; v < m->nv; v++) for (int k = 0; k < 4; k++) if (m->V[v].w[k] > 0.5f) {
        const int i = own[m->V[v].j[k]]; if (i < 0 || !leaf[i]) continue; MoV q = smm_v(si_f3(m->V[v].p)); q.y -= r->gy; const double d = mo_len(mo_sub(q, s->b[i].p)); if (d > far[i]) { far[i] = d; tip[i] = q; }
    }
    for (int i = 0; i < s->n; i++) s->b[i].tail = tip[i];
    for (int v = 0; v < m->nv; v++) for (int k = 0; k < 4; k++) if (m->V[v].w[k] > 0.5f) {
        const int i = own[m->V[v].j[k]]; if (i < 0) continue; MoV q = smm_v(si_f3(m->V[v].p)); q.y -= r->gy; const MoV a = mo_sub(s->b[i].tail, s->b[i].p); const double l = mo_len2(a), t = l > 0 ? mo_clamp(mo_dot(mo_sub(q, s->b[i].p), a) / l, 0, 1) : 0;
        sum[i] += mo_len(mo_sub(q, mo_mad(s->b[i].p, a, t))); w[i]++;
    }
    for (int i = 0; i < s->n; i++) if (w[i] > 0) s->b[i].r0 = s->b[i].r1 = sum[i] / w[i];
}
/* o filho por onde a corrente segue: o que leva mais longe na direcao pedida */
static double smm_reach(const SiModel *m, const SiV *J, int b, SiV dir) { double best = si_dot(J[b], dir); for (int i = b + 1; i < m->nb; i++) if (smm_under(m, i, b)) best = si_max(best, si_dot(J[i], dir)); return best; }
static int smm_next(const SiModel *m, const SiV *J, int b, SiV dir, double mid) {      /* mid > 0: so ossos no plano do meio */
    int r = -1; double best = -1e30; for (int i = b + 1; i < m->nb; i++) if (m->B[i].parent == b && !(mid > 0 && fabs(J[i].x - J[b].x) > mid)) { const double d = smm_reach(m, J, i, dir); if (d > best + 1e-9) { best = d; r = i; } } return r;
}
static int smm_human(SmRig *r, const SiModel *m, const SiV *J, const int *map) {
    static const struct { int h; const char *role; } K[] = {{SH_HIPS, "pelvis"}, {SH_SPINE, "spine"}, {SH_CHEST, "spine"}, {SH_UCHEST, "chest"}, {SH_NECK, "neck"}, {SH_HEAD, "head"}, {SH_LSHO, "girdle"}, {SH_LUA, "fore_1"}, {SH_LLA, "fore_2"}, {SH_LHAND, "fore_3"}, {SH_RSHO, "girdle"}, {SH_RUA, "fore_1"}, {SH_RLA, "fore_2"}, {SH_RHAND, "fore_3"},
        {SH_LUL, "hind_1"}, {SH_LLL, "hind_2"}, {SH_LFOOT, "hind_3"}, {SH_LTOE, "hind_4"}, {SH_RUL, "hind_1"}, {SH_RLL, "hind_2"}, {SH_RFOOT, "hind_3"}, {SH_RTOE, "hind_4"}};
    r->s.cre = MO_HUMAN; const int top = map[SH_UCHEST] >= 0 ? SH_UCHEST : map[SH_CHEST] >= 0 ? SH_CHEST : SH_SPINE;
    for (size_t i = 0; i < sizeof K / sizeof *K; i++) smm_add(r, m, J, map[K[i].h], K[i].h == top ? "chest" : K[i].role);
    if (map[SH_NECK] < 0 || map[SH_LTOE] < 0 || map[SH_RTOE] < 0) return si_fail("make the skeleton with StudioModel(kind=\"person\") first", "the skeleton has no %s bone", map[SH_NECK] < 0 ? "neck" : "toe");
    for (int i = map[SH_HEAD]; (i = m->B[i].parent) >= 0 && i != map[SH_NECK] && smm_under(m, i, map[SH_NECK]);) smm_add(r, m, J, i, "neck");
    return 1;
}
/* bicho: as correntes laterais que chegam ao chao sao as pernas */
static int smm_animal(SmRig *r, const SiModel *m, const SiV *J, double H, double W) {
    const double mid = 0.02 * si_max(H, W); int leg[4], nl = 0; const SiV down = {0, -1, 0};
    for (int i = 0; i < m->nb; i++) {      /* comeco de corrente: osso fora do meio cujo pai esta no meio; escapula perto do meio tambem conta */
        const int p = m->B[i].parent; if (p < 0) continue; int side = 0; for (int k = i; k < m->nb; k++) if (smm_under(m, k, i) && fabs(J[k].x) > mid) { side = 1; break; }
        if (!side || -smm_reach(m, J, i, down) > r->gy + 0.15 * H) continue;
        double lo = 1e30, hi = -1e30; for (int k = i; k < m->nb; k++) if (smm_under(m, k, i)) { lo = si_min(lo, J[k].x); hi = si_max(hi, J[k].x); }
        if (lo < -mid && hi > mid) continue;      /* os dois lados: ainda e o tronco */
        int in = 0; for (int k = 0; k < nl; k++) in |= smm_under(m, i, leg[k]); if (in) continue;
        if (nl == 4) return si_fail("give an animal with two or four legs", "more than four legs reach the ground"); leg[nl++] = i;
    }
    if (nl != 2 && nl != 4) return si_fail("the model must stand on its feet, Y up, looking to +Z, with a skeleton that has a chain of bones to each foot", "%d legs of the skeleton reach the ground, and 2 or 4 are needed", nl);
    for (int i = 0; i < nl; i++) for (int k = i + 1; k < nl; k++) { const double a = J[smm_next(m, J, leg[i], down, 0) < 0 ? leg[i] : smm_next(m, J, leg[i], down, 0)].z, b = J[smm_next(m, J, leg[k], down, 0) < 0 ? leg[k] : smm_next(m, J, leg[k], down, 0)].z; if (b < a) { const int t = leg[i]; leg[i] = leg[k]; leg[k] = t; } }
    const int quad = nl == 4, pel = smm_common(m, leg[0], leg[1]), chest = quad ? smm_common(m, leg[2], leg[3]) : -1; if (pel < 0 || (quad && (chest < 0 || chest == pel || !smm_under(m, chest, pel)))) return si_fail("export it with the hips as the parent of the spine, and the spine as the parent of the front legs", "the front legs do not hang from a spine that starts at the hips");
    smm_add(r, m, J, pel, "pelvis"); for (int i = chest; quad && (i = m->B[i].parent) >= 0 && i != pel;) smm_add(r, m, J, i, "spine"); if (quad) smm_add(r, m, J, chest, "chest");
    for (int i = 0; i < nl; i++) {      /* do ombro ou quadril ate a pata */
        int c[16], n = 0; for (int b = leg[i]; b >= 0 && n < 16; b = smm_next(m, J, b, down, 0)) c[n++] = b;
        const int front = quad && i >= 2; int first = 0; if (front && (n >= 5 || smm_has(m->B[c[0]].name, "scapula|clavicle|shoulder"))) { smm_add(r, m, J, c[0], "girdle"); first = 1; }
        if (n - first < 4) return si_fail("the skeleton needs, for each leg, upper leg, lower leg, foot and toe", "the leg that starts at \"%s\" has only %d bones", m->B[c[0]].name, n);
        for (int k = 0; k < 5 && first + k < n; k++) { char role[12]; snprintf(role, sizeof role, "%s_%d", front ? "fore" : "hind", k + 1); smm_add(r, m, J, c[first + k], role); }
    }
    /* pescoco: do peito para a frente e para cima, ate a cabeca */
    const int from = quad ? chest : pel; int head = -1; for (int i = 0; i < m->nb && head < 0; i++) if (smm_has(m->B[i].name, "head|skull") && fabs(J[i].x) < mid && smm_under(m, i, from)) head = i;
    if (head < 0) { int c[24], n = 0; for (int b = smm_next(m, J, from, si_v(0, 0.7, 0.7), mid); b >= 0 && n < 24; b = smm_next(m, J, b, si_v(0, 0.7, 0.7), mid)) c[n++] = b; if (n) head = c[n > 2 ? n - 2 : n - 1]; }
    if (head < 0 || m->B[head].parent == from) return si_fail("the skeleton needs a neck and a head", "no neck was found in the skeleton");
    smm_add(r, m, J, head, "head"); for (int i = head; (i = m->B[i].parent) >= 0 && i != from;) smm_add(r, m, J, i, "neck");
    /* cauda: do quadril para tras, pelo meio */
    int t = -1; double back = 1e30; for (int i = 0; i < m->nb; i++) if (m->B[i].parent == pel && i != head && !(quad && smm_under(m, chest, i)) && !smm_under(m, head, i) && fabs(J[i].x) < mid && J[i].z < back) { back = J[i].z; t = i; }
    if (t >= 0 && (smm_has(m->B[t].name, "tail|cauda") || J[t].z < J[pel].z)) for (int n = 0; t >= 0 && n < 24; n++) { smm_add(r, m, J, t, "tail"); t = smm_next(m, J, t, si_v(0, 0, -1), mid); }
    if (!quad) for (int sd = 1; sd >= -1; sd -= 2) {      /* asas: a corrente de cada lado que vai mais longe para fora */
        int w = -1; double best = 0; for (int i = 0; i < m->nb; i++) if (m->B[i].parent >= 0 && smm_under(m, i, pel) && i != leg[0] && i != leg[1] && !smm_under(m, i, leg[0]) && !smm_under(m, i, leg[1]) && fabs(J[m->B[i].parent].x) <= mid * 1.5 && J[i].x * sd > 0 && !smm_under(m, i, head)) { const double d = smm_reach(m, J, i, si_v(sd, 0, 0)); if (d > best + 1e-9) { best = d; w = i; } }
        int c[8], n = 0; for (int b = w; b >= 0 && n < 8; b = smm_next(m, J, b, si_v(sd, 0, 0), 0)) c[n++] = b;
        const int skip = n > 3 && smm_has(m->B[c[0]].name, "clavicle|shoulder|scapula|coracoid"); if (n - skip < 3) return si_fail("the skeleton needs three bones in each wing", "the %s wing has %d bones", sd > 0 ? "left" : "right", n - skip);
        for (int k = 0; k < 3; k++) { char role[12]; snprintf(role, sizeof role, "fore_%d", k + 1); smm_add(r, m, J, c[skip + k], role); }
    }
    r->s.cre = quad ? MO_DOG : MO_BIRD; return 1;
}
/* like: human, dog, cat, horse, bird, ou NULL para decidir pelo esqueleto e pelo tamanho */
static int smm_rig(SmRig *r, const SiModel *m, const char *like) {
    memset(r, 0, sizeof *r); r->of[0] = -1; r->s.n = 1; snprintf(r->s.b[0].name, sizeof r->s.b[0].name, "root"); snprintf(r->s.b[0].role, sizeof r->s.b[0].role, "root"); if (!m->nb) return si_fail("a person gets one from StudioModel(kind=\"person\"); an animal must come with its own", "the model has no skeleton");
    if (m->nb > SMM_MAXB) return si_fail("export it with fewer helper bones", "the skeleton has %d bones, more than %d", m->nb, SMM_MAXB);
    SiM *G = xalloc((size_t)m->nb, sizeof *G); si_globals(m, G); SiV J[SMM_MAXB], lo, hi; for (int i = 0; i < m->nb; i++) J[i] = si_col(&G[i], 3); free(G); si_box(m, &lo, &hi); for (int i = 0; i < m->nb; i++) if (J[i].y < lo.y) lo.y = J[i].y; r->gy = lo.y;      /* so a armadura ou a roupa: o chao e o pe do esqueleto */
    const double H = hi.y - lo.y;
    if (!(H > 0.02 && H < 60)) return si_fail("give the size with StudioModel first", "the model is %.3g m tall", H);
    int map[SH_N]; const int man = !si_mapbones(m, map), want_man = like && !strcmp(like, "human"); if (want_man && !man) return si_fail("make the skeleton with StudioModel(kind=\"person\") first", "the bones of a person were not recognised");
    if (!((!like || want_man) && man ? smm_human(r, m, J, map) : smm_animal(r, m, J, H, si_max(hi.x - lo.x, hi.z - lo.z)))) return 0;
    smm_close(r, m, J); MoSkel *s = &r->s;
    if (s->cre == MO_DOG) { double hip = 0; for (int i = 0; i < s->n; i++) if (!strcmp(s->b[i].role, "hind_1")) hip = s->b[i].p.y; s->cre = like && !strcmp(like, "horse") ? MO_HORSE : like && !strcmp(like, "cat") ? MO_CAT : like ? MO_DOG : hip > 0.9 ? MO_HORSE : hip < 0.27 ? MO_CAT : MO_DOG; }
    if (like && strcmp(like, g_mo_cre[s->cre].name)) return si_fail("leave out \"like\"", "the skeleton is not of a %s: it has %d legs", like, s->cre == MO_BIRD || s->cre == MO_HUMAN ? 2 : 4);
    if (!mo_skel_finish(s)) return si_fail("the model must stand, Y up, looking to +Z, and have hips, neck, head and complete legs", "the skeleton was read, but a part needed to move is missing");
    size_t k = 0; for (int i = 0; i < s->nl; i++) k += (size_t)snprintf(r->what + k, sizeof r->what - k, "%s%s leg %s", i ? ", " : "", s->leg[i].front ? "front" : s->nl == 4 ? "hind" : "", s->b[s->leg[i].up].name), k = k < sizeof r->what ? k : sizeof r->what - 1;
    return 1;
}
/* uma animacao do MoSkel gravada nos ossos do arquivo; troca a que tiver o mesmo nome */
static void smm_bake(SiModel *m, const SmRig *r, const MoClip *k) {
    const MoSkel *s = &r->s; SiM *G = xalloc((size_t)m->nb, sizeof *G), *N = xalloc((size_t)m->nb, sizeof *N); si_globals(m, G); int ix[SMM_MAXB]; for (int i = 0; i < m->nb; i++) ix[i] = -1; for (int i = 1; i < s->n; i++) ix[r->of[i]] = i;
    SiClip c; memset(&c, 0, sizeof c); snprintf(c.name, sizeof c.name, "%s", k->name); c.dur = k->T; int tr[MO_MAXB]; for (int i = 1; i < s->n; i++) { si_track(&c, r->of[i], 1, k->n); tr[i] = c.n - 1; } si_track(&c, r->of[s->pelvis], 0, k->n); const int tp = c.n - 1;
    for (int f = 0; f < k->n; f++) {
        MoX x[MO_MAXB]; mo_pose_world(s, &k->f[f], x); const float tm = (float)(k->T * f / (k->n - 1));
        for (int i = 0; i < m->nb; i++) {
            const SiBone *b = &m->B[i]; const SiM P = b->parent >= 0 ? N[b->parent] : si_mid(); float t[3], q[4]; memcpy(t, b->t, 12); memcpy(q, b->q, 16); const int e = ix[i];
            if (e >= 0) {
                const SiQ d = {x[e].q.x, x[e].q.y, x[e].q.z, x[e].q.w}, l = si_qnorm(si_qmul(si_qinv(si_mrot(&P)), si_qmul(d, si_mrot(&G[i])))); q[0] = (float)l.x; q[1] = (float)l.y; q[2] = (float)l.z; q[3] = (float)l.w;
                SiTrack *w = &c.tr[tr[e]]; w->tm[f] = tm; if (f) { const float *o = w->val + 4 * (f - 1); if (o[0] * q[0] + o[1] * q[1] + o[2] * q[2] + o[3] * q[3] < 0) for (int z = 0; z < 4; z++) q[z] = -q[z]; } memcpy(w->val + 4 * f, q, 16);
                if (e == s->pelvis) { const SiM iv = si_minv(P); SiV h = smm_s(x[e].p); h.y += r->gy; si_put3(t, si_mp(&iv, h)); SiTrack *y = &c.tr[tp]; y->tm[f] = tm; memcpy(y->val + 3 * f, t, 12); }
            }
            N[i] = si_mm(P, si_trs(t, q, b->s));
        }
    }
    for (int i = 0; i < m->nc; i++) if (!strcmp(m->C[i].name, c.name)) { si_clipfree(&m->C[i]); m->C[i] = m->C[--m->nc]; i--; }
    m->C = realloc(m->C, (size_t)(m->nc + 1) * sizeof c); if (!m->C) die("out of memory"); m->C[m->nc++] = c; free(G); free(N);
}
/* confere na pele do arquivo gravado: pe apoiado que escorrega, pele no chao, pele esticada */
static void smm_check(SiRep *rep, const SiModel *m, const SmRig *r, const MoClip *k) {
    const MoSkel *s = &r->s; const SiClip *c = NULL; for (int i = 0; i < m->nc; i++) if (!strcmp(m->C[i].name, k->name)) c = &m->C[i];
    if (!c) { si_rep(rep, 1, "%s: missing in the file", k->name); return; }
    SiV lo, hi; si_box(m, &lo, &hi); if (lo.y > r->gy + 0.02 * s->hip) return;      /* peca sem pes: nada toca o chao */
    int map[SH_N]; for (int i = 0; i < SH_N; i++) map[i] = -9;
    for (int e = 0; e < (k->ncontact ? s->nl : 2); e += 2) { for (int q = 0; q < 2; q++) { const MoLeg *l = &s->leg[e + q]; map[q ? SH_RFOOT : SH_LFOOT] = r->of[l->meta]; map[q ? SH_RTOE : SH_LTOE] = r->of[l->toe]; } si_check_clip(rep, m, map, c, k->ncontact ? k->speed : 0); }
}
