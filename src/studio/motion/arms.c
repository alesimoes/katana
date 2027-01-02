/* ---------- studio/motion/arms.c: as armas como dados (data/motion/weapons.json), a corda que puxa e a arma pronta na mao ---------- */
#define MV_MAXA 80
typedef struct { char name[24], words[200], kind[12], with[24], ammo[24], bone[16], clip[14][24], attack[8][24]; int na, own, rounds, pellets; char model[300]; double length, damage, guard, rate, shot[5] /* speed gravity drag damage spin */, at[3], tip[3]; MvHold h; } MvArm;
typedef struct { MvArm a[MV_MAXA]; int n; } MvArms;
enum { MVA_READY, MVA_WALK, MVA_DRAW, MVA_SHEATHE, MVA_BLOCK, MVA_THROW, MVA_NOCK, MVA_AIM, MVA_HOLD, MVA_SHOOT, MVA_CANCEL, MVA_RUN, MVA_AIMWALK, MVA_BURST, MVA_NC };
static const char *const MVA_K[] = {"ready", "walk", "draw", "sheathe", "block", "throw", "nock", "aim", "hold", "shoot", "cancel", "run", "aimwalk", "burst"};
static MvArm *mva_find(MvArms *w, const char *n) { for (int i = w->n - 1; i >= 0; i--) if (!strcmp(w->a[i].name, n)) return &w->a[i]; return NULL; }
static int mva_read(MvArms *w, const char *txt, size_t len, int own) {      /* arma com nome repetido parte da que ja existe: uma nova pode dizer so o que muda ("from") */
    SiJ j; int ok = si_jopen(&j, txt, len); if (!ok) { si_jclose(&j); return si_fail("the format is in docs/studio/motion.md", "the weapons are not valid JSON"); } const int l = si_jget(&j, 0, "weapons"); float f[3];
    if (l >= 0) for (int q = j.v[l].kid; ok && q >= 0; q = j.v[q].next) {
        char name[24]; mv_cp(name, sizeof name, &j, q, "name", ""); const char *fr = si_jtxt(&j, q, "from", name); const MvArm *z = mva_find(w, fr); MvArm k; if (z) k = *z; else { memset(&k, 0, sizeof k); k.damage = 1; k.h.hand = 1; k.h.hands = 1; k.h.tilt = 10; snprintf(k.kind, sizeof k.kind, "melee"); snprintf(k.bone, sizeof k.bone, "hips"); } if (!name[0]) { ok = si_fail("give \"name\"", "a weapon has no name"); break; } snprintf(k.name, sizeof k.name, "%s", name); k.own = own;
#define MVA_S(f, key) do { char t_[sizeof k.f]; snprintf(t_, sizeof t_, "%s", k.f); mv_cp(k.f, sizeof k.f, &j, q, key, t_); } while (0)
        MVA_S(words, "words"); MVA_S(kind, "kind"); MVA_S(with, "with"); MVA_S(ammo, "ammo"); MVA_S(model, "model"); for (int i = 0; i < MVA_NC; i++) MVA_S(clip[i], MVA_K[i]);
#undef MVA_S
        if (!strstr("melee shield bow crossbow gun prop", k.kind)) { ok = si_fail("use melee, shield, bow, crossbow, gun or prop", "%s: \"kind\" is \"%s\"", k.name, k.kind); break; }
        const char *hd = si_jtxt(&j, q, "hand", k.h.hand ? "R" : "L"); k.h.hand = hd[0] == 'R'; k.h.hands = (int)si_jnum(&j, q, "hands", k.h.hands); k.h.tilt = si_jnum(&j, q, "tilt", k.h.tilt); k.h.thick = si_jnum(&j, q, "thick", k.h.thick > 0 ? k.h.thick : 0.0145); k.h.thick2 = si_jnum(&j, q, "thick2", k.h.thick2 > 0 && si_jget(&j, q, "thick") < 0 ? k.h.thick2 : k.h.thick); k.h.bar = (int)si_jnum(&j, q, "bar", k.h.bar); k.h.second = si_jnum(&j, q, "second", k.h.second); k.damage = si_jnum(&j, q, "damage", k.damage); k.length = si_jnum(&j, q, "length", k.length > 0 ? k.length : 0.6); k.rounds = (int)si_jnum(&j, q, "rounds", k.rounds); k.pellets = (int)si_jnum(&j, q, "pellets", k.pellets); k.rate = si_jnum(&j, q, "rate", k.rate); k.guard = si_jnum(&j, q, "guard", k.guard > 0 ? k.guard : 0.7);
        k.h.level = !strcmp(k.kind, "gun"); const int st = si_jget(&j, q, "string"), at = si_jget(&j, q, "attacks"), pj = si_jget(&j, q, "projectile"), ho = si_jget(&j, q, "holster"); if (st >= 0) { SiV p[2] = {{0, 0, 0}, {0, 0, 0}}; int n = 0; for (int e = j.v[st].kid; e >= 0 && n < 2; e = j.v[e].next, n++) { double v[3] = {0}; int c = 0; for (int d = j.v[e].kid; d >= 0 && c < 3; d = j.v[d].next) v[c++] = j.v[d].n; p[n] = si_v(v[0], v[1], v[2]); } k.h.n0 = p[0]; k.h.n1 = p[1]; if (si_jarr(&j, q, "rest", f, 3)) k.h.rest = si_v(f[0], f[1], f[2]); else k.h.rest = si_v(k.h.hand ? -k.h.thick - 0.004 : k.h.thick + 0.004, p[0].y, 0); k.h.str = !strcmp(k.kind, "crossbow") ? 2 : 1; }
        if (at >= 0) { k.na = 0; for (int e = j.v[at].kid; e >= 0 && k.na < 8; e = j.v[e].next) if (j.v[e].t == 's') snprintf(k.attack[k.na++], 24, "%s", j.v[e].s); }
        if (pj >= 0) { static const char *const K[] = {"speed", "gravity", "drag", "damage", "spin"}; static const double D[] = {30, 9.8, 0.01, 20, 0}; for (int i = 0; i < 5; i++) k.shot[i] = si_jnum(&j, pj, K[i], k.shot[0] > 0 ? k.shot[i] : D[i]); }
        if (ho >= 0) { mv_cp(k.bone, sizeof k.bone, &j, ho, "bone", "hips"); if (si_jarr(&j, ho, "at", f, 3)) for (int i = 0; i < 3; i++) k.at[i] = f[i]; if (si_jarr(&j, ho, "tip", f, 3)) for (int i = 0; i < 3; i++) k.tip[i] = f[i]; }
        MvArm *o = mva_find(w, k.name); if (!o) { if (w->n == MV_MAXA) { ok = si_fail("remove some weapons", "more than %d weapons", MV_MAXA); break; } o = &w->a[w->n++]; } *o = k;
    } si_jclose(&j); return ok;
}
/* a mao principal de um movimento: com escudo, e a espada que obedece */
static const MvHold *mva_hold(MvArms *w, const char *n) { MvArm *a = n[0] ? mva_find(w, n) : NULL; if (a && !strcmp(a->kind, "shield") && a->with[0]) { MvArm *b = mva_find(w, a->with); if (b) a = b; } return a ? &a->h : NULL; }
/* ---- a corda e a curva: depois do acabamento, o arco ganha a corda e a forma "draw" (0 solta, 1 puxada) ---- */
/* ponta do braco do arco em repouso e o quanto ela anda. A corda nao estica: o comprimento de meia corda e o mesmo nas duas pontas do puxao */
typedef struct { SiV tip, back, in; double half, from; int bow; } MvBend;      /* tip: ponta do lado +; back: para onde a corda puxa; in: para o meio */
static MvBend mva_bend(const MvArm *a) {
    MvBend b; b.bow = a->h.str == 1; if (b.bow) { b.tip = si_v(0, AR_BOWY, -0.1445); b.back = si_v(0, 0, -1); b.in = si_v(0, -1, 0); b.from = 0.10; } else { b.tip = si_v(AR_XBX, a->h.n0.y, a->h.n0.z); b.back = si_v(0, -1, 0); b.in = si_v(-1, 0, 0); b.from = 0.06; } b.half = si_len(si_sub(b.tip, a->h.n0)); b.tip.z = b.bow ? -0.1495 : b.tip.z; return b;
}
static SiV mva_tip(const MvBend *b, const MvArm *a, double s, double d) {      /* ponta (lado s) com a corda puxada d */
    const double pull = d * si_len(si_sub(a->h.n1, a->h.n0)), bk = 0.30 * pull, g = pull - bk, half = b->bow ? b->tip.y - s * a->h.n0.y : b->half, in = half - sqrt(si_max(half * half - g * g, 0)); SiV p = si_add(si_add(b->tip, si_mul(b->back, bk)), si_mul(b->in, in)); if (s < 0) { if (b->bow) p.y = -p.y; else p.x = -p.x; } return p;
}
static SiV mva_flex(const MvBend *b, const MvArm *a, SiV p, double d) {      /* quanto um ponto do braco anda */
    const double c = b->bow ? p.y : p.x, m = b->bow ? b->tip.y : b->tip.x, f = si_max(0, (fabs(c) / m - b->from) / (1 - b->from)); if (!b->bow && p.y < a->h.n0.y - 0.035) return si_v(0, 0, 0); const SiV t = si_sub(mva_tip(b, a, c < 0 ? -1 : 1, d), mva_tip(b, a, c < 0 ? -1 : 1, 0)); return si_mul(t, f * f);
}
static void mva_dress(SiModel *m, const MvArm *a) {
    if (!a->h.str) return; const MvBend b = mva_bend(a); free(m->mon); free(m->mod); m->mod = NULL; m->nmid = m->cmid = 0; m->nmo = 1; m->mon = xalloc(1, sizeof *m->mon); snprintf(m->mon[0], 48, "draw"); m->mow[0] = 0;
    for (int i = 0; i < m->nv; i++) { m->V[i].mid = 0; const SiV d = mva_flex(&b, a, si_f3(m->V[i].p), 1); if (si_len(d) < 1e-6) continue; const int r = si_mrow(m); m->V[i].mid = r; si_put3(m->mod + (size_t)r * 6, d); }
    SiMat t = si_mat0("string"); t.base[0] = 0.62f; t.base[1] = 0.55f; t.base[2] = 0.42f; t.metal = 0; t.rough = 0.8f; { const int c = ar_tile(ARM_CORD); if (c >= 0) for (int i = 0; i < 3; i++) t.base[i] = (float)ar_img[c].mean[i]; } const int mt = si_madd(m, t), ob = m->no > 0 ? 0 : si_oadd(m, a->name), N = 24, K = 6; const double r = b.bow ? 0.0016 : 0.0026; const int base = m->nv;
    for (int i = 0; i <= N; i++) { const double u = 2.0 * i / N - 1, s = u < 0 ? -1 : 1; SiV p[2]; for (int d = 0; d < 2; d++) p[d] = si_mix(d ? a->h.n1 : a->h.n0, mva_tip(&b, a, s, d), fabs(u)); for (int k = 0; k < K; k++) { const double an = 2 * SI_PI * k / K; const SiV n = b.bow ? si_v(cos(an), 0, sin(an)) : si_v(0, cos(an), sin(an)); SiVx x = si_vx0(); si_put3(x.p, si_add(p[0], si_mul(n, r))); si_put3(x.n, n); x.t[0] = (float)k / K; x.t[1] = 0.01f + 20.0f * i / N; for (int c = 0; c < 4; c++) x.c[c] = 65535; const int id = si_mrow(m); si_put3(m->mod + (size_t)id * 6, si_sub(p[1], p[0])); x.mid = id; si_vadd(m, &x); } }
    for (int i = 0; i < N; i++) for (int k = 0; k < K; k++) { const int p = base + i * K + k, q = base + i * K + (k + 1) % K; if (b.bow) { si_tadd(m, p, p + K, q, mt, ob); si_tadd(m, q, p + K, q + K, mt, ob); } else { si_tadd(m, p, q, p + K, mt, ob); si_tadd(m, q, q + K, p + K, mt, ob); } }
}
/* onde a arma descansa no corpo desta pessoa: nas costas ou no quadril, a partir do osso *bone, na pose de ligacao. 0 = nao tem lugar. A que vai nas costas de cabeca para baixo
 * (machado, besta, fuzil) tem o cabo atras do ombro da mao que a pega: e ali que a mao chega */
static int mva_rest(const MvRig *r, const MvArm *a, int *bone, SiV *at, SiQ *q) {
    if (fabs(a->tip[0]) + fabs(a->tip[1]) + fabs(a->tip[2]) < 0.01) return 0; const int back = !strcmp(a->bone, "chest"), b = r->map[back ? (r->map[SH_UCHEST] >= 0 ? SH_UCHEST : r->map[SH_CHEST] >= 0 ? SH_CHEST : SH_SPINE) : SH_HIPS]; const double k = r->H / 1.75; const SiV y = si_unit(si_v(a->tip[0], a->tip[1], a->tip[2])), z = mv_orth(fabs(y.z) > 0.9 ? si_v(1, 0, 0) : si_v(0, 0, 1), y);
    *bone = b; *q = si_qcols(si_cross(y, z), y, z); *at = si_v(a->at[0] * k, a->at[1] * k, a->at[2] * k); if (back && a->tip[1] < 0) { const SiV s = si_sub(r->J[r->map[a->h.hand ? SH_RUA : SH_LUA]], r->J[b]); at->x = 0.70 * s.x; at->y = s.y + 0.10 * r->A; } return 1;
}
static int mva_worn(const MvRig *r, const MvPose *p, const MvArm *a, MvAt *o) { int b; SiV at; SiQ q; if (!mva_rest(r, a, &b, &at, &q)) return 0; o->p = si_add(p->P[b], si_qrot(p->D[b], at)); o->q = si_qmul(p->D[b], q); return 1; }
/* a arma no lugar dela ate a mao chegar, e da mao para la ao guardar. t, event: segundos; out: guardando. A mao que chega ao cabo leva a arma enquanto os dedos fecham; arco e lanca,
 * pegos por uma ponta, ainda correm ate o punho */
static MvAt mva_bowat(const MvRig *r, const MvPose *p, const MvArm *a, double t, double event, int out) {
    const MvAt h = mv_weapon_at(r, p, &a->h); MvAt w; if (event <= 0 || !mva_worn(r, p, a, &w)) return h; const int grip = a->tip[1] < 0; const double x = si_clamp(((out ? event - t : t - event) + (grip ? 0.08 : 0)) / (grip ? 0.12 : 0.30), 0, 1), k = x * x * (3 - 2 * x); int b; SiV at; SiQ rq; if (!grip || !mva_rest(r, a, &b, &at, &rq) || b == r->map[SH_HIPS] || at.z > 0) return (MvAt){si_mix(w.p, h.p, k), mv_slerp(w.q, h.q, k)};
    /* das costas: o cabo vai com a mao, mas a cabeca so acompanha depois, e por tras: sobe pelas costas e passa por cima do ombro, nunca por dentro do tronco */
    const double y = si_clamp((out ? event - t : t - event) / 0.30, 0, 1), g = y * y * (3 - 2 * y); const SiV d = si_qrot(w.q, si_v(0, 1, 0)), back = si_qrot(p->D[b], si_unit(si_v(0, 0.35, -1))); const SiQ mid = si_qmul(si_qarc(d, back), w.q); return (MvAt){si_mix(w.p, h.p, k), mv_slerp(mv_slerp(w.q, mid, g), mv_slerp(mid, h.q, g), g)};
}
/* onde a municao fica na arma, com a corda puxada d: no arco, o encaixe na corda e a haste do lado de fora do cabo, por cima da mao; na besta, na canaleta */
static MvAt mva_nocked(const MvArm *a, double d) {
    const SiV n = mv_nock(&a->h, d), y = a->h.str == 1 ? mv_shaft(&a->h, d) : si_v(0, 1, 0), z = mv_orth(a->h.str == 1 ? si_v(0, 1, 0) : si_v(0, 0, 1), y); return (MvAt){a->h.str == 1 ? n : si_add(n, si_v(0, 0.004, -0.008)), si_qcols(si_cross(y, z), y, z)};
}
/* a municao no mundo: presa nos dedos desde a aljava, na corda ate o disparo, e os primeiros metros do voo */
static MvAt mva_ammo(const MvRig *r, const MvPose *p, const MvArm *a) {
    const MvAt w = mv_weapon_at(r, p, &a->h), n = mva_nocked(a, a->h.str == 1 ? si_clamp(p->pull, 0, 1) : p->draw); MvAt o = {si_add(w.p, si_qrot(w.q, n.p)), si_qmul(w.q, n.q)}; if (a->h.str != 1) return o; const double k = si_clamp(p->string, 0, 1);
    if (k < 1 && p->ammo <= 1.001) { const int s = !a->h.hand, hb = r->map[s ? SH_RHAND : SH_LHAND]; const SiV y = si_unit(p->aim), z = mv_orth(fabs(y.y) > 0.95 ? si_v(1, 0, 0) : si_v(0, 1, 0), y); const MvAt f = {si_add(p->P[hb], si_qrot(p->D[hb], mv_hookat(r, s))), si_qcols(si_cross(y, z), y, z)}; o.p = si_mix(f.p, o.p, k); o.q = mv_slerp(f.q, o.q, k); }
    if (p->ammo > 1) o.p = si_add(o.p, si_mul(si_qrot(o.q, si_v(0, 1, 0)), p->ammo - 1)); return o;
}
/* a municao aparece? on: so quando ja esta na arma (o que o jogo precisa); senao, tambem na mao e voando */
static int mva_seen(const MvPose *p, const MvArm *a, int on) { return a->h.str == 1 ? p->ammo > 0.5 && (!on || (p->string > 0.5 && p->ammo <= 1.001)) : p->draw > 0.95 && p->string < 0.5; }
