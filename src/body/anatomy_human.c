/* ---------- body/anatomy_human.c: o corpo humano ----------
 * Medidas -> esqueleto -> musculos com volume publicado -> campo -> perimetros acertados contra as medidas. Os numeros sem fonte
 * (posicoes no plano sagital, detalhes do rosto) sao escolhas nossas, feitas para um adulto de 1,756 m e escaladas. */
typedef struct { double a[AD_N]; double H, M, headh, fem, age, child, fat, fat0, muscle_kg, muscle0, mf; } AnDims;
enum { AF_ABD, AF_THIGH, AF_TRICEPS, AF_HIP, AF_CHEST, AF_CALF, AF_FOREARM, AF_NECK, AF_FACE, AF_N };
/* espessura (mm) da gordura subcutanea [mulher com 34 %, homem com 22 % de gordura]; medida em [SAT]: abdomen, coxa, triceps e quadril da mulher,
 * abdomen, coxa e peito do homem. O resto e escolha nossa. */
static const float AN_SAT[AF_N][2] = {{25.2f, 19.1f}, {18.0f, 8.1f}, {17.6f, 8.0f}, {15.8f, 11.0f}, {16.0f, 7.85f}, {10.0f, 5.0f}, {6.0f, 3.0f}, {5.0f, 4.0f}, {3.5f, 3.0f}};
static double an_satmm(const AnDims *d, int site, double fat) { return an_lerp(AN_SAT[site][1] * fat / .224, AN_SAT[site][0] * fat / .34, d->fem) * (d->H / 1.75) * .001; }
/* perimetro previsto para a composicao media -> perimetro para a gordura e o musculo pedidos */
static double an_regirth(const AnDims *d, double g, int site, double visceral, double lean) {
    const double r = g / (2 * M_PI), t0 = fmin(an_satmm(d, site, d->fat0) * visceral, r * .5), t1 = an_satmm(d, site, d->fat) * visceral;
    return 2 * M_PI * ((r - t0) * (1 + (sqrt(d->mf) - 1) * lean) + t1);
}
static void an_dims(const AnParams *p, AnDims *d) {
    memset(d, 0, sizeof *d);
    d->fem = p->female; d->age = p->age; d->H = p->height; d->M = p->mass;
    const double grown = an_smooth(15.5, 19.5, p->age), teen = an_smooth(11, 16, p->age);
    d->child = 1 - an_smooth(4, 17, p->age);
    for (int i = 0; i < AD_N; i++) d->a[i] = an_ansur(i, d->fem, d->H, d->M);
    d->headh = .130 * d->H;
    if (grown < 1) {
        /* crianca: parte de um adulto de referencia e escala cada regiao pela tabela da idade [CPSC] */
        double R[AD_N], S[AD_N]; const double Hr = an_lerp(1.756, 1.628, d->fem), Mr = 22 * Hr * Hr;
        for (int i = 0; i < AD_N; i++) { R[i] = an_ansur(i, d->fem, Hr, Mr); S[i] = 1; }
        const double st = (an_cdc(0, 0, d->age) + an_cdc(0, 1, d->age)) / 2, mt = (an_cdc(1, 0, d->age) + an_cdc(1, 1, d->age)) / 2;
        const double kl = d->H / st, kg = sqrt(d->M / d->H / (mt / st));
        #define AN_C(k) an_child(k, d->age)
        /* diferenca entre os sexos entra com a puberdade: medida do adulto do sexo sobre a media dos dois */
        #define AN_SX(i) an_lerp(1, R[i] / ((an_ansur(i, 0, 1.756, 67.8) + an_ansur(i, 1, 1.628, 58.3)) / 2), teen)
        #define AN_SETG(i, k) S[i] = AN_C(k) * kg * AN_SX(i) / R[i]
        #define AN_SETL(i, k) S[i] = AN_C(k) * kl / R[i]
        const double sit = AN_C(AC_SITTING) * kl, hh = AN_C(AC_HEADHEIGHT) * sqrt(kl), sr = R[AD_SITTINGHEIGHT], hr = .130 * Hr;
        const double leg = (d->H - sit) / (Hr - sr), trk = (sit - hh) / (sr - hr);
        const int legs[] = {AD_TROCHANTERIONHEIGHT, AD_BUTTOCKHEIGHT, AD_CROTCHHEIGHT, AD_LATERALFEMORALEPICONDYLEHEIGHT, AD_TIBIALHEIGHT}, trunk[] = {AD_CERVICALEHEIGHT, AD_SUPRASTERNALEHEIGHT, AD_ACROMIALHEIGHT, AD_AXILLAHEIGHT, AD_CHESTHEIGHT, AD_TENTHRIBHEIGHT, AD_WAISTHEIGHTOMPHALION, AD_ILIOCRISTALEHEIGHT};
        for (int i = 0; i < 5; i++) S[legs[i]] = leg;
        /* acima do assento, o tronco estica desde a altura do assento */
        for (int i = 0; i < 8; i++) { const double y = R[trunk[i]], seat = Hr - sr; S[trunk[i]] = (d->H - sit + (y - seat) * trk) / y; }
        S[AD_SITTINGHEIGHT] = sit / sr;
        AN_SETL(AD_ACROMIONRADIALELENGTH, AC_ACRAD); S[AD_RADIALESTYLIONLENGTH] = S[AD_ACROMIONRADIALELENGTH];
        AN_SETL(AD_HANDLENGTH, AC_HANDLEN); S[AD_PALMLENGTH] = S[AD_HANDLENGTH]; S[AD_HANDBREADTH] = S[AD_HANDLENGTH] * 1.03;
        AN_SETL(AD_FOOTLENGTH, AC_FOOTLEN); S[AD_BALLOFFOOTLENGTH] = S[AD_LATERALMALLEOLUSHEIGHT] = S[AD_FOOTLENGTH]; S[AD_FOOTBREADTHHORIZONTAL] = S[AD_HEELBREADTH] = S[AD_FOOTLENGTH] * 1.05;
        AN_SETG(AD_BIDELTOIDBREADTH, AC_BIDELTOID); S[AD_BIACROMIALBREADTH] = S[AD_BIDELTOIDBREADTH];
        AN_SETG(AD_HIPBREADTH, AC_HIPBREADTH); S[AD_BICRISTALBREADTH] = S[AD_HIPBREADTH];
        AN_SETG(AD_CHESTCIRCUMFERENCE, AC_CHESTCIRC); S[AD_CHESTBREADTH] = S[AD_CHESTDEPTH] = S[AD_CHESTCIRCUMFERENCE];
        AN_SETG(AD_WAISTCIRCUMFERENCE, AC_WAISTCIRC); S[AD_WAISTBREADTH] = S[AD_WAISTDEPTH] = S[AD_WAISTCIRCUMFERENCE];
        AN_SETG(AD_BUTTOCKCIRCUMFERENCE, AC_HIPCIRC); S[AD_BUTTOCKDEPTH] = S[AD_BUTTOCKCIRCUMFERENCE];
        S[AD_NECKCIRCUMFERENCE] = AN_C(AC_NECKBREADTH) * kg / .102 * AN_SX(AD_NECKCIRCUMFERENCE) * .96; S[AD_NECKCIRCUMFERENCEBASE] = S[AD_NECKCIRCUMFERENCE];
        AN_SETG(AD_THIGHCIRCUMFERENCE, AC_THIGHCIRC); S[AD_LOWERTHIGHCIRCUMFERENCE] = S[AD_THIGHCIRCUMFERENCE];
        AN_SETG(AD_CALFCIRCUMFERENCE, AC_CALFCIRC); AN_SETG(AD_ANKLECIRCUMFERENCE, AC_ANKLECIRC);
        AN_SETG(AD_BICEPSCIRCUMFERENCEFLEXED, AC_ARMCIRC); S[AD_BICEPSCIRCUMFERENCEFLEXED] *= 1.09; AN_SETG(AD_FOREARMCIRCUMFERENCEFLEXED, AC_FOREARMCIRC); S[AD_FOREARMCIRCUMFERENCEFLEXED] *= 1.05;
        S[AD_WRISTCIRCUMFERENCE] = S[AD_ANKLECIRCUMFERENCE] * .97;
        AN_SETL(AD_HEADCIRCUMFERENCE, AC_HEADCIRC); S[AD_HEADCIRCUMFERENCE] /= kl;
        const int hd[] = {AD_HEADBREADTH, AD_HEADLENGTH, AD_BIZYGOMATICBREADTH, AD_INTERPUPILLARYBREADTH, AD_TRAGIONTOPOFHEAD, AD_EARLENGTH, AD_EARBREADTH, AD_EARPROTRUSION};
        for (int i = 0; i < 8; i++) S[hd[i]] = S[AD_HEADCIRCUMFERENCE];
        S[AD_MENTONSELLIONLENGTH] = hh / hr; S[AD_BIZYGOMATICBREADTH] *= an_lerp(1, .95, d->child);
        for (int i = 0; i < AD_N; i++) d->a[i] = an_lerp(R[i] * S[i], d->a[i], grown);
        d->headh = an_lerp(hh, d->headh, grown);
        #undef AN_C
        #undef AN_SX
        #undef AN_SETG
        #undef AN_SETL
    }
    d->fat0 = an_fatpred(d->fem, d->age, d->H, d->M); d->muscle0 = an_musclepred(d->fem, d->age, d->H, d->M, d->fat0);
    if (p->fat >= 0) d->fat = p->fat; else d->fat = an_clamp(d->fat0 - (p->muscle - 1) * d->muscle0 / d->M, .05, .65);
    d->muscle_kg = p->muscle != 1 ? d->muscle0 * p->muscle : d->muscle0 + .55 * (d->fat0 - d->fat) * d->M;
    d->muscle_kg = an_clamp(d->muscle_kg, .15 * d->M, .72 * d->M * (1 - d->fat)); d->mf = d->muscle_kg / d->muscle0;
    double *a = d->a;
    #define AN_RG(i, s, v, l) a[i] = an_regirth(d, a[i], s, v, l)
    const double w0 = a[AD_WAISTCIRCUMFERENCE], h0 = a[AD_BUTTOCKCIRCUMFERENCE], c0 = a[AD_CHESTCIRCUMFERENCE];
    AN_RG(AD_WAISTCIRCUMFERENCE, AF_ABD, 1.6, .15); AN_RG(AD_BUTTOCKCIRCUMFERENCE, AF_HIP, 1.2, .6); AN_RG(AD_CHESTCIRCUMFERENCE, AF_CHEST, 1.2, .7);
    AN_RG(AD_THIGHCIRCUMFERENCE, AF_THIGH, 1, 1); AN_RG(AD_LOWERTHIGHCIRCUMFERENCE, AF_THIGH, .7, 1); AN_RG(AD_CALFCIRCUMFERENCE, AF_CALF, 1, .9); AN_RG(AD_BICEPSCIRCUMFERENCEFLEXED, AF_TRICEPS, .7, 1.1); AN_RG(AD_FOREARMCIRCUMFERENCEFLEXED, AF_FOREARM, 1, .9); AN_RG(AD_NECKCIRCUMFERENCE, AF_NECK, 1, .8); AN_RG(AD_NECKCIRCUMFERENCEBASE, AF_NECK, 1, .7);
    a[AD_WAISTBREADTH] *= an_lerp(1, a[AD_WAISTCIRCUMFERENCE] / w0, .9); a[AD_WAISTDEPTH] *= pow(a[AD_WAISTCIRCUMFERENCE] / w0, 1.15);
    a[AD_HIPBREADTH] *= a[AD_BUTTOCKCIRCUMFERENCE] / h0; a[AD_BUTTOCKDEPTH] *= a[AD_BUTTOCKCIRCUMFERENCE] / h0; a[AD_CHESTBREADTH] *= a[AD_CHESTCIRCUMFERENCE] / c0; a[AD_CHESTDEPTH] *= a[AD_CHESTCIRCUMFERENCE] / c0;
    a[AD_BIDELTOIDBREADTH] *= 1 + .35 * (sqrt(d->mf) - 1);
    #undef AN_RG
}
/* musculo: fuso com o volume dado; sai no campo e na lista. out = para onde fica a espessura; flat = largura/espessura; push = quanto o eixo sai do osso */
typedef struct { AnBody *b; AnField *f; double vs, blend; int src; double vis; } AnMus;      /* vis: fracao do volume que aparece como relevo proprio (0 = toda) */
static void an_musc(AnMus *m, const char *name, int grp, int b0, int b1, AnV p0, AnV p1, AnV out, double cm3, double flat, double mid) {
    const double L = an_len(an_sub(p1, p0)), V = cm3 * 1e-6 * m->vs, rt = sqrt(V / (M_PI * L * .4076 * flat)), rw = rt * flat;
    if (m->b->nm + 2 <= AN_MAXMUSC) for (int s = 0; s < 2; s++) {
        AnMuscle *u = &m->b->musc[m->b->nm++]; int bb[2] = {b0, b1};
        for (int k = 0; k < 2 && s; k++) { char n[24]; snprintf(n, sizeof n, "%s", m->b->bone[bb[k]].name); const size_t l = strlen(n); if (l > 2 && !strcmp(n + l - 2, "_L")) { n[l - 1] = 'R'; const int r = an_bone(m->b, n); if (r >= 0) bb[k] = r; } }
        snprintf(u->name, sizeof u->name, "%.24s_%c", name, s ? 'R' : 'L'); u->b0 = bb[0]; u->b1 = bb[1];
        an_to3(u->p0, an_tolocal(&m->b->bone[bb[0]], an_side(p0, s ? -1 : 1))); an_to3(u->p1, an_tolocal(&m->b->bone[bb[1]], an_side(p1, s ? -1 : 1)));
        u->vol = (float)V; u->len = (float)L; u->belly = (float)sqrt(rt * rw); u->src = m->src;
    }
    if (grp >= 0 && m->vis > 0) { const double q = sqrt(m->vis); an_spin(m->f, grp, b0, p0, p1, out, rw * q, rt * q, mid, m->blend); }
    else if (grp >= 0) an_spin(m->f, grp, b0, p0, p1, out, rw, rt, mid, m->blend);
}
/* expoente da secao que da o perimetro pedido com meias medidas dadas */
static double an_expo(double w, double f, double b, double girth) {
    double lo = 1.7, hi = 6;
    for (int i = 0; i < 24; i++) {
        const double n = (lo + hi) / 2; double g = 0, px = w, py = 0;
        for (int k = 1; k <= 64; k++) { const double a = 2 * M_PI * k / 64, c = cos(a), s = sin(a), r = pow(pow(fabs(c), n) + pow(fabs(s), n), -1 / n), x = w * r * c, y = (s > 0 ? f : b) * r * s; g += hypot(x - px, y - py); px = x; py = y; }
        if (g < girth) lo = n; else hi = n;
    }
    return (lo + hi) / 2;
}
#define AN_KEYS(a, b, fr, c0, c1, bl, ...) do { const AnKey k_[] = {__VA_ARGS__}; an_tube(f, grp, bone, a, b, fr, k_, (int)(sizeof k_ / sizeof *k_), c0, c1, bl); } while (0)

/* cabeca: medidas em fracoes de fs (altura) e de ws (largura) do rosto adulto; top = y do vertice, zt = z do tragus */
static void an_human_head(AnBody *b, AnField *f, const AnDims *d, int gneck, double zt, double *eyer, AnV *eyec) {
    const double *a = d->a, top = d->H, hh = d->headh, fs = hh / .228, W = a[AD_HEADBREADTH] / 2, D = a[AD_HEADLENGTH], ws = W / .077, ds = D / .200, chin = top - hh, ch = d->child, fe = d->fem * an_smooth(10, 17, d->age), ma = (1 - d->fem) * an_smooth(12, 18, d->age);
    const double fat = 1 + 1.1 * (d->fat - .2), bz = a[AD_BIZYGOMATICBREADTH] / 2;
    const int bone = an_bone(b, "head"), jaw = an_bone(b, "jaw"), grp = an_group(f, gneck, .022 * fs); const AnV Z = {0, 0, 1};
    const double low = an_lerp(1, .86, ch);           /* crianca: terco inferior do rosto menor */
    #define AN_Y(mm) (chin + (mm) * .001 * fs * low)
    const double ye = chin + (.112 - .012 * ch) * fs * an_lerp(1, .96, ch), zf = zt + .098 * ds - .004 * ds * ch;      /* ye: olhos; zf: plano da testa */
    /* cranio: elipsoide largo atras e testa */
    const double cy = top - .083 * fs * an_lerp(1, 1.06, ch), cr = top - cy;
    an_ell(f, AN_ELL, grp, bone, an_v(0, cy, zt - .004 * ds), an_v(1, 0, 0), Z, W * 1.0, D * .492, cr, 0);
    an_ell(f, AN_ELL, grp, bone, an_v(0, cy - .012 * fs, zt - .030 * ds), an_v(1, 0, 0), Z, W * .97, D * .355, cr * .80, .02 * fs);
    /* rosto: tubo vertical do queixo a testa, eixo recuado */
    const double za = zt + .046 * ds, F = zf - za, jw = an_lerp(1, .94, fe) * (1 + .05 * ma) * fat * an_lerp(1, 1.04, ch);
    const AnV A = an_v(0, chin, za), B = an_v(0, chin + .150 * fs, za);
    #define AN_T(mm) ((mm) / 150. * low)
    AN_KEYS(A, B, Z, 
        .010 * fs, .035 * fs, .026 * fs,
        {AN_T(9), .0225 * ws * jw * (1 + .12 * ma), F * .86, .020 * ds, 2.3, 0, 0},
        {AN_T(26), .0385 * ws * jw, F * .845, .034 * ds, 2.25, 0, 0},
        {AN_T(47), .0468 * ws * jw, F * .87, .045 * ds, 2.25, 0, 0},
        {AN_T(68), .0575 * ws * fat, F * .87, .050 * ds, 2.25, 0, 0},
        {AN_T(92), bz * .955, F * .83, .055 * ds, 2.35, 0, 0},
        {(ye - chin) / (.150 * fs), bz * .94, F * .80, .060 * ds, 2.5, 0, 0},
        {(ye - chin) / (.150 * fs) + .15, W * .84, F * .965, .060 * ds, 2.5, 0, 0},
        {1.0, W * .80, F * .87, .060 * ds, 2.3, 0, 0});
    /* mandibula: do angulo ao queixo */
    an_cap(f, grp, jaw, an_v(.0445 * ws * jw, AN_Y(47), zt + .020 * ds), an_v(.016 * ws * jw, AN_Y(11), zt + .070 * ds), .0120 * fs, .0110 * fs, .024 * fs);
    an_ell(f, AN_ELL, grp, jaw, an_v(0, AN_Y(11.5), za + F * .79), an_v(1, 0, 0), Z, .0165 * ws * (1 + .15 * ma), .0100 * ds, .0110 * fs, .010 * fs);
    /* parotida: enche o vao entre a mandibula, a orelha e o pescoco */
    an_cap(f, grp, bone, an_v(bz - .0195 * fs, AN_Y(100), zt + .010 * ds), an_v(.0375 * ws * jw, AN_Y(48), zt + .004 * ds), .0190 * fs, .0165 * fs, .020 * fs);
    /* malares, bochechas */
    an_ell(f, AN_ELL, grp, bone, an_v(.0410 * ws, AN_Y(90), za + F * .50), an_v(.8, 0, -.6), an_v(.6, 0, .8), .020 * ws, .0105 * ds, .0110 * fs, .018 * fs);
    an_ell(f, AN_ELL, grp, bone, an_v(.036 * ws, AN_Y(60), za + F * .56), an_v(1, 0, 0), Z, .0150 * ws * fat, .0145 * ds * fat, .019 * fs, .018 * fs);
    /* arcada das sobrancelhas */
    an_cap(f, grp, bone, an_v(.010 * ws, ye + .0165 * fs, zf - .0085 * ds), an_v(.040 * ws, ye + .0175 * fs, zf - .0215 * ds), .0068 * fs * (1 + .22 * ma), .0058 * fs, .010 * fs);
    /* orbita, palpebras e abertura */
    const double er = .0120 * an_lerp(1, .97, ch) * pow(fs, .35), ex = a[AD_INTERPUPILLARYBREADTH] / 2, ez = zf - .0245 * ds;
    const AnV e = an_v(ex, ye, ez); *eyer = er; *eyec = e;
    an_ell(f, AN_CUT, grp, bone, an_v(ex * .985, ye + .001 * fs, zf + .0005 * ds), an_v(1, 0, -.22), Z, .0185 * ws, .0125 * ds, .0112 * fs, .008 * fs);
    an_ball(f, grp, bone, e, er + .0017 * fs, .0035 * fs);
    an_cap(f, grp, bone, an_v(ex - .012 * ws, ye + .0072 * fs, ez + er * .86), an_v(ex + .014 * ws, ye + .0062 * fs, ez + er * .56), .0022 * fs, .0022 * fs, .004 * fs);      /* dobra da palpebra de cima */
    const double op = (.0049 + .0006 * fe + .0010 * ch) * fs;
    an_ell(f, AN_CUT, grp, bone, an_v(ex + .0005, ye + .0002, ez + er * 1.05), an_v(1, .06, -.18), Z, .0140 * ws, .0125, op, .0010 * fs);
    /* nariz */
    const double nl = an_lerp(1, .72, ch) * an_lerp(1, .92, fe), nz = zf + (.0205 * nl - .0015) * ds, ny = AN_Y(72) + .003 * ch;
    an_cap(f, grp, bone, an_v(0, ye + .010 * fs, zf - .0095 * ds), an_v(0, ny + .006 * fs, nz - .0085 * ds), .0068 * fs * nl, .0078 * fs * nl, .008 * fs);
    an_cap(f, grp, bone, an_v(0, ye + .004 * fs, zf - .0170 * ds), an_v(0, ny + .003 * fs, zf - .0085 * ds), .0095 * fs * nl, .0140 * fs * nl, .010 * fs);      /* base do nariz, encostada no rosto */
    an_ell(f, AN_ELL, grp, bone, an_v(0, ny, nz - .0095 * ds), an_v(1, 0, 0), Z, .0098 * ws * nl, .0098 * ds * nl, .0082 * fs * nl, .006 * fs);
    an_ell(f, AN_ELL, grp, bone, an_v(.0112 * ws * nl, ny - .001 * fs, nz - .0195 * ds), an_v(1, 0, 0), Z, .0066 * ws * nl, .0100 * ds * nl, .0072 * fs * nl, .005 * fs);
    an_ell(f, AN_CUT, grp, bone, an_v(.0062 * ws * nl, ny - .0088 * fs * nl, nz - .0150 * ds), an_v(1, 0, 0), Z, .0036 * ws * nl, .0058 * ds * nl, .0042 * fs, .0020 * fs);
    /* boca: dois labios que se tocam; a linha entre eles e o encontro sem fusao */
    const double mz = za + F * .815, my = AN_Y(47.5), lip = 1 + .12 * fe, mw = .0225 * ws * an_lerp(1, .90, ch);
    an_cap(f, grp, bone, an_v(0, my + .0050 * fs, mz + .0030 * ds), an_v(mw, my + .0010 * fs, mz - .0030 * ds), .0054 * fs * lip, .0032 * fs, .0050 * fs);
    an_cap(f, grp, jaw, an_v(0, my - .0056 * fs, mz + .0022 * ds), an_v(mw * .90, my - .0016 * fs, mz - .0026 * ds), .0060 * fs * lip, .0032 * fs, .0050 * fs);
    an_ell(f, AN_CUT, grp, bone, an_v(0, my, mz + .0120 * ds), an_v(1, 0, 0), Z, mw * 1.25, .0100 * ds, .0010 * fs, .0020 * fs);
    /* orelha: lamina inclinada, com a concha cavada */
    const double el = a[AD_EARLENGTH] / 2, ew = a[AD_EARBREADTH] / 2, ty = top - a[AD_TRAGIONTOPOFHEAD]; const AnV en = an_unit(an_v(.90, 0, .42)), eu = an_unit(an_v(-.05, 1, -.22)), ec = an_v(W * .985 + .004 * ws, ty + .006 * fs, zt - .014 * ds);
    an_ell(f, AN_ELL, grp, bone, ec, en, eu, .0050 * ws, el, ew * 1.08, .0055 * fs);
    an_ell(f, AN_CUT, grp, bone, an_add(an_mad(ec, en, .0064 * ws), an_v(0, .003 * fs, .004 * ds)), en, eu, .0066 * ws, el * .70, ew * .70, .0022 * fs);
    an_ell(f, AN_ELL, grp, bone, an_add(an_mad(ec, en, .0010 * ws), an_v(0, .001 * fs, -.0035 * ds)), en, eu, .0042 * ws, el * .46, ew * .22, .003 * fs);
    #undef AN_Y
    #undef AN_T
    /* limite: a testa e o cranio contam para o perimetro da cabeca; an_human confere */
}
static void an_human_hand(AnBody *b, AnField *f, const AnDims *d, int garm, AnV wj, AnV w, AnV front, double k) {
    const double *a = d->a, HL = a[AD_HANDLENGTH], hb = a[AD_HANDBREADTH], s = HL / .193, pal = a[AD_PALMLENGTH]; const AnV out = an_cross(w, front);      /* dorso da mao: para fora */
    const AnV dorsal = out.x > 0 ? out : an_mul(out, -1); const int grp = an_group(f, garm, .010 * s), bone = an_bone(b, "hand_L"); const double thick = .0145 * s * k;
    /* palma: largura ao longo de front (polegar para a frente) */
    #define AN_H(L, F, D) an_mad(an_mad(an_mad(wj, w, L), front, F), dorsal, D)
    AN_KEYS(wj, an_mad(wj, w, pal), front, .010 * s, .008 * s, .008 * s, {-.05, thick * 1.10, a[AD_WRISTCIRCUMFERENCE] * .172, a[AD_WRISTCIRCUMFERENCE] * .172, 2.2, 0, 0}, {.25, thick * 1.08, hb * .43, hb * .45, 2.6, 0, 0}, {.60, thick, hb * .47, hb * .485, 2.9, 0, 0}, {.90, thick * .86, hb * .475, hb * .475, 3.0, 0, 0});
    an_spin(f, grp, bone, AN_H(.012 * s, .020 * s, -.010 * s), AN_H(pal * .74, hb * .34, -.012 * s), an_mul(dorsal, -1), .0155 * s, .0125 * s, .45, .010 * s);      /* tenar */
    an_spin(f, grp, bone, AN_H(.012 * s, -.022 * s, -.008 * s), AN_H(pal * .80, -hb * .37, -.008 * s), an_mul(dorsal, -1), .0120 * s, .0115 * s, .45, .010 * s);     /* hipotenar */
    static const char *const fn[5] = {"index", "middle", "ring", "pinky", "thumb"};
    /* comprimentos das falanges e raios em fracao do comprimento da mao: proporcoes escolhidas, sem fonte conferida */
    static const double PH[5][3] = {{.206, .120, .092}, {.231, .140, .098}, {.214, .134, .097}, {.170, .095, .088}, {.172, .134, 0}}, FX[4] = {.345, .115, -.120, -.345}, FL[4] = {1.0, 1.02, .975, .895}, RD[5] = {.0090, .0092, .0087, .0076, .0106}, SP[4] = {6.0, 1.5, -3.5, -9.0};
    for (int i = 0; i < 5; i++) {
        char n[24]; AnV q, dir, nrm = an_mul(dorsal, -1); double r = RD[i] * s * k; const int g = an_group(f, grp, .0045 * s); const int nph = i == 4 ? 2 : 3;
        if (i < 4) { q = AN_H(pal * FL[i] - .008 * s, hb * FX[i], .002 * s); dir = an_rot(w, dorsal, 0); dir = an_unit(an_mad(w, front, tan(SP[i] * M_PI / 180))); dir = an_unit(an_mad(dir, dorsal, -.05)); }
        else { q = AN_H(pal * .47, hb * .47, -.012 * s); dir = an_unit(an_add(an_add(an_mul(w, .80), an_mul(front, .54)), an_mul(dorsal, -.24))); nrm = an_unit(an_add(an_mul(dorsal, -.55), an_mul(front, -.75))); }
        snprintf(n, sizeof n, "%s_%d_L", fn[i], i == 4 ? 2 : 1); int bn = an_bone(b, n);
        for (int j = 0; j < nph; j++) {
            const double L = PH[i][j] * HL * .985, r1 = r * (j == nph - 1 ? .80 : .93); const AnV e = an_mad(q, dir, j == nph - 1 ? L - r1 * .9 : L);
            an_cap(f, g, bn, q, e, r, r1, .003 * s);
            an_ball(f, g, bn, an_mad(q, nrm, -.0004 * s), r * 1.05, .003 * s);                       /* junta */
            if (j < nph - 1) { bn = bn + 2 < b->nb ? bn + 2 : bn; }
            q = an_mad(q, dir, L); r = r1 * 1.01; dir = an_unit(an_mad(dir, nrm, .06));                /* dedos quase retos, com a curva de repouso */
        }
        if (i == 4) an_cap(f, grp, an_bone(b, "thumb_1_L"), AN_H(.022 * s, .018 * s, -.010 * s), AN_H(pal * .47, hb * .47, -.012 * s), .0125 * s * k, .0108 * s * k, .010 * s);
    }
    #undef AN_H
}
/* ossos da mao, na mesma geometria da carne acima */
static void an_human_handbones(AnBody *b, const AnDims *d, int hl, int hr, AnV wj, AnV w, AnV front, AnV dorsal) {
    const double *a = d->a, HL = a[AD_HANDLENGTH], hb = a[AD_HANDBREADTH], s = HL / .193, pal = a[AD_PALMLENGTH];
    static const char *const fn[5] = {"index", "middle", "ring", "pinky", "thumb"}; static const double PH[5][3] = {{.206, .120, .092}, {.231, .140, .098}, {.214, .134, .097}, {.170, .095, .088}, {.172, .134, 0}}, FX[4] = {.345, .115, -.120, -.345}, FL[4] = {1.0, 1.02, .975, .895}, SP[4] = {6.0, 1.5, -3.5, -9.0};
    #define AN_H(L, F, D) an_mad(an_mad(an_mad(wj, w, L), front, F), dorsal, D)
    for (int i = 0; i < 5; i++) {
        AnV q, dir, nrm = an_mul(dorsal, -1); int pl = hl, pr = hr;
        if (i < 4) { q = AN_H(pal * FL[i] - .008 * s, hb * FX[i], .002 * s); dir = an_unit(an_mad(w, front, tan(SP[i] * M_PI / 180))); dir = an_unit(an_mad(dir, dorsal, -.05)); }
        else {
            q = AN_H(pal * .47, hb * .47, -.012 * s); dir = an_unit(an_add(an_add(an_mul(w, .80), an_mul(front, .54)), an_mul(dorsal, -.24))); nrm = an_unit(an_add(an_mul(dorsal, -.55), an_mul(front, -.75)));
            const AnV q0 = AN_H(.022 * s, .018 * s, -.010 * s); an_pair(b, "thumb_1", "finger", hl, hr, q0, q, an_cross(an_unit(an_sub(q, q0)), nrm), &pl, &pr); an_lim2(b, pl, pr, -15, 45, -15, 15, -30, 30, AN_SRC_DERIVED);
        }
        for (int j = i == 4 ? 1 : 0; j < 3; j++) {
            char n[24]; snprintf(n, sizeof n, "%s_%d", fn[i], j + 1); const AnV e = an_mad(q, dir, PH[i][i == 4 ? j - 1 : j] * HL * .985);
            int L, R; an_pair(b, n, "finger", pl, pr, q, e, an_cross(dir, nrm), &L, &R); pl = L; pr = R;
            /* 90, 100 e 80 graus: tabela da Universidade Queen's; extensao e afastamento escolhidos */
            if (i == 4) an_lim2(b, L, R, j == 1 ? -10 : -15, j == 1 ? 55 : 80, 0, 0, j == 1 ? -10 : 0, j == 1 ? 10 : 0, AN_SRC_CHOSEN);
            else an_lim2(b, L, R, j ? 0 : -20, j == 0 ? 90 : j == 1 ? 100 : 80, 0, 0, j ? 0 : -18, j ? 0 : 18, AN_SRC_PUBLISHED);
            q = e; dir = an_unit(an_mad(dir, nrm, .06));
        }
    }
    #undef AN_H
}

typedef struct { AnV hj, kj, aj, heel, toe, ball, sj, ej, wj, w, front, dorsal, wh; double yS1, yC7, ysk, zt; int gt, gl, ga, gn, wt, wth, wsh, wua, wfa, wn; } AnHum;

static void an_human_bones(AnBody *b, const AnDims *d, AnHum *h) {
    const double *a = d->a, H = d->H, s = H / 1.756, cd = a[AD_CHESTDEPTH] / .254; const AnV X = {1, 0, 0}, mX = {-1, 0, 0}; int L, R;
    const int old = d->age > 60; const double ky = old ? an_clamp((d->age - 60) / 30, 0, 1) * .018 * s : 0;       /* cifose da idade: escolhida */
    /* articulacoes; correcoes das referencias osseas para os centros articulares de [LEVA], proporcionais ao segmento */
    const double hipx = a[AD_BICRISTALBREADTH] * .315, legd = .1405;
    h->hj = an_v(hipx, a[AD_TROCHANTERIONHEIGHT] + .003 * s, 0);
    const double ya = a[AD_LATERALMALLEOLUSHEIGHT] * .88, yk = a[AD_LATERALFEMORALEPICONDYLEHEIGHT];
    h->aj = an_v(hipx + (h->hj.y - ya) * legd, ya, -.028 * s); h->kj = an_mix(h->hj, h->aj, (h->hj.y - yk) / (h->hj.y - ya)); h->kj.z += .014 * s;
    const double FLn = a[AD_FOOTLENGTH]; h->wh = an_unit(an_v(.12, 0, 1)); h->heel = an_mad(an_v(h->aj.x, 0, h->aj.z), h->wh, -.205 * FLn); h->toe = an_mad(h->heel, h->wh, FLn); h->ball = an_mad(h->heel, h->wh, a[AD_BALLOFFOOTLENGTH] * .97); h->ball.y = .026 * FLn / .271;
    const double yS1 = a[AD_ILIOCRISTALEHEIGHT] - .030 * s, yC7 = a[AD_CERVICALEHEIGHT] - .008 * s, ty = H - a[AD_TRAGIONTOPOFHEAD], ysk = ty - .014 * d->headh / .228;
    h->zt = .012 * s + ky * 1.2; h->yS1 = yS1; h->yC7 = yC7; h->ysk = ysk;
    const AnV hipc = an_v(0, h->hj.y, -.004 * s), S1 = an_v(0, yS1, -.040 * cd), L2 = an_v(0, an_lerp(yS1, yC7, .33), -.036 * cd), T9 = an_v(0, an_lerp(yS1, yC7, .58), -.062 * cd - ky * .3), C7 = an_v(0, yC7, -.040 * cd + ky * .4), sk = an_v(0, ysk, h->zt - .012 * s), C4 = an_add(an_mix(C7, sk, .5), an_v(0, 0, .004 * s));
    const int root = an_newbone(b, "root", "root", -1, an_v(0, 0, 0), an_v(0, 0, .15 * s), X);
    const int pel = an_newbone(b, "pelvis", "pelvis", root, hipc, S1, X); an_lim(b, pel, -180, 180, -180, 180, -180, 180, AN_SRC_CHOSEN);
    /* coluna: totais de 48 flexao, 25 extensao, 25 lateral, 30 rotacao (Physiopedia, toracolombar), repartidos por nos */
    const int s1 = an_newbone(b, "spine_1", "spine", pel, S1, L2, X), s2 = an_newbone(b, "spine_2", "spine", s1, L2, T9, X), ct = an_newbone(b, "chest", "chest", s2, T9, C7, X);
    an_lim(b, s1, -12, 26, -5, 5, -10, 10, AN_SRC_DERIVED); an_lim(b, s2, -8, 12, -10, 10, -9, 9, AN_SRC_DERIVED); an_lim(b, ct, -5, 10, -15, 15, -6, 6, AN_SRC_DERIVED);
    /* pescoco e cabeca: 60 flexao, 75 extensao, 45 lateral, 80 rotacao */
    const int n1 = an_newbone(b, "neck_1", "neck", ct, C7, C4, X), n2 = an_newbone(b, "neck_2", "neck", n1, C4, sk, X), hd = an_newbone(b, "head", "head", n2, sk, an_v(0, H, h->zt - .010 * s), X);
    an_lim(b, n1, -30, 25, -15, 15, -18, 18, AN_SRC_DERIVED); an_lim(b, n2, -20, 15, -25, 25, -15, 15, AN_SRC_DERIVED); an_lim(b, hd, -25, 20, -40, 40, -12, 12, AN_SRC_DERIVED);
    const double hs = d->headh / .228; const int jw = an_newbone(b, "jaw", "jaw", hd, an_v(0, ty - .010 * hs, h->zt + .012 * hs), an_v(0, H - d->headh + .010 * hs, h->zt + .080 * a[AD_HEADLENGTH] / .2), X); an_lim(b, jw, 0, 30, -5, 5, -3, 3, AN_SRC_CHOSEN);
    /* braco: acromio -> ombro, 45 graus de afastamento */
    const AnV acr = an_v(a[AD_BIACROMIALBREADTH] / 2, a[AD_ACROMIALHEIGHT], -.030 * cd); const double ar = a[AD_ACROMIONRADIALELENGTH], rs = a[AD_RADIALESTYLIONLENGTH];
    h->w = an_unit(an_v(1, -1, 0)); h->front = an_v(0, 0, 1); h->dorsal = an_unit(an_v(1, 1, 0));
    h->sj = an_add(acr, an_v(-.030 * s, -.0345 * ar / .335, .006 * s)); const double ua = ar * (1 - (.0345 + .0143) / .335), fa = rs * (1 + (.0155 + .0015) / .268);
    h->ej = an_mad(h->sj, h->w, ua); h->wj = an_mad(h->ej, h->w, fa); h->wj.z += .012 * s; const AnV wf = an_unit(an_sub(h->wj, h->ej)); const double hl = a[AD_HANDLENGTH] * .985;
    const AnV sc = an_v(.022 * s, a[AD_SUPRASTERNALEHEIGHT] - .004 * s, .038 * cd); int cL, cR, uL, uR, fL, fR, hL, hR;
    an_pair(b, "clavicle", "girdle", ct, ct, sc, h->sj, an_v(0, 0, 1), &cL, &cR); an_lim2(b, cL, cR, -10, 40, -30, 10, -20, 25, AN_SRC_CHOSEN);
    an_pair(b, "upper_arm", "fore_1", cL, cR, h->sj, h->ej, an_mul(h->dorsal, -1), &uL, &uR);
    /* eixo X: elevacao para a frente; Z: afastamento. O repouso ja gasta 45 graus de afastamento */
    const double fe = d->fem, ag = d->age; an_lim2(b, uL, uR, -55, an_rom(AR_SHFLEX, fe, ag) - 20, -90, 60, -60, 130, AN_SRC_DERIVED);
    an_pair(b, "forearm", "fore_2", uL, uR, h->ej, h->wj, an_mul(h->dorsal, -1), &fL, &fR); an_lim2(b, fL, fR, -an_rom(AR_ELEXT, fe, ag), an_rom(AR_ELFLEX, fe, ag), -an_rom(AR_SUP, fe, ag), an_rom(AR_PRON, fe, ag), 0, 0, AN_SRC_PUBLISHED);
    an_pair(b, "hand", "fore_3", fL, fR, h->wj, an_mad(h->wj, wf, a[AD_PALMLENGTH]), an_cross(wf, an_mul(h->dorsal, -1)), &hL, &hR); (void)hl; an_lim2(b, hL, hR, -70, 80, 0, 0, -20, 35, AN_SRC_DERIVED);
    an_human_handbones(b, d, hL, hR, h->wj, wf, h->front, h->dorsal);
    int tL, tR, kL, kR, oL, oR;
    an_pair(b, "thigh", "hind_1", pel, pel, h->hj, h->kj, mX, &tL, &tR); an_lim2(b, tL, tR, -an_rom(AR_HIPEXT, fe, ag), an_rom(AR_HIPFLEX, fe, ag), -42, 44, -22, 25, AN_SRC_PUBLISHED);
    an_pair(b, "shin", "hind_2", tL, tR, h->kj, h->aj, X, &kL, &kR); an_lim2(b, kL, kR, -an_rom(AR_KNEEEXT, fe, ag), an_rom(AR_KNEEFLEX, fe, ag), -10, 10, 0, 0, AN_SRC_PUBLISHED);
    an_pair(b, "foot", "hind_3", kL, kR, h->aj, h->ball, mX, &oL, &oR); an_lim2(b, oL, oR, -an_rom(AR_PLANTAR, fe, ag), an_rom(AR_DORSI, fe, ag), -10, 10, -20, 20, AN_SRC_PUBLISHED);
    an_pair(b, "toes", "hind_4", oL, oR, h->ball, an_mad(h->toe, an_v(0, 1, 0), .012 * s), mX, &L, &R); an_lim2(b, L, R, -40, 60, 0, 0, 0, 0, AN_SRC_CHOSEN);
}

static double an_human_field(AnBody *b, AnField *f, const AnDims *d, AnHum *h, AnV *eye, double *eyer) {
    const double *a = d->a, H = d->H, s = H / 1.756, fe = d->fem * an_smooth(11, 17, d->age); const AnV X = {1, 0, 0}, Z = {0, 0, 1};
    const double cd = a[AD_CHESTDEPTH], cb = a[AD_CHESTBREADTH] / 2, wb = a[AD_WAISTBREADTH] / 2, wd = a[AD_WAISTDEPTH], hb = a[AD_HIPBREADTH] / 2, bd = a[AD_BUTTOCKDEPTH], ba = a[AD_BIACROMIALBREADTH] / 2;
    const double soft = .006 * s + .55 * an_satmm(d, AF_CHEST, d->fat);        /* fusao: gordura apaga o relevo */
    /* volumes: [HOLZ] media de 5 homens e 5 mulheres (musculo de referencia 27 kg, media de Janssen 2000); [HAND] 8 mulheres (21 kg) */
    AnMus up = {b, f, d->muscle_kg / 27 * an_lerp(1.06, .93, d->fem), soft, AN_SRC_DERIVED, 0}, lo = {b, f, d->muscle_kg / 21 * an_lerp(.90, 1, d->fem), soft, AN_SRC_DERIVED, 0}, own = {b, f, d->muscle_kg / 27, soft, AN_SRC_CHOSEN, 0};
    #define AN_B(n) an_bone(b, n)
    const int pel = AN_B("pelvis"), sp1 = AN_B("spine_1"), sp2 = AN_B("spine_2"), ct = AN_B("chest"), nk1 = AN_B("neck_1"), hd = AN_B("head"), clav = AN_B("clavicle_L"), ua = AN_B("upper_arm_L"), fa = AN_B("forearm_L"), hn = AN_B("hand_L"), th = AN_B("thigh_L"), sh = AN_B("shin_L"), ft = AN_B("foot_L"), to = AN_B("toes_L");
    /* ---- tronco: um tubo vertical com as larguras e profundidades medidas; o expoente fecha o perimetro ---- */
    int grp = h->gt = an_group(f, 0, 0), bone;
    const double y0 = a[AD_CROTCHHEIGHT] - .020 * s, y1 = a[AD_SUPRASTERNALEHEIGHT] + .012 * s, T = y1 - y0, yb = a[AD_BUTTOCKHEIGHT], yw = a[AD_WAISTHEIGHTOMPHALION], yr = a[AD_TENTHRIBHEIGHT], yc = a[AD_CHESTHEIGHT], yx = a[AD_AXILLAHEIGHT];
    const double zb = -.555 * bd, zw = -.100 * s - .10 * (wd - .22 * s), zc = -.505 * cd;      /* costas em cada altura */
    const double belly = an_smooth(.10, .40, d->fat), wnat = an_lerp(.955, .915, fe) + .04 * belly;
    #define AN_K(y, w, front, back, n) {((y) - y0) / T, w, front, -(back), n, 0, 0}
    const double nh = an_clamp(an_expo(hb * .97, bd * .445, -zb * .93, a[AD_BUTTOCKCIRCUMFERENCE] * .965), 2, 3.2), nw = an_clamp(an_expo(wb, wd + zw, -zw, a[AD_WAISTCIRCUMFERENCE]), 2, 3), nc = an_clamp(an_expo(cb, (cd + zc) * .93, -zc * .96, a[AD_CHESTCIRCUMFERENCE] * .955), 2, 3.2);
    const AnKey tk[] = {AN_K(y0, hb * .20, bd * .10, -bd * .16, 2.0), AN_K(an_lerp(y0, yb, .5), hb * .58, bd * .27, zb * .50, 2.0), AN_K(yb + .026 * s, hb * .955, bd * .43, zb * .80, nh), AN_K(an_lerp(yb, yw, .55), an_lerp(hb, wb, .35) * .985, an_lerp(bd * .445, wd + zw, .6), an_lerp(zb, zw, .62), 2.4), AN_K(yw, wb, wd + zw, zw, nw), AN_K(yr, wb * wnat * an_lerp(1, .97, fe), (wd + zw) * an_lerp(.93, 1.0, belly * .6), zw * 1.02, 2.35), AN_K(an_lerp(yr, yc, .5), an_lerp(wb * wnat, cb, .62), an_lerp(wd + zw, cd + zc, .55) * .97, an_lerp(zw, zc, .6), 2.35), AN_K(yc, cb * .985, (cd + zc) * .88, zc * .97, nc), AN_K(yx + .025 * s, cb * .97, (cd + zc) * .76, zc * .97, 2.4), AN_K(an_lerp(yx, y1, .62), ba * .80, (cd + zc) * .52, zc * .86, 2.2), AN_K(y1 - .020 * s, ba * .46, .040 * s, zc * .60, 2.0)};
    an_tube(f, grp, sp2, an_v(0, y0, 0), an_v(0, y1, 0), Z, tk, (int)(sizeof tk / sizeof *tk), 
        .030 * s, .045 * s, 0);
    h->wt = an_warp(f, an_v(0, y0, 0), an_v(0, y1, 0), X); an_want(f, h->wt, 0); an_want(f, h->wt, (yb + .015 * s - y0) / T); an_want(f, h->wt, (yw - y0) / T); an_want(f, h->wt, (yc - y0) / T); an_want(f, h->wt, 1);
    const int t0 = f->np - 1;
    /* musculos do tronco */
        an_musc(&own, "erector_spinae", grp, pel, ct, an_v(.030 * s, yw - .06 * s, zw + .022 * s), an_v(.032 * s, yx, zc + .018 * s), an_v(0, 0, -1), 330, 1.5, .35);
    an_musc(&own, "rectus_abdominis", grp, pel, ct, an_v(.026 * s, y0 + .06 * s, bd * .36), an_v(.040 * s, yr + .10 * s, (cd + zc) * .84), Z, 260, 3.6, .5);
    an_musc(&own, "external_oblique", grp, pel, sp2, an_v(wb * .74, yw - .04 * s, .035 * s), an_v(cb * .84, yr + .11 * s, .030 * s), an_v(1, 0, .5), 210, 3.4, .5);
    an_musc(&own, "trapezius_lower", grp, ct, clav, an_v(.018 * s, yr + .10 * s, zc + .012 * s), an_v(ba * .72, a[AD_ACROMIALHEIGHT] - .012 * s, zc * .55), an_v(0, 0, -1), 90, 5, .6);
    bone = clav; an_cap(f, grp, clav, an_v(.030 * s, y1 + .006 * s, -.028 * s), an_v(ba * .93, a[AD_ACROMIALHEIGHT] - .024 * s, -.022 * s), .030 * s, .022 * s * sqrt(d->mf), .040 * s);
    an_cap(f, grp, clav, an_v(.024 * s, h->yC7 + .020 * s, zc * .34), an_v(ba * .70, a[AD_ACROMIALHEIGHT] - .006 * s, -.036 * s), .026 * s, .015 * s * sqrt(d->mf), .045 * s);
    an_ell(f, AN_ELL, grp, ct, an_v(ba * .52, a[AD_ACROMIALHEIGHT] - .055 * s, -.018 * s), X, Z, .078 * s, .052 * s, .050 * s, .040 * s);
    an_ell(f, AN_ELL, grp, ct, an_v(0, h->yC7 - .055 * s, zc * .46), X, Z, .085 * s, .050 * s, .062 * s, .040 * s);      /* alto das costas */
    an_ell(f, AN_ELL, grp, ct, an_v(cb * .74, yx + .030 * s, zc * .55), X, Z, .050 * s, .042 * s, .070 * s, .035 * s);      /* escapula e seus musculos */      /* trapezio de cima e ombro */
    up.blend = soft;
    an_musc(&up, "latissimus_dorsi", grp, sp1, ua, an_v(.050 * s, yr - .02 * s, zw + .020 * s), an_v(cb * .90, yx + .010 * s, zc * .42), an_v(.75, 0, -.65), 262.3, 4.0, .62);
    an_musc(&up, "scapular_group", -1, ct, ua, an_v(cb * .48, yc + .055 * s, zc * .86), an_v(cb * 1.04, yx + .040 * s, zc * .30), an_v(.3, 0, -1), 32.7 + 28 + 118.6, 2.2, .45);
    an_musc(&up, "pectoralis_major", grp, ct, ua, an_v(.012 * s, yc + .022 * s, (cd + zc) * .845), an_v(ba * .90, yx + .045 * s, .030 * s), Z, 290, 3.6, .42);
    an_musc(&up, "supraspinatus", -1, clav, ua, an_v(ba * .35, a[AD_ACROMIALHEIGHT] - .01 * s, zc * .5), an_v(h->sj.x, h->sj.y + .02 * s, h->sj.z), an_v(0, 1, 0), 50, 1.5, .5); an_musc(&up, "subscapularis", -1, clav, ua, an_v(cb * .5, yc + .04 * s, zc * .7), h->sj, Z, 164.5, 3, .5);
    /* gluteos: no tronco, para a nadega ficar inteira quando a coxa gira */
    AnV gm0 = an_v(.052 * s, an_lerp(yb, yw, .42), zb * .62), gm1 = an_v(h->hj.x + .030 * s, yb - .050 * s, zb * .40);
    an_musc(&lo, "gluteus_maximus", -1, pel, th, gm0, gm1, an_v(.2, 0, -1), 747.3, 1.5, .5);
    { const double r = cbrt(747.3e-6 * lo.vs * 3 / (4 * M_PI)) * .90 + .5 * an_satmm(d, AF_HIP, d->fat); an_ell(f, AN_ELL, grp, pel, an_v(hb * .47, yb + .004 * s, zb + r * .93), an_v(.94, 0, -.34), an_v(0, 1, 0), r * 1.06, r * 1.13, r * .93, .016 * s); }
    an_musc(&lo, "gluteus_medius", grp, pel, th, an_v(hb * .62, a[AD_ILIOCRISTALEHEIGHT] - .020 * s, -.030 * s), an_v(hb * .84, h->hj.y - .01 * s, -.012 * s), an_v(1, 0, -.4), 286.1, 2.4, .5);
    an_musc(&lo, "iliacus", -1, pel, th, an_v(hb * .55, a[AD_ILIOCRISTALEHEIGHT] - .02 * s, .01 * s), an_v(h->hj.x, h->hj.y - .05 * s, .01 * s), Z, 150.8, 2, .5);
    if (fe > .02) {      /* mama: volume cresce com a gordura; escolha nossa, contada no perimetro do peito, que e medido */
        const double r = (.050 + .055 * d->fat) * s * cbrt(fe); const AnV c = an_v(cb * .50, yc - .006 * s, (cd + zc) * .94 - r * .52);
        an_ell(f, AN_ELL, grp, ct, c, an_v(1, 0, .20), an_v(0, 1, 0), r * 1.02, r * .98, r * .92, .016 * s); an_ell(f, AN_ELL, grp, ct, an_add(c, an_v(0, r * .55, -r * .20)), X, an_v(0, 1, 0), r * .85, r * .95, r * .60, .020 * s);
    }
    for (int i = t0; i < f->np; i++) if (f->p[i].grp == grp) f->p[i].warp = h->wt;
    f->p[t0].bone = sp2;
    /* ---- pescoco ---- */
    grp = h->gn = an_group(f, h->gt, .024 * s); const double rn = a[AD_NECKCIRCUMFERENCE] / (2 * M_PI); const AnV n0 = an_v(0, h->yC7 - .050 * s, -.024 * s), n1 = an_v(0, h->ysk + .022 * s, h->zt - .002 * s);
    const int w0 = f->np; bone = nk1; AN_KEYS(n0, n1, Z, .02 * s, .02 * s, 0, {0, rn * 1.02, rn * .92, rn * .86, 2, 0, 0}, {.45, rn * .97, rn * .98, rn * .98, 2, 0, 0}, {1, rn * .95, rn * .98, rn * 1.0, 2, 0, 0});
    own.blend = .5 * soft; an_musc(&own, "sternocleidomastoid", grp, ct, hd, an_v(.018 * s, a[AD_SUPRASTERNALEHEIGHT], .034 * s), an_v(a[AD_HEADBREADTH] * .395, h->ysk + .004 * s, h->zt - .018 * s), an_v(.7, 0, .7), 45, 1.4, .5);
    if (d->fem < .5 && d->age > 14) an_ell(f, AN_ELL, grp, nk1, an_v(0, an_lerp(n0.y, n1.y, .52), n0.z + rn * 1.10), X, Z, .011 * s, .009 * s, .014 * s, .012 * s);      /* laringe */
    h->wn = an_warp(f, n0, n1, X); an_want(f, h->wn, 0); an_want(f, h->wn, .45); an_want(f, h->wn, 1); for (int i = w0; i < f->np; i++) f->p[i].warp = h->wn;
    an_human_head(b, f, d, h->gn, h->zt, eyer, eye);
    /* ---- braco ---- */
    const double rb = a[AD_BICEPSCIRCUMFERENCEFLEXED] * .925 / (2 * M_PI), rf = a[AD_FOREARMCIRCUMFERENCEFLEXED] * .955 / (2 * M_PI), rw = a[AD_WRISTCIRCUMFERENCE] / (2 * M_PI), rel = an_lerp(rb, rf, .5) * .955;
    grp = h->ga = an_group(f, h->gt, .026 * s); const AnV D = h->dorsal, sjo = an_mad(h->sj, h->w, -.012 * s); const AnV wf = an_unit(an_sub(h->wj, h->ej)); int a0 = f->np; bone = ua;
    AN_KEYS(sjo, h->ej, Z, .030 * s, .02 * s, 0, {0, rb * .92, rb * 1.0, rb * 1.0, 2, 0, 0}, {.30, rb * .92, rb * .98, rb * .98, 2.1, 0, 0}, {.58, rb * .86, rb * .92, rb * .96, 2.1, 0, 0}, {.85, rel * .92, rel * .92, rel * .95, 2.1, 0, 0}, {1, rel * .93, rel * .84, rel * .88, 2.2, 0, 0});
    up.blend = soft * .9;
    #define AN_A(L, F, O) an_mad(an_mad(an_mad(h->sj, h->w, L), Z, F), D, O)
    const double UL = an_len(an_sub(h->ej, h->sj));
    an_musc(&up, "deltoid", -1, clav, ua, AN_A(-.02 * s, 0, .03 * s), AN_A(UL * .50, 0, rb * .6), D, 380.5, 1.5, .4);
    { const double v = cbrt(380.5e-6 * up.vs / 3 * 3 / (4 * M_PI)); const double q = v * 1.12; an_ell(f, AN_ELL, grp, ua, AN_A(.028 * s, .000, rb * .50), h->w, Z, q * 1.65, q * 1.0, q * .90, .014 * s); an_ell(f, AN_ELL, grp, ua, AN_A(.028 * s, rb * .52, rb * .10), h->w, Z, q * 1.55, q * .82, q * .82, .012 * s); an_ell(f, AN_ELL, grp, ua, AN_A(.028 * s, -rb * .52, rb * .10), h->w, Z, q * 1.55, q * .82, q * .82, .012 * s); }
    an_musc(&up, "biceps_brachii", grp, ua, fa, AN_A(UL * .16, rb * .44, 0), AN_A(UL * 1.04, rel * .42, 0), Z, 143.7, 1.15, .56);
    an_musc(&up, "brachialis", grp, ua, fa, AN_A(UL * .42, rb * .18, .004 * s), AN_A(UL * 1.05, rel * .25, 0), Z, 143.7, 1.7, .5);
    an_musc(&up, "triceps_brachii", grp, ua, fa, AN_A(UL * .06, -rb * .40, 0), AN_A(UL * .99, -rel * .55, 0), an_v(0, 0, -1), 372.1, 1.55, .44);
    an_musc(&up, "coracobrachialis", -1, clav, ua, AN_A(0, .02 * s, -.02 * s), AN_A(UL * .5, 0, -.01 * s), Z, 25.2, 1, .5);
    h->wua = an_warp(f, sjo, h->ej, X); an_want(f, h->wua, .10); an_want(f, h->wua, .58); an_want(f, h->wua, .97); for (int i = a0; i < f->np; i++) if (f->p[i].grp == grp) f->p[i].warp = h->wua;
    /* antebraco: grosso no terco de cima, achatado no punho (largo no sentido do polegar) */
    a0 = f->np; bone = fa; const double FLn = an_len(an_sub(h->wj, h->ej));
    AN_KEYS(h->ej, h->wj, Z, .02 * s, .010 * s, .012 * s, {0, rel * .93, rel * .86, rel * .88, 2.1, 0, 0}, {.24, rf * .95, rf * .97, rf * .95, 2.1, 0, 0}, {.55, an_lerp(rf, rw, .5) * .90, an_lerp(rf, rw, .5) * .98, an_lerp(rf, rw, .5) * .96, 2.1, 0, 0}, {.86, rw * .82, rw * 1.10, rw * 1.10, 2.2, 0, 0}, {1, rw * .80, rw * 1.14, rw * 1.14, 2.4, 0, 0});
    #define AN_G(L, F, O) an_mad(an_mad(an_mad(h->ej, wf, FLn * (L)), Z, F), D, O)
    up.blend = soft * .7;
    an_musc(&up, "brachioradialis", grp, ua, fa, AN_G(-.20, rf * .50, rf * .30), AN_G(.98, rw * .75, 0), an_v(.3, .3, 1), 65.1 + 37.5 + 21.6, 1.2, .36);
    an_musc(&up, "forearm_extensors", grp, ua, hn, AN_G(-.03, -rf * .15, rf * .52), AN_G(.97, -rw * .25, rw * .45), D, 28.6 + 17 + 7 + 4.2 + 6.6 + 4.4 + 11.9 + 19.7, 1.6, .33);
    an_musc(&up, "forearm_flexors", grp, ua, hn, AN_G(-.03, -rf * .28, -rf * .42), AN_G(.97, rw * .10, -rw * .45), an_mul(D, -1), 74.2 + 91.6 + 34.8 + 37.1 + 10 + 17.1 + 38.4, 1.7, .32);
    h->wfa = an_warp(f, h->ej, h->wj, X); an_want(f, h->wfa, .03); an_want(f, h->wfa, .26); an_want(f, h->wfa, .62); an_want(f, h->wfa, .96); for (int i = a0; i < f->np; i++) f->p[i].warp = h->wfa;
    an_human_hand(b, f, d, h->ga, h->wj, wf, Z, an_lerp(1, .90, fe) * (1 + .25 * (d->fat - .2)));
    /* ---- perna ---- */
    const double rt = a[AD_THIGHCIRCUMFERENCE] / (2 * M_PI), rl = a[AD_LOWERTHIGHCIRCUMFERENCE] / (2 * M_PI), rc = a[AD_CALFCIRCUMFERENCE] / (2 * M_PI), rm = a[AD_ANKLECIRCUMFERENCE] / (2 * M_PI), rk = an_lerp(rl, rc, .55) * 1.005;
    grp = h->gl = an_group(f, h->gt, .050 * s); a0 = f->np; bone = th; const AnV wt = an_unit(an_sub(h->kj, h->hj)); const double TL = an_len(an_sub(h->kj, h->hj)), lat = .006 * s;
    AN_KEYS(h->hj, h->kj, Z, .040 * s, .03 * s, 0, {.02, rt * .90, rt * .98, rt * .94, 2.1, lat, -.002 * s}, {.17, rt * .97, rt * 1.0, rt * .96, 2.1, lat, -.002 * s}, {.45, an_lerp(rt, rl, .45) * .95, an_lerp(rt, rl, .45) * .97, an_lerp(rt, rl, .45) * .93, 2.1, lat * .7, 0}, {.80, rl * .94, rl * .92, rl * .94, 2.1, 0, 0}, {1, rk * .91, rk * .90, rk * .90, 2.2, 0, .002 * s});
    #define AN_TT(L, F, O) an_mad(an_mad(an_mad(h->hj, wt, TL * (L)), Z, F), X, O)
    lo.blend = soft;
    an_musc(&lo, "rectus_femoris", grp, pel, sh, AN_TT(-.06, rt * .30, lat), AN_TT(.96, rl * .45, 0), Z, 216.5, 1.5, .42);
    an_musc(&lo, "vastus_lateralis", grp, th, sh, AN_TT(.10, rt * .05, rt * .42), AN_TT(.95, rl * .30, rl * .38), an_v(1, 0, .5), 699.1, 1.5, .48);
    an_musc(&lo, "vastus_medialis", grp, th, sh, AN_TT(.35, rt * .20, -rt * .25), AN_TT(.98, rl * .30, -rl * .45), an_v(-1, 0, .7), 354.6, 1.2, .68);
    an_musc(&lo, "vastus_intermedius", -1, th, sh, AN_TT(.12, .01 * s, 0), AN_TT(.95, .02 * s, 0), Z, 230.6, 1.5, .5);
    an_musc(&lo, "sartorius", -1, pel, sh, an_v(hb * .75, h->hj.y + .09 * s, .05 * s), AN_TT(1.05, 0, -rk * .8), Z, 123.1, 2, .5);
    an_musc(&lo, "adductor_magnus", grp, pel, th, AN_TT(.02, -rt * .20, -rt * .55), AN_TT(.78, -rl * .15, -rl * .50), an_v(-1, 0, 0), 468.8 + 143 + 91.5 + 88.5, 1.5, .30);
    an_musc(&lo, "biceps_femoris", grp, pel, sh, AN_TT(.05, -rt * .48, 0), AN_TT(1.04, -rk * .45, rk * .55), an_v(.3, 0, -1), 195.6 + 78.3, 1.2, .5);
    an_musc(&lo, "semitendinosus", grp, pel, sh, AN_TT(.05, -rt * .50, -rt * .15), AN_TT(1.05, -rk * .40, -rk * .60), an_v(-.3, 0, -1), 146.4 + 218.8, 1.2, .52);
    h->wth = an_warp(f, h->hj, h->kj, X); an_want(f, h->wth, .17); an_want(f, h->wth, .80); an_want(f, h->wth, 1); for (int i = a0; i < f->np; i++) f->p[i].warp = h->wth;
    /* patela */
    an_ell(f, AN_ELL, grp, th, an_mad(h->kj, Z, rk * .86), X, Z, .021 * s, .011 * s, .025 * s, .016 * s);
    a0 = f->np; bone = sh; const AnV ws = an_unit(an_sub(h->aj, h->kj)); const double SL = an_len(an_sub(h->aj, h->kj));
    AN_KEYS(h->kj, h->aj, Z, .045 * s, .015 * s, .020 * s, {0, rk * .88, rk * .87, rk * .88, 2.2, 0, .002 * s}, {.12, rk * .93, rk * .93, rk * .92, 2.2, 0, 0}, {.30, rc * .92, rc * .84, rc * .98, 2.1, 0, -.002 * s}, {.62, an_lerp(rc, rm, .62) * .92, an_lerp(rc, rm, .62) * .94, an_lerp(rc, rm, .62) * .96, 2.1, 0, 0}, {.90, rm * .90, rm * 1.0, rm * 1.04, 2.1, 0, -.002 * s}, {1, rm * .98, rm * 1.02, rm * 1.10, 2.1, 0, -.004 * s});
    #define AN_S(L, F, O) an_mad(an_mad(an_mad(h->kj, ws, SL * (L)), Z, F), X, O)
    lo.blend = soft * .9;
    an_musc(&lo, "gastrocnemius_medialis", grp, th, ft, AN_S(-.05, -rc * .42, -rc * .38), AN_S(.66, -rm * .75, 0), an_v(-.3, 0, -1), 242.8, 1.35, .45);
    an_musc(&lo, "gastrocnemius_lateralis", grp, th, ft, AN_S(-.05, -rc * .42, rc * .38), AN_S(.62, -rm * .75, 0), an_v(.3, 0, -1), 134.9, 1.35, .43);
    an_musc(&lo, "soleus", grp, sh, ft, AN_S(.06, -rc * .22, 0), AN_S(.90, -rm * .72, 0), an_v(0, 0, -1), 409.8, 1.9, .42);
    an_musc(&lo, "tibialis_anterior", grp, sh, ft, AN_S(.06, rc * .30, rc * .25), AN_S(.96, rm * .55, -rm * .2), an_v(.6, 0, 1), 120.6, 1.1, .32);
    an_musc(&lo, "tibialis_posterior", -1, sh, ft, AN_S(.1, -.01 * s, 0), AN_S(1, -.02 * s, -.02 * s), an_v(0, 0, -1), 94.8, 1.5, .4);
    h->wsh = an_warp(f, h->kj, h->aj, X); an_want(f, h->wsh, 0); an_want(f, h->wsh, .31); an_want(f, h->wsh, .90); for (int i = a0; i < f->np; i++) f->p[i].warp = h->wsh;
    /* maleolos e tendao de Aquiles */
    an_ball(f, grp, sh, an_add(h->aj, an_v(rm * .74, .002 * s, -.006 * s)), .0125 * s, .012 * s); an_ball(f, grp, sh, an_add(h->aj, an_v(-rm * .74, .012 * s, .002 * s)), .0125 * s, .012 * s);
    an_cap(f, grp, sh, an_mad(an_add(h->aj, an_v(0, .10 * s, 0)), Z, -rm * .82), an_mad(an_add(h->aj, an_v(0, -.030 * s, 0)), h->wh, -.040 * s), .0075 * s, .0100 * s, .014 * s);
    /* ---- pe: tubo do calcanhar aos dedos ---- */
    { const double FL = a[AD_FOOTLENGTH], fw = a[AD_FOOTBREADTHHORIZONTAL] / 2, hw = a[AD_HEELBREADTH] / 2, q = FL / .271, up_ = a[AD_LATERALMALLEOLUSHEIGHT]; const AnV Y = {0, 1, 0};
      const AnV A = an_mad(an_v(h->heel.x, .024 * q, h->heel.z), h->wh, .030 * q), B = an_mad(an_v(h->heel.x, .024 * q, h->heel.z), h->wh, FL * .80); bone = ft;
      AN_KEYS(A, B, Y, .029 * q, .020 * q, .014 * q, {0, hw * .92, .030 * q, .0235 * q, 2.5, 0, 0}, {.20, hw * .92, up_ * .62, .0230 * q, 2.4, 0, 0}, {.45, fw * .74, up_ * .60, .0180 * q, 2.2, .003 * q, 0}, {.70, fw * .92, .030 * q, .0205 * q, 2.4, .001 * q, 0}, {.96, fw * .97, .0115 * q, .0225 * q, 2.7, 0, 0});
      an_cap(f, grp, ft, an_add(h->aj, an_v(0, -.004 * s, .018 * s)), an_mad(an_v(h->heel.x, .034 * q, h->heel.z), h->wh, FL * .60), rm * .86, .018 * q, .018 * q);
      const AnV side = an_unit(an_v(1, 0, -.12)); static const double TX[5] = {-.66, -.26, .08, .40, .70}, TL_[5] = {.990, .985, .955, .915, .865}, TR[5] = {.0125, .0088, .0082, .0078, .0074};
      for (int i = 0; i < 5; i++) { const int g = an_group(f, grp, .006 * q); const double r = TR[i] * q; const AnV b0 = an_mad(an_mad(an_v(h->heel.x, .017 * q, h->heel.z), h->wh, FL * (TL_[i] - .19)), side, fw * TX[i] * .97), b1 = an_mad(an_mad(an_v(h->heel.x, r * 1.0 + .001 * q, h->heel.z), h->wh, FL * TL_[i] - r), side, fw * TX[i] * .92); an_cap(f, g, to, b0, b1, r * 1.05, r, .004 * q); }
    }
    if (f->over) return -1;
    /* ---- acerto dos perimetros ---- */
    double w = 0, g[AN_MAXKEY];
    #define AN_FIT(id, grp_, rmax, ...) do { const double q_[] = {__VA_ARGS__}; memcpy(g, q_, sizeof q_); const double e_ = an_fit(f, id, grp_, g, rmax); if (e_ > w) w = e_; } while (0)
    AN_FIT(h->wt, h->gt, .55 * fmax(s, sqrt(d->M / 85)), 0, a[AD_BUTTOCKCIRCUMFERENCE] * .985, a[AD_WAISTCIRCUMFERENCE], a[AD_CHESTCIRCUMFERENCE], 0);
    AN_FIT(h->wn, h->gn, .16 * fmax(s, sqrt(d->M / 85)), 0, a[AD_NECKCIRCUMFERENCE], 0);
    AN_FIT(h->wua, h->ga, .22 * fmax(s, sqrt(d->M / 85)), a[AD_BICEPSCIRCUMFERENCEFLEXED] * 1.05, a[AD_BICEPSCIRCUMFERENCEFLEXED] * .925, 2 * M_PI * rel);
    AN_FIT(h->wfa, h->ga, .22 * fmax(s, sqrt(d->M / 85)), 2 * M_PI * rel, a[AD_FOREARMCIRCUMFERENCEFLEXED] * .955, 0, a[AD_WRISTCIRCUMFERENCE]);
    AN_FIT(h->wth, h->gl, .30 * fmax(s, sqrt(d->M / 85)), a[AD_THIGHCIRCUMFERENCE], a[AD_LOWERTHIGHCIRCUMFERENCE], 2 * M_PI * rk);
    AN_FIT(h->wsh, h->gl, .25 * fmax(s, sqrt(d->M / 85)), 2 * M_PI * rk, a[AD_CALFCIRCUMFERENCE], a[AD_ANKLECIRCUMFERENCE]);
    #undef AN_FIT
    #undef AN_B
    #undef AN_K
    #undef AN_A
    #undef AN_G
    #undef AN_TT
    #undef AN_S
    return w;
}
