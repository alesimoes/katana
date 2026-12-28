/* ---------- body/motion_ik.c: cinematica inversa ----------
 * Dois ossos: lei dos cossenos, exata. FABRIK (Aristidou e Lasenby 2011): cadeia de qualquer tamanho, por posicoes.
 * Perna com quatro segmentos: o metatarso recebe a direcao da marcha e os dois ossos de cima resolvem o resto. */
/* joelho entre a (quadril) e t (alvo); pole = lado para onde dobra. Alvo longe demais: estica e devolve a falta em *miss */
static MoV mo_ik2(MoV a, MoV *t, double l1, double l2, MoV pole, double *miss) {
    MoV d = mo_sub(*t, a); double D = mo_len(d); const double max = (l1 + l2) * 0.9995, min = fabs(l1 - l2) * 1.0005 + 1e-9;
    if (D < 1e-9) { d = mo_v(0, -1, 0); D = 1; }
    const MoV u = mo_mul(d, 1 / D); const double L = mo_clamp(D, min, max);
    if (miss) *miss = fabs(D - L);
    *t = mo_mad(a, u, L);
    const double x = (l1 * l1 - l2 * l2 + L * L) / (2 * L), h = sqrt(fmax(0, l1 * l1 - x * x));
    MoV p = mo_mad(pole, u, -mo_dot(pole, u));
    p = mo_len(p) < 1e-9 ? mo_perp(u) : mo_norm(p);
    return mo_mad(mo_mad(a, u, x), p, h);
}
/* p[0..n-1]: juntas; p[0] fica presa; devolve a distancia final ao alvo */
static double mo_fabrik(MoV *p, int n, MoV target, double tol, int iters) {
    double l[16], sum = 0; if (n < 2 || n > 16) return MO_INF;
    for (int i = 0; i + 1 < n; i++) { l[i] = mo_len(mo_sub(p[i + 1], p[i])); sum += l[i]; }
    const MoV base = p[0], d = mo_sub(target, base);
    if (mo_len(d) >= sum) {                                 /* fora do alcance: esticada na direcao do alvo */
        const MoV u = mo_norm(d); for (int i = 0; i + 1 < n; i++) p[i + 1] = mo_mad(p[i], u, l[i]);
        return mo_len(mo_sub(p[n - 1], target));
    }
    for (int k = 0; k < iters && mo_len(mo_sub(p[n - 1], target)) > tol; k++) {
        p[n - 1] = target; for (int i = n - 2; i >= 0; i--) p[i] = mo_mad(p[i + 1], mo_norm(mo_sub(p[i], p[i + 1])), l[i]);
        p[0] = base; for (int i = 0; i + 1 < n; i++) p[i + 1] = mo_mad(p[i], mo_norm(mo_sub(p[i + 1], p[i])), l[i]);
    }
    return mo_len(mo_sub(p[n - 1], target));
}
/* Resolve a perna l para a junta dos dedos em ball. pitch: giro do metatarso em X (positivo = calcanhar sobe);
 * toe: giro dos dedos; ground: rotacao do piso em relacao ao plano. Devolve quanto faltou de alcance. */
static double mo_leg_solve(const MoSkel *s, MoPose *p, const MoLeg *l, MoV ball, double pitch, double toe, MoQ ground) {
    const MoX par = mo_bone_world(s, p, s->b[l->up].parent);
    const MoV hip = mo_xp(par, mo_sub(s->b[l->up].p, s->b[s->b[l->up].parent].p));
    const MoQ qm = mo_qmul(ground, mo_qaxis(mo_v(1, 0, 0), pitch));
    const MoV meta = mo_rot(qm, mo_sub(s->b[l->toe].p, s->b[l->meta].p));
    MoV ank = mo_sub(ball, meta); const MoV want = ank; double miss = 0;
    const MoV fwd = mo_rot(par.q, mo_v(0, 0, l->pole)), knee = mo_ik2(hip, &ank, l->l1, l->l2, fwd, &miss);
    /* eixo lateral do plano da perna: segura a torcao dos ossos */
    const MoV r1 = mo_sub(s->b[l->lo].p, s->b[l->up].p), r2 = mo_sub(s->b[l->meta].p, s->b[l->lo].p);
    MoV lat0 = mo_cross(r1, r2);      /* perna reta no repouso: o eixo X do mundo */
    lat0 = mo_len(lat0) < 0.03 * l->l1 * l->l2 ? mo_v(l->pole, 0, 0) : mo_norm(lat0);
    const MoV w1 = mo_sub(knee, hip), w2 = mo_sub(ank, knee); MoV lat1 = mo_cross(w1, w2);
    lat1 = mo_len(lat1) < 1e-7 * l->l1 * l->l2 ? mo_rot(par.q, lat0) : mo_norm(lat1);
    const MoQ q1 = mo_qbasis(r1, lat0, w1, lat1), q2 = mo_qbasis(r2, lat0, w2, lat1), qt = mo_qmul(ground, mo_qaxis(mo_v(1, 0, 0), toe));
    p->q[l->up] = mo_qmul(mo_qconj(par.q), q1); p->q[l->lo] = mo_qmul(mo_qconj(q1), q2);
    p->q[l->meta] = mo_qmul(mo_qconj(q2), qm); p->q[l->toe] = mo_qmul(mo_qconj(qm), qt);
    return mo_len(mo_sub(want, ank));
}
/* Ajuste dos pes ao terreno, sobre qualquer pose feita para piso plano (o que os motores fazem em tempo de execucao):
 * raio por pe, quadril desce ate o pe mais baixo, cada perna resolvida de novo e o pe alinhado a normal.
 * at: posicao e rotacao do personagem no mundo; pose sai no espaco do personagem. Devolve a maior falta de alcance. */
static double mo_foot_ik(const MoSkel *s, MoPose *p, const MoWorld *w, MoX at, double reach, double max_tilt) {
    MoX x[MO_MAXB]; mo_pose_world(s, p, x);
    double off[MO_MAXL], low = 0, miss = 0; MoQ tilt[MO_MAXL]; MoV ball[MO_MAXL]; double pitch[MO_MAXL], toe[MO_MAXL];
    for (int i = 0; i < s->nl; i++) {
        const MoLeg *l = &s->leg[i]; ball[i] = x[l->toe].p; off[i] = 0; tilt[i] = mo_qid;
        const MoV m = mo_rot(x[l->meta].q, mo_v(0, 0, 1)), t = mo_rot(x[l->toe].q, mo_v(0, 0, 1));
        pitch[i] = atan2(-m.y, m.z); toe[i] = atan2(-t.y, t.z);
        const MoV wp = mo_xp(at, mo_v(ball[i].x, 0, ball[i].z)); MoTrace r;
        if (!mo_world_ray(w, mo_add(wp, mo_v(0, reach, 0)), mo_v(0, -2 * reach, 0), &r)) continue;
        const MoV n = mo_unrot(at.q, r.n); const double ang = acos(mo_clamp(n.y, -1, 1));
        tilt[i] = ang > 1e-9 ? mo_qaxis(mo_cross(mo_v(0, 1, 0), n), fmin(ang, max_tilt)) : mo_qid;
        /* a junta dos dedos fica a uma altura do piso, medida na normal */
        const double hb = s->b[l->toe].p.y; off[i] = r.p.y - at.p.y + hb * (1 / fmax(n.y, 0.2) - 1);
        if (off[i] < low) low = off[i];
    }
    p->pelp.y += low;
    for (int i = 0; i < s->nl; i++) miss = fmax(miss, mo_leg_solve(s, p, &s->leg[i], mo_add(ball[i], mo_v(0, off[i], 0)), pitch[i], toe[i], tilt[i]));
    return miss;
}
