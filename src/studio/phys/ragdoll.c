/* ---------- studio/phys/ragdoll.c: boneco articulado ----------
 * O esqueleto de verdade e de src/body: gp_ragdoll recebe uma tabela de ossos (junta, segmento, raio, massa, limites) e serve para qualquer
 * esqueleto. As tabelas daqui servem para testar e para a peca "ragdoll": gente com as fracoes de massa de de Leva (1996) e os comprimentos
 * de Drillis e Contini; quadrupede com proporcoes aproximadas, sem fonte de medida. */
typedef struct { const char *name; int parent; GpV joint, a, b; double r, mass; int type; GpV axis; double lo, hi, swing; } GpBone;      /* em metros, na pose de descanso; axis: dobradica ou centro do cone */
typedef struct { int n, body[40], joint[40]; } GpRag;
/* membro fino e leve quase nao tem inercia, e o limite de um joelho sob o corpo todo cede. Soma a inercia de uma massa m a uma distancia
 * de 5% da altura: gira um pouco mais devagar, o peso nao muda */
#define GP_STOUT 1.0
static void gp_stout(GpBody *b, double m, double high) { const double k = m * 0.0025 * high * high; b->il.m[0] += k; b->il.m[4] += k; b->il.m[8] += k; b->ii = gp_minv(&b->il); gp_refresh(b); }
static int gp_ragdoll(GpWorld *w, const GpBone *b, int n, GpX at, uint32_t group, GpRag *r) {
    if (n > 40) return 0;
    memset(r, 0, sizeof *r); r->n = n; if (w->substeps < 8) w->substeps = 8;      /* osso leve entre o chao e o corpo pesado converge devagar */
    double tot = 0, high = 0; for (int i = 0; i < n; i++) { tot += b[i].mass; high = gp_max(high, b[i].joint.y); }
    for (int i = 0; i < n; i++) { const int id = gp_body(w, GP_DYN, at.p, at.q); GpShape *s = gp_len(gp_sub(b[i].b, b[i].a)) > 1e-6 ? gp_capsule(w, id, b[i].a, b[i].b, b[i].r, 1000) : gp_ball(w, id, b[i].a, b[i].r, 1000); s->friction = 0.7; s->group = group; gp_ready(w, id, b[i].mass); gp_stout(&w->b[id], tot / n * GP_STOUT, high); w->b[id].damp = 0.05; w->b[id].spin_damp = 0.3; r->body[i] = id; }
    for (int i = 0; i < n; i++) { r->joint[i] = -1; if (b[i].parent < 0) continue; GpJoint *j = gp_joint(w, b[i].type, r->body[b[i].parent], r->body[i], gp_xp(at, b[i].joint), gp_rot(at.q, b[i].axis)); r->joint[i] = w->nj - 1;
        if (b[i].type == GP_CONE) { const GpQ f = gp_qx(gp_rot(at.q, gp_norm(gp_sub(gp_mul(gp_add(b[i].a, b[i].b), 0.5), b[i].joint)))); GpBody *B = &w->b[j->b]; const GpQ keep = gp_qbetween(gp_rot(f, gp_v(1, 0, 0)), gp_rot(at.q, gp_norm(b[i].axis))); j->fb = gp_qmul(gp_qconj(B->x.q), f); j->fa = gp_qmul(gp_qconj(w->b[j->a].x.q), gp_qmul(keep, f)); j->target = gp_qmul(gp_qconj(gp_qmul(keep, f)), f); j->swing = b[i].swing; }
        j->limit = 1; j->lo = b[i].lo; j->hi = b[i].hi; }
    return 1;
}
/* pose para desenhar: giros da simulacao e posicoes encadeadas pelas juntas a partir da raiz. Numa pancada a junta abre alguns
 * centimetros por um ou dois quadros; assim isso nunca aparece na pele */
static void gp_ragdoll_pose(const GpWorld *w, const GpRag *r, GpX *out) {
    for (int i = 0; i < r->n; i++) { out[i] = w->b[r->body[i]].x; if (r->joint[i] < 0) continue; const GpJoint *j = &w->j[r->joint[i]]; int p = 0; while (r->body[p] != j->a) p++; out[i].p = gp_sub(gp_xp(out[p], j->la), gp_rot(out[i].q, j->lb)); }
}
/* forca muscular: hertz > 0 puxa de volta para a pose alvo (target, goal); hertz = 0 e so atrito de articulacao. strength 1 = segura o proprio peso do osso com folga */
static void gp_ragdoll_tone(GpWorld *w, const GpRag *r, double hertz, double strength) {
    for (int i = 0; i < r->n; i++) { if (r->joint[i] < 0) continue; GpJoint *j = &w->j[r->joint[i]]; const GpBody *b = &w->b[j->b]; j->drive = 1; j->hertz = hertz; j->zeta = 1; j->max = strength * 4 * b->m * GP_G * gp_max(0.03, gp_len(j->lb)); }
}
#define GP_HUMAN 16
static void gp_human(GpBone *o, double H, double kg, int female) {
    static const double mm[7] = {6.94, 15.96, 16.33, 11.17, 2.71, 1.62, 0.61}, ml[3] = {14.16, 4.33, 1.37}, fm[7] = {6.68, 15.45, 14.65, 12.47, 2.55, 1.38, 0.56}, fl[3] = {14.78, 4.81, 1.29}; const double *u = female ? fm : mm, *l = female ? fl : ml, d = GP_PI / 180, tot = u[0] + u[1] + u[2] + u[3] + 2 * (u[4] + u[5] + u[6] + l[0] + l[1] + l[2]);
    const GpV up = {0, 1, 0}, x = {1, 0, 0}, nx = {-1, 0, 0}, z = {0, 0, 0}; int k = 0;
#define GP_BONE(nm, par, jx, jy, jz, ax, ay, az, bx, by, bz, rr, ms, ty, axis, lo, hi, sw) do { const GpBone bone_ = {nm, par, gp_mul(gp_v(jx, jy, jz), H), gp_mul(gp_v(ax, ay, az), H), gp_mul(gp_v(bx, by, bz), H), (rr) * H, (ms) / tot * kg, ty, axis, (lo) * d, (hi) * d, (sw) * d}; o[k++] = bone_; } while (0)
    GP_BONE("pelvis", -1, 0, .555, 0, -.045, .555, 0, .045, .555, 0, .058, u[3], GP_CONE, z, 0, 0, 0);
    GP_BONE("belly", 0, 0, .605, 0, -.035, .655, 0, .035, .655, 0, .057, u[2], GP_CONE, up, -20, 20, 25);
    GP_BONE("chest", 1, 0, .70, 0, -.05, .765, 0, .05, .765, 0, .062, u[1], GP_CONE, up, -20, 20, 20);
    GP_BONE("head", 2, 0, .845, 0, 0, .90, 0, 0, .935, 0, .06, u[0], GP_CONE, up, -60, 60, 45);
    for (int s = 0; s < 2; s++) { const double m = s ? -1 : 1; const int b0 = 4 + 6 * s; static const char *const nm[2][6] = {{"upperarm.L", "forearm.L", "hand.L", "thigh.L", "shin.L", "foot.L"}, {"upperarm.R", "forearm.R", "hand.R", "thigh.R", "shin.R", "foot.R"}};
        GP_BONE(nm[s][0], 2, m * .129, .818, 0, m * .131, .80, 0, m * .152, .65, 0, .027, u[4], GP_CONE, gp_norm(gp_v(m * .7, -.5, .5)), -60, 60, 95);
        GP_BONE(nm[s][1], b0, m * .155, .634, 0, m * .157, .615, 0, m * .173, .505, 0, .021, u[5], GP_HINGE, nx, 0, 145, 0);
        GP_BONE(nm[s][2], b0 + 1, m * .175, .489, 0, m * .178, .465, 0, m * .184, .42, 0, .017, u[6], GP_CONE, gp_norm(gp_v(m * .12, -1, 0)), -20, 20, 60);
        GP_BONE(nm[s][3], 0, m * .052, .53, 0, m * .0525, .49, 0, m * .055, .32, 0, .043, l[0], GP_CONE, gp_norm(gp_v(m * .2, -1, .7)), -35, 35, 65);
        GP_BONE(nm[s][4], b0 + 3, m * .055, .285, 0, m * .055, .255, 0, m * .055, .075, 0, .028, l[1], GP_HINGE, x, 0, 140, 0);
        GP_BONE(nm[s][5], b0 + 4, m * .055, .045, 0, m * .055, .019, -.025, m * .055, .019, .095, .018, l[2], GP_CONE, gp_v(0, -.35, .94), -15, 15, 45); }
}
#define GP_QUAD 18
/* len: do peito a garupa; high: altura na cernelha; olha para +Z */
static void gp_quadruped(GpBone *o, double len, double high, double kg) {
    const double d = GP_PI / 180, L = len, S = high, r = 0.17 * L, y = S - r; const GpV fw = {0, 0, 1}, bk = {0, 0, -1}, x = {1, 0, 0}, nx = {-1, 0, 0}, z = {0, 0, 0}; int k = 0; const double H = 1, tot = 1;
    GP_BONE("chest", -1, 0, y, .28 * L, 0, y, .22 * L, 0, y, .36 * L, r, .24, GP_CONE, z, 0, 0, 0);
    GP_BONE("barrel", 0, 0, y, .17 * L, 0, y, -.05 * L, 0, y, .07 * L, r, .24, GP_CONE, bk, -15, 15, 20);
    GP_BONE("pelvis", 1, 0, y, -.16 * L, 0, y, -.22 * L, 0, y, -.33 * L, r * .92, .18, GP_CONE, bk, -15, 15, 20);
    GP_BONE("neck", 0, 0, y + .3 * r, .45 * L, 0, y + .7 * r, .55 * L, 0, y + 1.6 * r, .68 * L, r * .48, .07, GP_CONE, gp_norm(gp_v(0, .5, .6)), -30, 30, 50);
    GP_BONE("head", 3, 0, y + 1.9 * r, .73 * L, 0, y + 2.0 * r, .80 * L, 0, y + 1.8 * r, .95 * L, r * .42, .05, GP_CONE, fw, -30, 30, 50);
    GP_BONE("tail", 2, 0, y + .5 * r, -.50 * L, 0, y + .4 * r, -.55 * L, 0, y - .3 * r, -.75 * L, r * .14, .01, GP_CONE, bk, -30, 30, 70);
    for (int f = 0; f < 2; f++) for (int s = 0; s < 2; s++) { const double m = (s ? -1 : 1) * r * .55, zz = f ? -.30 * L : .30 * L, t = y - .55 * r, q = f ? .036 : .029; const int b0 = k; static const char *const nm[2][2][3] = {{{"arm.L", "forearm.L", "paw.L"}, {"arm.R", "forearm.R", "paw.R"}}, {{"thigh.L", "shin.L", "hock.L"}, {"thigh.R", "shin.R", "hock.R"}}};
        GP_BONE(nm[f][s][0], f ? 2 : 0, m, t, zz, m, t * .95, zz, m, t * .70, zz, r * .28, q, GP_CONE, gp_v(0, -1, 0), -15, 15, 45);
        GP_BONE(nm[f][s][1], b0, m, t * .64, zz, m, t * .58, zz, m, t * .36, zz, r * .19, q * .45, GP_HINGE, f ? x : nx, 0, 110, 0);
        GP_BONE(nm[f][s][2], b0 + 1, m, t * .31, zz, m, t * .25, zz, m, r * .16, zz, r * .15, q * .3, GP_HINGE, f ? nx : x, 0, 110, 0); }
    double sum = 0; for (int i = 0; i < k; i++) sum += o[i].mass; for (int i = 0; i < k; i++) o[i].mass *= kg / sum;
    (void)k;
}
