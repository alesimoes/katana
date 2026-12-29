/* ---------- body/human_shape.c: a forma da pessoa: corpo, ascendencia, tracos do rosto, expressoes e esqueleto (docs/body/models.md) ----------
 * So soma alvos CC0 do MakeHuman (deslocamentos por vertice). Os numeros da mistura saem de macrodetails/macro.json: cada medida de 0 a 1 cai numa faixa
 * entre dois nomes, e cada alvo pesa o produto dos nomes que ele tem. */
typedef struct { const char *t; double w; } HsBias;      /* "@" vira l e r */
/* os dados tem tres bases de rosto (african, asian, caucasian). As outras ascendencias sao misturas dessas com ajustes leves de osso, nariz e olho, por aproximacao */
typedef struct { const char *name; double race[3]; const char *lo, *hi; HsBias b[7]; } HsPeople;      /* lo, hi: do tom mais claro ao mais escuro que a semente sorteia */
static const HsPeople HS_PEOPLE[] = {
    {"black", {1, 0, 0}, "#8a5f49", "#47302a", {{0, 0}}},
    {"east_asian", {0, 1, 0}, "#dfbb9b", "#c0906c", {{0, 0}}},
    {"white", {0, 0, 1}, "#e6c1aa", "#c4957a", {{0, 0}}},
    {"southeast_asian", {.20, .68, .12}, "#c99a72", "#8d6143", {{"nose/nose-width2-incr", .15}, {"mouth/mouth-lowerlip-volume-incr", .15}}},
    {"indigenous", {.08, .60, .32}, "#b9825d", "#80523a", {{"cheek/@-cheek-bones-incr", .40}, {"nose/nose-hump-incr", .30}, {"nose/nose-width2-incr", .25}, {"chin/chin-width-incr", .20}, {"head/head-scale-horiz-incr", .15}}},
    {"south_asian", {.16, .10, .74}, "#bb8862", "#6b4732", {{"eyes/@-eye-scale-incr", .20}, {"nose/nose-hump-incr", .20}, {"mouth/mouth-lowerlip-volume-incr", .20}, {"eyes/@-eye-bag-incr", .12}}},
    {"arab", {.12, .02, .86}, "#d6a987", "#a07250", {{"nose/nose-hump-incr", .35}, {"nose/nose-scale-vert-incr", .20}, {"eyebrows/eyebrows-trans-down", .15}}},
    {"mediterranean", {.06, .02, .92}, "#ddb294", "#b98a68", {{"nose/nose-hump-incr", .20}}},
    {"latino", {.18, .30, .52}, "#cfa07d", "#94684a", {{"cheek/@-cheek-bones-incr", .15}}},
    {"pacific", {.34, .42, .24}, "#a97855", "#6c4836", {{"nose/nose-width2-incr", .25}, {"chin/chin-width-incr", .20}, {"head/head-scale-horiz-incr", .15}}},
    {"mixed", {0, 0, 0}, "#cda282", "#7f5840", {{0, 0}}} };
static const struct { const char *name, *hex; } HS_TONE[] = {{"very_light", "#eecdb9"}, {"light", "#dfb59b"}, {"medium", "#c99b7b"}, {"tan", "#b5835f"}, {"brown", "#8f6247"}, {"dark", "#684635"}, {"very_dark", "#442e27"}};

/* tracos sorteados: (menos, mais, quanto) */
static const struct { const char *less, *more; double amp; } HS_TRAIT[] = {
    {"nose/nose-scale-horiz-decr", "nose/nose-scale-horiz-incr", .45}, {"nose/nose-scale-vert-decr", "nose/nose-scale-vert-incr", .4}, {"nose/nose-scale-depth-decr", "nose/nose-scale-depth-incr", .4}, {"nose/nose-hump-decr", "nose/nose-hump-incr", .5}, {"nose/nose-point-down", "nose/nose-point-up", .4}, {"nose/nose-point-width-decr", "nose/nose-point-width-incr", .5},
    {"mouth/mouth-scale-horiz-decr", "mouth/mouth-scale-horiz-incr", .4}, {"mouth/mouth-upperlip-volume-decr", "mouth/mouth-upperlip-volume-incr", .5}, {"mouth/mouth-lowerlip-volume-decr", "mouth/mouth-lowerlip-volume-incr", .5}, {"mouth/mouth-cupidsbow-decr", "mouth/mouth-cupidsbow-incr", .5}, {"cheek/@-cheek-bones-decr", "cheek/@-cheek-bones-incr", .5}, {"cheek/@-cheek-volume-decr", "cheek/@-cheek-volume-incr", .4},
    {"chin/chin-width-decr", "chin/chin-width-incr", .45}, {"chin/chin-bones-decr", "chin/chin-bones-incr", .45}, {"chin/chin-prominent-decr", "chin/chin-prominent-incr", .4}, {"chin/chin-height-decr", "chin/chin-height-incr", .4}, {"eyes/@-eye-scale-decr", "eyes/@-eye-scale-incr", .3}, {"eyes/@-eye-corner2-down", "eyes/@-eye-corner2-up", .45}, {"eyes/@-eye-trans-in", "eyes/@-eye-trans-out", .3},
    {"eyebrows/eyebrows-angle-down", "eyebrows/eyebrows-angle-up", .4}, {"eyebrows/eyebrows-trans-down", "eyebrows/eyebrows-trans-up", .3}, {"forehead/forehead-scale-vert-decr", "forehead/forehead-scale-vert-incr", .35}, {"ears/@-ear-scale-decr", "ears/@-ear-scale-incr", .4} };
static const char *const HS_HEAD[] = {"oval", "round", "rectangular", "square", "diamond", "triangular", "invertedtriangular"};
static const char *const HS_ASYM[] = {"asym-brown-1", "asym-brown-2", "asym-cheek-1", "asym-eye-1", "asym-eye-4", "asym-jaw-1", "asym-mouth-1", "asym-mouth-2", "asym-nose-1", "asym-nose-4"};
/* o que cada palavra do pedido faz no rosto; o prefixo em `off` diz quais tracos deixam de ser sorteados */
static const struct { const char *key, *val, *off; HsBias b[5]; } HS_SAID[] = {
    {"nose", "big", "nose/nose-scale", {{"nose/nose-scale-horiz-incr", .55}, {"nose/nose-scale-vert-incr", .50}, {"nose/nose-scale-depth-incr", .60}}}, {"nose", "small", "nose/nose-scale", {{"nose/nose-scale-horiz-decr", .50}, {"nose/nose-scale-vert-decr", .45}, {"nose/nose-scale-depth-decr", .45}}}, {"nose", "wide", "nose/nose-scale-horiz", {{"nose/nose-scale-horiz-incr", .65}, {"nose/nose-nostrils-width-incr", .35}}}, {"nose", "narrow", "nose/nose-scale-horiz", {{"nose/nose-scale-horiz-decr", .65}, {"nose/nose-point-width-decr", .35}}},
    {"nose", "hooked", "nose/nose-hump|nose/nose-point-", {{"nose/nose-hump-incr", .85}, {"nose/nose-point-down", .45}, {"nose/nose-scale-vert-incr", .25}}}, {"nose", "flat", "nose/nose-scale-depth|nose/nose-hump", {{"nose/nose-scale-depth-decr", .65}, {"nose/nose-hump-decr", .45}, {"nose/nose-scale-horiz-incr", .25}}}, {"nose", "upturned", "nose/nose-hump|nose/nose-point-", {{"nose/nose-point-up", .65}, {"nose/nose-hump-decr", .40}, {"nose/nose-scale-vert-decr", .20}}}, {"nose", "bulbous", "nose/nose-point-width", {{"nose/nose-point-width-incr", .80}, {"nose/nose-volume-incr", .35}}}, {"nose", "straight", "nose/nose-hump", {{"nose/nose-greek-incr", .30}}},
    {"mouth", "full", "mouth/mouth-upperlip-volume|mouth/mouth-lowerlip-volume", {{"mouth/mouth-upperlip-volume-incr", .75}, {"mouth/mouth-lowerlip-volume-incr", .75}, {"mouth/mouth-upperlip-height-incr", .25}, {"mouth/mouth-lowerlip-height-incr", .25}}}, {"mouth", "thin", "mouth/mouth-upperlip-volume|mouth/mouth-lowerlip-volume", {{"mouth/mouth-upperlip-volume-decr", .70}, {"mouth/mouth-lowerlip-volume-decr", .70}, {"mouth/mouth-upperlip-height-decr", .30}, {"mouth/mouth-lowerlip-height-decr", .30}}}, {"mouth", "wide", "mouth/mouth-scale-horiz", {{"mouth/mouth-scale-horiz-incr", .60}}}, {"mouth", "small", "mouth/mouth-scale-horiz", {{"mouth/mouth-scale-horiz-decr", .60}}},
    {"eye_shape", "big", "eyes/@-eye-scale", {{"eyes/@-eye-scale-incr", .50}, {"eyes/@-eye-height2-incr", .25}}}, {"eye_shape", "small", "eyes/@-eye-scale", {{"eyes/@-eye-scale-decr", .50}}}, {"eye_shape", "round", "eyes/@-eye-corner2", {{"eyes/@-eye-height2-incr", .55}, {"eyes/@-eye-scale-incr", .10}}}, {"eye_shape", "narrow", "eyes/@-eye-corner2", {{"eyes/@-eye-height2-decr", .45}, {"eyes/@-eye-corner2-up", .35}}}, {"eye_shape", "almond", "eyes/@-eye-corner2", {{"eyes/@-eye-corner2-up", .45}, {"eyes/@-eye-height3-decr", .25}}}, {"eye_shape", "hooded", "eyes/@-eye-corner2", {{"eyes/@-eye-eyefold-down", .60}, {"eyes/@-eye-corner2-down", .30}}}, {"eye_shape", "deep", "eyebrows/eyebrows-trans", {{"eyes/@-eye-push1-in", .35}, {"eyes/@-eye-push2-in", .35}, {"eyebrows/eyebrows-trans-forward", .35}}} };
/* formas que o arquivo leva: nome -> ate dois alvos de musculo */
#define HS_NK 15
static const struct { const char *name; HsBias t[2]; } HS_KEY[HS_NK] = {
    {"blink_left", {{"eye-left-closure", 1}}}, {"blink_right", {{"eye-right-closure", 1}}}, {"eyes_wide", {{"eye-left-opened-up", 1}, {"eye-right-opened-up", 1}}}, {"squint", {{"eye-left-slit", 1}, {"eye-right-slit", 1}}}, {"brow_down", {{"eyebrows-left-down", 1}, {"eyebrows-right-down", 1}}}, {"brow_up", {{"eyebrows-left-up", 1}, {"eyebrows-right-up", 1}}}, {"brow_inner_up", {{"eyebrows-left-inner-up", 1}, {"eyebrows-right-inner-up", 1}}},
    {"jaw_open", {{"mouth-open", 1}}}, {"smile", {{"mouth-corner-puller", 1}}}, {"lip_raise", {{"mouth-upward-retraction", .6}}}, {"frown", {{"mouth-depression", 1}}}, {"pucker", {{"mouth-pursing", 1}}}, {"lips_part", {{"mouth-parling", 1}}}, {"lips_press", {{"mouth-compression", 1}}}, {"sneer", {{"nose-left-elevation", 1}, {"nose-right-elevation", 1}}} };
#define HS_JAW 7
/* a cara com que a pessoa sai: pesos das formas acima */
static const struct { const char *name; HsBias k[5]; } HS_FACE[] = {
    {"relaxed", {{"smile", .22}, {"squint", .10}}}, {"neutral", {{0, 0}}}, {"smile", {{"smile", .80}, {"squint", .35}, {"lip_raise", .15}}}, {"laugh", {{"smile", .90}, {"squint", .55}, {"lip_raise", .55}, {"jaw_open", .22}}}, {"serious", {{"brow_down", .35}, {"lips_press", .30}, {"squint", .15}}}, {"angry", {{"brow_down", .95}, {"squint", .40}, {"sneer", .45}, {"lips_press", .45}}},
    {"sad", {{"brow_inner_up", .85}, {"frown", .60}, {"squint", .20}}}, {"surprised", {{"brow_up", .90}, {"eyes_wide", .70}, {"jaw_open", .45}}}, {"tired", {{"blink_left", .30}, {"blink_right", .30}, {"brow_inner_up", .20}, {"frown", .20}}} };
/* massa muscular e peso, de 0 a 1; massa corporal em relacao a comum da idade */
static const struct { const char *name; double muscle, weight, mass; } HS_BUILD[] = {{"average", .52, .50, 1}, {"very_slim", .36, .16, .72}, {"slim", .42, .30, .82}, {"athletic", .75, .47, 1.06}, {"strong", .92, .60, 1.22}, {"chubby", .46, .70, 1.22}, {"heavy", .48, .88, 1.45}};

typedef struct {
    const HwAsk *q; uint32_t rng, wear; int woman; double age, tall, muscle, weight, race[3], mass; const char *top;      /* top: base de rosto que mais pesa */
    HbObj *base; HbCube cube[200]; int ncube; BdV *p, *id; char skin[8]; BdJ *recipe;      /* id: tracos desta pessoa, ja em p */
} HsMan;
static double hs_gauss(uint32_t *r) { double u = hw_rnd(r); const double v = hw_rnd(r); if (u < 1e-9) u = 1e-9; return bd_clamp(sqrt(-2 * log(u)) * cos(2 * BD_PI * v) * .5, -1, 1); }
static void hs_add(HsMan *h, const char *t, double w) {      /* soma um alvo, dos dois lados se tem "@", e anota na receita */
    const char *at = strchr(t, '@'); char nm[160]; if (fabs(w) < 1e-6) return;
    for (int s = 0; s < (at ? 2 : 1); s++) { if (at) snprintf(nm, sizeof nm, "%.*s%c%s", (int)(at - t), t, "lr"[s], at + 1); else snprintf(nm, sizeof nm, "%s", t); if (hb_target(h->id, h->base->n, nm, w)) { const BdJ *o = bj_get(h->recipe, nm); bj_set(h->recipe, nm, bj_num((o ? o->n : 0) + w)); } }
}
static double hs_grow(double age, int woman) {      /* altura mediana (m) */
    static const double G[][3] = {{1, .76, .74}, {2, .87, .86}, {5, 1.09, 1.08}, {8, 1.28, 1.28}, {11, 1.44, 1.45}, {13, 1.56, 1.57}, {15, 1.70, 1.62}, {18, 1.76, 1.63}, {55, 1.76, 1.63}, {90, 1.70, 1.57}};
    for (int i = 1; i < 10; i++) if (age <= G[i][0]) { const double t = (age - G[i - 1][0]) / (G[i][0] - G[i - 1][0]); return G[i - 1][1 + woman] + bd_clamp(t, 0, 1) * (G[i][1 + woman] - G[i - 1][1 + woman]); } return G[9][1 + woman];
}
static void hs_hex(const char *h, double *c) { unsigned v = 0; sscanf(h + 1, "%6x", &v); for (int i = 0; i < 3; i++) c[i] = (v >> (16 - 8 * i) & 255) / 255.0; }
/* quem e a pessoa: medidas e tons, da resposta das palavras */
static void hs_who(HsMan *h) {
    const HwAsk *q = h->q; h->woman = hw_is(q, "sex", "female"); h->age = bd_clamp(atof(hw_get(q, "age")), 1, 90); const char *t = hw_get(q, "height"); const double med = hs_grow(h->age, h->woman), sd = med * .039; h->recipe = bj_new(BJ_OBJ);
    h->tall = isdigit((unsigned char)*t) ? bd_clamp(atof(t), .5, 2.4) : !strcmp(t, "very_tall") ? med + 3.3 * sd : !strcmp(t, "tall") ? med + 1.8 * sd : !strcmp(t, "short") ? med - 1.8 * sd : q->v[hw_id("height")].said ? med : med + .7 * sd * hs_gauss(&h->rng);
    int b = 0; for (int i = 0; i < (int)(sizeof HS_BUILD / sizeof *HS_BUILD); i++) if (hw_is(q, "build", HS_BUILD[i].name)) b = i; h->muscle = bd_clamp(HS_BUILD[b].muscle + .04 * hs_gauss(&h->rng), .02, .98); h->weight = bd_clamp(HS_BUILD[b].weight + .04 * hs_gauss(&h->rng), .02, .98); h->mass = HS_BUILD[b].mass;
    double lo[3] = {0}, hi[3] = {0}, u = hw_rnd(&h->rng); int n = 0; const char *an = hw_get(q, "ancestry");
    for (const char *p = an; *p; ) { const size_t l = strcspn(p, ","); for (size_t i = 0; i < sizeof HS_PEOPLE / sizeof *HS_PEOPLE; i++) if (strlen(HS_PEOPLE[i].name) == l && !strncmp(HS_PEOPLE[i].name, p, l)) { const HsPeople *P = HS_PEOPLE + i; double r[3], s = 0, a[3], c[3]; for (int k = 0; k < 3; k++) { r[k] = P->race[k]; if (!strcmp(P->name, "mixed")) r[k] = .15 - log(1e-6 + hw_rnd(&h->rng)); s += r[k]; } hs_hex(P->lo, a); hs_hex(P->hi, c); for (int k = 0; k < 3; k++) { h->race[k] += r[k] / s; lo[k] += a[k]; hi[k] += c[k]; } n++; } p += l; if (*p) p++; }
    for (int k = 0; k < 3; k++) { h->race[k] /= n ? n : 1; lo[k] /= n ? n : 1; hi[k] /= n ? n : 1; } if (!n) { h->race[2] = 1; hs_hex(HS_PEOPLE[2].lo, lo); hs_hex(HS_PEOPLE[2].hi, hi); }
    h->top = h->race[0] >= h->race[1] && h->race[0] >= h->race[2] ? "african" : h->race[1] >= h->race[2] ? "asian" : "caucasian";
    if (!strcmp(an, "mixed")) u = bd_clamp(.55 * u + .75 * h->race[0], 0, 1);      /* o tom acompanha a mistura */
    const char *sk = hw_get(q, "skin"); if (sk[0] == '#') { snprintf(h->skin, sizeof h->skin, "%.7s", sk); return; }
    double c[3]; for (int k = 0; k < 3; k++) c[k] = lo[k] + (hi[k] - lo[k]) * u; for (size_t i = 0; i < sizeof HS_TONE / sizeof *HS_TONE; i++) if (!strcmp(HS_TONE[i].name, sk)) { double z[3]; hs_hex(HS_TONE[i].hex, z); const double j = 1 + .05 * hs_gauss(&h->rng); for (int k = 0; k < 3; k++) c[k] = bd_clamp(z[k] * j, 0, 1); }
    snprintf(h->skin, sizeof h->skin, "#%02x%02x%02x", (int)lround(c[0] * 255), (int)lround(c[1] * 255), (int)lround(c[2] * 255));
}
/* corpo: a partir da malha base */
typedef struct { const char *n[2]; double w[2]; } HsPart;
static HsPart hs_part(const BdJ *macro, const char *key, double v) {      /* os dois nomes entre os quais v cai, e quanto de cada */
    HsPart r = {{"", ""}, {0, 0}}; const BdJ *p = bj_get(bj_get(bj_get(macro, "macrotargets"), key), "parts");
    for (int i = 0; p && i < p->nv; i++) { const double a = bj_d(p->v[i], "lowest", 0), b = bj_d(p->v[i], "highest", 1); if (v <= a || v >= b) continue; r.n[0] = bj_s(p->v[i], "low", ""); r.n[1] = bj_s(p->v[i], "high", ""); r.w[1] = (v - a) / (b - a); r.w[0] = 1 - r.w[1]; }
    return r;
}
static void hs_body(HsMan *h) {
    char p[1500], t[260]; snprintf(p, sizeof p, "%s/3dobjs/base.obj", g_hb.core); h->base = hb_obj(p, h->cube, &h->ncube); const int n = h->base->n; h->p = BD_NEW(BdV, n); h->id = BD_NEW(BdV, n); memcpy(h->p, h->base->p, sizeof(BdV) * (size_t)n);
    const BdJ *mj = hb_json("targets/macrodetails/macro.json"); const double a = h->age, ma = a <= 10 ? .1875 * (a - 1) / 9 : a <= 25 ? .1875 + (.5 - .1875) * (a - 10) / 15 : .5 + .5 * (a - 25) / 65;      /* a escala de idade: 1 ano, 10, 25 e 90 */
    const HsPart G = hs_part(mj, "gender", h->woman ? 0 : 1), A = hs_part(mj, "age", ma), M = hs_part(mj, "muscle", h->muscle), W = hs_part(mj, "weight", h->weight), P = hs_part(mj, "proportions", .75), C = hs_part(mj, "cupsize", bd_clamp(.5 + .22 * hs_gauss(&h->rng) + (h->weight - .5) * .25, .1, .9)), F = hs_part(mj, "firmness", bd_clamp(.55 - (a - 25) * .006, .15, .6)); static const char *const R[3] = {"african", "asian", "caucasian"};
    #define HS_LT 1e-3
    for (int g = 0; g < 2; g++) for (int i = 0; i < 2; i++) {
        const double ga = G.w[g] * A.w[i]; if (ga < HS_LT) continue; for (int r = 0; r < 3; r++) if (ga * h->race[r] > HS_LT) { snprintf(t, sizeof t, "macrodetails/%s-%s-%s", R[r], G.n[g], A.n[i]); if (!hb_target(h->p, n, t, ga * h->race[r])) bd_fail(g_hb_fix, "a body shape is missing: %s", t); }
        for (int m = 0; m < 2; m++) for (int w = 0; w < 2; w++) { const double x = ga * M.w[m] * W.w[w]; if (x < HS_LT) continue; snprintf(t, sizeof t, "macrodetails/universal-%s-%s-%s-%s", G.n[g], A.n[i], M.n[m], W.n[w]); hb_target(h->p, n, t, x);
            for (int k = 0; k < 2; k++) if (*P.n[k] && x * P.w[k] > HS_LT) { snprintf(t, sizeof t, "macrodetails/proportions/%s-%s-%s-%s-%s", G.n[g], A.n[i], M.n[m], W.n[w], P.n[k]); hb_target(h->p, n, t, x * P.w[k]); }
            for (int c = 0; c < 2 && h->woman && h->age >= 18; c++) for (int f = 0; f < 2; f++) if (x * C.w[c] * F.w[f] > HS_LT) { snprintf(t, sizeof t, "breast/%s-%s-%s-%s-%s-%s", G.n[g], A.n[i], M.n[m], W.n[w], C.n[c], F.n[f]); hb_target(h->p, n, t, x * C.w[c] * F.w[f]); } }
    }
}
/* rosto: sem isto, todo homem e toda mulher da mesma idade tem a mesma cara */
static void hs_face(HsMan *h) {
    const double k = h->age < 14 ? .6 : 1; const HwAsk *q = h->q; const char *an = hw_get(q, "ancestry");
    for (size_t i = 0; i < sizeof HS_TRAIT / sizeof *HS_TRAIT; i++) {
        const double w = hs_gauss(&h->rng) * HS_TRAIT[i].amp * k; int off = 0; for (size_t s = 0; s < sizeof HS_SAID / sizeof *HS_SAID; s++) if (hw_is(q, HS_SAID[s].key, HS_SAID[s].val)) for (const char *o = HS_SAID[s].off; *o; ) { const size_t l = strcspn(o, "|"); off |= !strncmp(HS_TRAIT[i].less, o, l); o += l; if (*o) o++; }
        if (!off) hs_add(h, w > 0 ? HS_TRAIT[i].more : HS_TRAIT[i].less, fabs(w));
    }
    for (size_t s = 0; s < sizeof HS_SAID / sizeof *HS_SAID; s++) if (hw_is(q, HS_SAID[s].key, HS_SAID[s].val)) for (int j = 0; j < 5 && HS_SAID[s].b[j].t; j++) hs_add(h, HS_SAID[s].b[j].t, HS_SAID[s].b[j].w * (.9 + .2 * hw_rnd(&h->rng)) * (.4 + .6 * k));
    const char *f = hw_get(q, "face"); if (!strcmp(f, "long")) f = "rectangular"; else if (!strcmp(f, "heart")) f = "invertedtriangular"; char t[80]; const double u = hw_rnd(&h->rng); const int hi = (int)(hw_rnd(&h->rng) * 7); snprintf(t, sizeof t, "head/head-%s", *f ? f : HS_HEAD[hi > 6 ? 6 : hi]); hs_add(h, t, (*f ? .60 + .20 * u : .10 + .35 * u) * k);
    if (!strcmp(f, "rectangular") && *hw_get(q, "face")) hs_add(h, "head/head-scale-vert-incr", .25); if (!strcmp(f, "round") && *hw_get(q, "face")) hs_add(h, "cheek/@-cheek-volume-incr", .35);
    int used = 0; for (int i = 0; i < 4; ) { int a = (int)(hw_rnd(&h->rng) * 10); if (a > 9) a = 9; if (used >> a & 1) continue; used |= 1 << a; snprintf(t, sizeof t, "asym/%s-%c", HS_ASYM[a], "lr"[hw_rnd(&h->rng) < .5]); hs_add(h, t, .10 + .20 * hw_rnd(&h->rng)); i++; }      /* nenhum rosto e igual dos dois lados */
    int np = 1; for (const char *p = an; *p; p++) np += *p == ',';
    for (size_t i = 0; i < sizeof HS_PEOPLE / sizeof *HS_PEOPLE; i++) { const char *p = strstr(an, HS_PEOPLE[i].name); const size_t l = strlen(HS_PEOPLE[i].name); if (!p || (p > an && p[-1] != ',') || (p[l] && p[l] != ',')) continue; for (int j = 0; j < 7 && HS_PEOPLE[i].b[j].t; j++) hs_add(h, HS_PEOPLE[i].b[j].t, HS_PEOPLE[i].b[j].w * (.5 + hw_rnd(&h->rng)) * k / np); }      /* de metade a uma vez e meia: tendencia, nunca molde */
    if (h->weight > .6) { hs_add(h, "head/head-fat-incr", (h->weight - .6) * 1.2); if (h->weight > .75) hs_add(h, "neck/neck-double-incr", (h->weight - .75) * 2); } else if (h->weight < .28) hs_add(h, "head/head-fat-decr", (.28 - h->weight) * 1.5);
    if (h->age > 55) { hs_add(h, "eyes/@-eye-bag-incr", (h->age - 55) / 35 * .5); hs_add(h, "mouth/mouth-laugh-lines-in", (h->age - 55) / 35 * .4); }
    for (int i = 0; i < h->base->n; i++) h->p[i] = bv_add(h->p[i], h->id[i]);
}

/* ----- esqueleto: 53 ossos, pelos centros dos cubos de junta; nomes e papeis de docs/body/rig.md ----- */
#define HS_NB 53
typedef struct { char name[32], role[16]; int parent, src; BdV a, b; BdM m; } HsBone;      /* a, b: comeco e fim; src: posicao no arquivo de pesos */
static const struct { const char *from, *to, *role; } HS_BONE[] = {{"Root", "root", "root"}, {"pelvis", "pelvis", "pelvis"}, {"spine_01", "spine_1", "spine"}, {"spine_02", "spine_2", "spine"}, {"spine_03", "chest", "chest"}, {"neck_01", "neck_1", "neck"}, {"head", "head", "head"}, {"clavicle", "clavicle", "girdle"}, {"upperarm", "upper_arm", "fore_1"}, {"lowerarm", "forearm", "fore_2"}, {"hand", "hand", "fore_3"}, {"thigh", "thigh", "hind_1"}, {"calf", "shin", "hind_2"}, {"foot", "foot", "hind_3"}, {"ball", "toes", "hind_4"}};
static BdV hs_cube(const HsMan *h, const BdJ *e) {
    const char *c = bj_s(e, "cube_name", ""); BdV s = bv(0, 0, 0); for (int i = 0; i < h->ncube; i++) if (!strcmp(h->cube[i].name, c) && h->cube[i].n) { for (int k = 0; k < h->cube[i].n; k++) s = bv_add(s, h->p[h->cube[i].v[k]]); return bv_mul(s, 1.0 / h->cube[i].n); }
    const BdJ *v = bj_get(e, "vertex_indices"); int n = 0; for (int i = 0; v && i < v->nv; i++) { const int k = (int)v->v[i]->n; if (k >= 0 && k < h->base->n) { s = bv_add(s, h->p[k]); n++; } } if (!n) bd_fail(g_hb_fix, "the skeleton file names a joint that the body does not have: %s", c); return bv_mul(s, 1.0 / n);
}
/* eixos do osso: Y ao longo dele, girado de `roll`, partindo do menor giro que leva o Y (para tras, no mundo) ate ele */
static BdM hs_axes(BdV a, BdV b, double roll) { const BdV d = bv_norm(bv_sub(b, a)); const BdQ q = bq_mul(bq_axis(d, roll), bq_mul(bq_between(bv(0, 0, -1), d), bq_axis(bv(1, 0, 0), -BD_PI / 2))); return bm_trs(a, bq_norm(q), bv(1, 1, 1)); }
static int hs_rig(HsMan *h, HsBone *B) {
    const BdJ *j = hb_json("rigs/standard/rig.game_engine.json"); int n = 0; char *done = BD_NEW(char, j->nv); int *at = BD_NEW(int, j->nv);
    while (n < j->nv && n < HS_NB) {
        int hit = 0; for (int i = 0; i < j->nv && n < HS_NB; i++) {
            if (done[i]) continue; const BdJ *e = j->v[i]; const char *pa = bj_s(e, "parent", ""); int p = -1; if (*pa) { for (int k = 0; k < j->nv; k++) if (!strcmp(j->v[k]->key, pa) && done[k]) p = at[k]; if (p < 0) continue; }
            HsBone *o = B + n; char base[32]; snprintf(base, sizeof base, "%s", e->key); const size_t l = strlen(base); char side = 0; if (l > 2 && base[l - 2] == '_' && (base[l - 1] == 'l' || base[l - 1] == 'r')) { side = (char)toupper(base[l - 1]); base[l - 2] = 0; }
            o->name[0] = 0; for (size_t k = 0; k < sizeof HS_BONE / sizeof *HS_BONE; k++) if (!strcmp(base, HS_BONE[k].from)) { snprintf(o->name, 24, "%s", HS_BONE[k].to); snprintf(o->role, sizeof o->role, "%s", HS_BONE[k].role); }
            if (!o->name[0]) { char *u = strrchr(base, '_'); if (!u) bd_fail(g_hb_fix, "unknown bone %s", base); *u = 0; snprintf(o->name, 24, "%.16s_%d", base, atoi(u + 1)); snprintf(o->role, sizeof o->role, "finger"); }
            if (side) { const size_t z = strlen(o->name); o->name[z] = '_'; o->name[z + 1] = side; o->name[z + 2] = 0; }
            o->parent = p; o->a = hs_cube(h, bj_get(e, "head")); o->b = hs_cube(h, bj_get(e, "tail")); o->m = hs_axes(o->a, o->b, bj_d(e, "roll", 0)); o->src = i; at[i] = n++; done[i] = 1; hit = 1;
        }
        if (!hit) bd_fail(g_hb_fix, "the skeleton file has a loop");
    }
    return n;
}
/* pesos do corpo: 8 por vertice (BD_K), osso na ordem de B */
static void hs_weights(HsMan *h, const HsBone *B, int nb, int **oj, double **ow) {
    const int n = h->base->n; int *J = BD_NEW(int, n * BD_K); double *W = BD_NEW(double, n * BD_K); const BdJ *j = bj_get(hb_json("rigs/standard/weights.game_engine.json"), "weights"), *r = hb_json("rigs/standard/rig.game_engine.json");
    for (int b = 0; b < nb; b++) { const BdJ *l = bj_get(j, r->v[B[b].src]->key); for (int i = 0; l && i < l->nv; i++) { double p[2]; if (bj_nums(l->v[i], p, 2) < 2 || p[0] < 0 || p[0] >= n || p[1] <= 0) continue; double *w = W + (int)p[0] * BD_K; int *q = J + (int)p[0] * BD_K, k = 0; for (int e = 1; e < BD_K; e++) if (w[e] < w[k]) k = e; if (p[1] > w[k]) { w[k] = p[1]; q[k] = b; } } }
    *oj = J; *ow = W;
}
/* os quatro pesos maiores de uma mistura, somando 1 */
static void hs_four(double *acc, int nb, int *j, double *w) {
    double s = 0; for (int k = 0; k < 4; k++) { int b = 0; for (int i = 1; i < nb; i++) if (acc[i] > acc[b]) b = i; j[k] = acc[b] > 0 ? b : 0; w[k] = acc[b] > 0 ? acc[b] : 0; s += w[k]; acc[b] = 0; } if (s <= 0) { w[0] = s = 1; } for (int k = 0; k < 4; k++) w[k] /= s;
}
