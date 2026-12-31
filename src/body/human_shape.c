/* ---------- body/human_shape.c: a forma da pessoa: corpo, ascendencia, tracos do rosto, expressoes e esqueleto (docs/body/models.md) ----------
 * So soma alvos CC0 do MakeHuman (deslocamentos por vertice). Os numeros da mistura saem de macrodetails/macro.json: cada medida de 0 a 1 cai numa faixa
 * entre dois nomes, e cada alvo pesa o produto dos nomes que ele tem. */
typedef struct { const char *t; double w; } HuBias;      /* "@" vira l e r */
/* os dados tem tres bases de rosto (african, asian, caucasian). As outras ascendencias sao misturas dessas com ajustes leves de osso, nariz e olho, por aproximacao */
typedef struct { const char *name; double race[3]; const char *lo, *hi; HuBias b[7]; } HuPeople;      /* lo, hi: do tom mais claro ao mais escuro que a semente sorteia */
static const HuPeople HU_PEOPLE[] = {
    {"black", {1, 0, 0}, "#7a5240", "#3a2620", {{0, 0}}},
    {"east_asian", {0, 1, 0}, "#d6b08f", "#b48460", {{"nose/nose-hump-decr", .30}, {"nose/nose-scale-depth-decr", .15}}},
    {"white", {0, 0, 1}, "#e6c1aa", "#c4957a", {{0, 0}}},
    {"southeast_asian", {.20, .68, .12}, "#b98a62", "#7d5439", {{"nose/nose-width2-incr", .15}, {"mouth/mouth-lowerlip-volume-incr", .15}}},
    {"indigenous", {.08, .60, .32}, "#a5714e", "#6e4530", {{"cheek/@-cheek-bones-incr", .40}, {"nose/nose-hump-incr", .30}, {"nose/nose-width2-incr", .25}, {"chin/chin-width-incr", .20}, {"head/head-scale-horiz-incr", .15}}},
    {"south_asian", {.16, .10, .74}, "#a67450", "#573829", {{"eyes/@-eye-scale-incr", .20}, {"nose/nose-hump-incr", .20}, {"mouth/mouth-lowerlip-volume-incr", .20}, {"eyes/@-eye-bag-incr", .12}}},
    {"arab", {.12, .02, .86}, "#c2946f", "#8a5e40", {{"nose/nose-hump-incr", .35}, {"nose/nose-scale-vert-incr", .20}, {"eyebrows/eyebrows-trans-down", .15}}},
    {"mediterranean", {.06, .02, .92}, "#cfa184", "#a87a59", {{"nose/nose-hump-incr", .20}}},
    {"latino", {.18, .30, .52}, "#b98863", "#7d543a", {{"cheek/@-cheek-bones-incr", .15}}},
    {"pacific", {.34, .42, .24}, "#99694a", "#5c3b2b", {{"nose/nose-width2-incr", .25}, {"chin/chin-width-incr", .20}, {"head/head-scale-horiz-incr", .15}}},
    {"mixed", {0, 0, 0}, "#b98a69", "#6a4833", {{0, 0}}} };
static const struct { const char *name, *hex; } HU_TONE[] = {{"very_light", "#eecdb9"}, {"light", "#dfb59b"}, {"medium", "#b98a69"}, {"tan", "#a07050"}, {"brown", "#7a5039"}, {"dark", "#573829"}, {"very_dark", "#38241d"}, {"green", "#5f8f3c"}, {"blue", "#5576a8"}, {"red", "#a8483a"}, {"purple", "#7d5a8c"}, {"gray", "#7f8386"}};

/* tracos sorteados: (menos, mais, quanto) */
static const struct { const char *less, *more; double amp; } HU_TRAIT[] = {
    {"nose/nose-scale-horiz-decr", "nose/nose-scale-horiz-incr", .45}, {"nose/nose-scale-vert-decr", "nose/nose-scale-vert-incr", .4}, {"nose/nose-scale-depth-decr", "nose/nose-scale-depth-incr", .4}, {"nose/nose-hump-decr", "nose/nose-hump-incr", .5}, {"nose/nose-point-down", "nose/nose-point-up", .4}, {"nose/nose-point-width-decr", "nose/nose-point-width-incr", .5},
    {"mouth/mouth-scale-horiz-decr", "mouth/mouth-scale-horiz-incr", .4}, {"mouth/mouth-upperlip-volume-decr", "mouth/mouth-upperlip-volume-incr", .5}, {"mouth/mouth-lowerlip-volume-decr", "mouth/mouth-lowerlip-volume-incr", .5}, {"mouth/mouth-cupidsbow-decr", "mouth/mouth-cupidsbow-incr", .5}, {"cheek/@-cheek-bones-decr", "cheek/@-cheek-bones-incr", .5}, {"cheek/@-cheek-volume-decr", "cheek/@-cheek-volume-incr", .4},
    {"chin/chin-width-decr", "chin/chin-width-incr", .45}, {"chin/chin-bones-decr", "chin/chin-bones-incr", .45}, {"chin/chin-prominent-decr", "chin/chin-prominent-incr", .4}, {"chin/chin-height-decr", "chin/chin-height-incr", .4}, {"eyes/@-eye-scale-decr", "eyes/@-eye-scale-incr", .3}, {"eyes/@-eye-corner2-down", "eyes/@-eye-corner2-up", .45}, {"eyes/@-eye-trans-in", "eyes/@-eye-trans-out", .3},
    {"eyebrows/eyebrows-angle-down", "eyebrows/eyebrows-angle-up", .4}, {"eyebrows/eyebrows-trans-down", "eyebrows/eyebrows-trans-up", .3}, {"forehead/forehead-scale-vert-decr", "forehead/forehead-scale-vert-incr", .35}, {"ears/@-ear-scale-decr", "ears/@-ear-scale-incr", .4} };
static const char *const HU_HEAD[] = {"oval", "round", "rectangular", "square", "diamond", "triangular", "invertedtriangular"};
static const char *const HU_HEADW[] = {"oval", "round", "oval", "diamond", "invertedtriangular", "round", "oval"};
static const char *const HU_ASYM[] = {"asym-brown-1", "asym-brown-2", "asym-cheek-1", "asym-eye-1", "asym-eye-4", "asym-jaw-1", "asym-mouth-1", "asym-mouth-2", "asym-nose-1", "asym-nose-4"};
/* o que cada palavra do pedido faz no rosto; o prefixo em `off` diz quais tracos deixam de ser sorteados */
static const struct { const char *key, *val, *off; HuBias b[5]; } HU_SAID[] = {
    {"nose", "big", "nose/nose-scale", {{"nose/nose-scale-horiz-incr", .55}, {"nose/nose-scale-vert-incr", .50}, {"nose/nose-scale-depth-incr", .60}}}, {"nose", "small", "nose/nose-scale", {{"nose/nose-scale-horiz-decr", .50}, {"nose/nose-scale-vert-decr", .45}, {"nose/nose-scale-depth-decr", .45}}}, {"nose", "wide", "nose/nose-scale-horiz", {{"nose/nose-scale-horiz-incr", .65}, {"nose/nose-nostrils-width-incr", .35}}}, {"nose", "narrow", "nose/nose-scale-horiz", {{"nose/nose-scale-horiz-decr", .65}, {"nose/nose-point-width-decr", .35}}},
    {"nose", "hooked", "nose/nose-hump|nose/nose-point-", {{"nose/nose-hump-incr", .85}, {"nose/nose-point-down", .45}, {"nose/nose-scale-vert-incr", .25}}}, {"nose", "flat", "nose/nose-scale-depth|nose/nose-hump", {{"nose/nose-scale-depth-decr", .65}, {"nose/nose-hump-decr", .45}, {"nose/nose-scale-horiz-incr", .25}}}, {"nose", "upturned", "nose/nose-hump|nose/nose-point-", {{"nose/nose-point-up", .65}, {"nose/nose-hump-decr", .40}, {"nose/nose-scale-vert-decr", .20}}}, {"nose", "bulbous", "nose/nose-point-width", {{"nose/nose-point-width-incr", .80}, {"nose/nose-volume-incr", .35}}}, {"nose", "straight", "nose/nose-hump", {{"nose/nose-greek-incr", .30}}},
    {"mouth", "full", "mouth/mouth-upperlip-volume|mouth/mouth-lowerlip-volume", {{"mouth/mouth-upperlip-volume-incr", .75}, {"mouth/mouth-lowerlip-volume-incr", .75}, {"mouth/mouth-upperlip-height-incr", .25}, {"mouth/mouth-lowerlip-height-incr", .25}}}, {"mouth", "thin", "mouth/mouth-upperlip-volume|mouth/mouth-lowerlip-volume", {{"mouth/mouth-upperlip-volume-decr", .70}, {"mouth/mouth-lowerlip-volume-decr", .70}, {"mouth/mouth-upperlip-height-decr", .30}, {"mouth/mouth-lowerlip-height-decr", .30}}}, {"mouth", "wide", "mouth/mouth-scale-horiz", {{"mouth/mouth-scale-horiz-incr", .60}}}, {"mouth", "small", "mouth/mouth-scale-horiz", {{"mouth/mouth-scale-horiz-decr", .60}}},
    {"eye_shape", "big", "eyes/@-eye-scale", {{"eyes/@-eye-scale-incr", .50}, {"eyes/@-eye-height2-incr", .25}}}, {"eye_shape", "small", "eyes/@-eye-scale", {{"eyes/@-eye-scale-decr", .50}}}, {"eye_shape", "round", "eyes/@-eye-corner2", {{"eyes/@-eye-height2-incr", .55}, {"eyes/@-eye-scale-incr", .10}}}, {"eye_shape", "narrow", "eyes/@-eye-corner2", {{"eyes/@-eye-height2-decr", .45}, {"eyes/@-eye-corner2-up", .35}}}, {"eye_shape", "almond", "eyes/@-eye-corner2", {{"eyes/@-eye-corner2-up", .45}, {"eyes/@-eye-height3-decr", .25}}}, {"eye_shape", "hooded", "eyes/@-eye-corner2", {{"eyes/@-eye-eyefold-down", .60}, {"eyes/@-eye-corner2-down", .30}}}, {"eye_shape", "deep", "eyebrows/eyebrows-trans", {{"eyes/@-eye-push1-in", .35}, {"eyes/@-eye-push2-in", .35}, {"eyebrows/eyebrows-trans-forward", .35}}} };
/* formas que o arquivo leva: nome -> ate dois alvos de musculo */
#define HU_NK 15
static const struct { const char *name; HuBias t[2]; } HU_KEY[HU_NK] = {
    {"blink_left", {{"eye-left-closure", 1}}}, {"blink_right", {{"eye-right-closure", 1}}}, {"eyes_wide", {{"eye-left-opened-up", 1}, {"eye-right-opened-up", 1}}}, {"squint", {{"eye-left-slit", 1}, {"eye-right-slit", 1}}}, {"brow_down", {{"eyebrows-left-down", 1}, {"eyebrows-right-down", 1}}}, {"brow_up", {{"eyebrows-left-up", 1}, {"eyebrows-right-up", 1}}}, {"brow_inner_up", {{"eyebrows-left-inner-up", 1}, {"eyebrows-right-inner-up", 1}}},
    {"jaw_open", {{"mouth-open", 1}}}, {"smile", {{"mouth-corner-puller", 1}}}, {"lip_raise", {{"mouth-upward-retraction", .6}}}, {"frown", {{"mouth-depression", 1}}}, {"pucker", {{"mouth-pursing", 1}}}, {"lips_part", {{"mouth-parling", 1}}}, {"lips_press", {{"mouth-compression", 1}}}, {"sneer", {{"nose-left-elevation", 1}, {"nose-right-elevation", 1}}} };
#define HU_JAW 7
/* a cara com que a pessoa sai: pesos das formas acima */
static const struct { const char *name; HuBias k[5]; } HU_FACE[] = {
    {"relaxed", {{"smile", .22}, {"squint", .10}}}, {"neutral", {{0, 0}}}, {"smile", {{"smile", .80}, {"squint", .35}, {"lip_raise", .15}}}, {"laugh", {{"smile", .90}, {"squint", .55}, {"lip_raise", .55}, {"jaw_open", .22}}}, {"serious", {{"brow_down", .35}, {"lips_press", .30}, {"squint", .15}}}, {"angry", {{"brow_down", .95}, {"squint", .40}, {"sneer", .45}, {"lips_press", .45}}},
    {"sad", {{"brow_inner_up", .85}, {"frown", .60}, {"squint", .20}}}, {"surprised", {{"brow_up", .90}, {"eyes_wide", .70}, {"jaw_open", .45}}}, {"tired", {{"blink_left", .30}, {"blink_right", .30}, {"brow_inner_up", .20}, {"frown", .20}}} };
/* massa muscular e peso, de 0 a 1; massa corporal em relacao a comum da idade */
static const struct { const char *name; double muscle, weight, mass; } HU_BUILD[] = {{"average", .52, .50, 1}, {"very_slim", .36, .16, .72}, {"slim", .42, .30, .82}, {"athletic", .75, .47, 1.06}, {"strong", .92, .60, 1.22}, {"chubby", .46, .78, 1.24}, {"heavy", .48, .97, 1.50}};

typedef struct {
    const HwAsk *q; uint32_t rng, wear, form; int woman; double age, tall, muscle, weight, race[3], mass; const char *top; double seg[5], part[7];      /* top: base de rosto que mais pesa; seg: comprimentos pedidos (HU_SEG); part: quanto cada parte foge da media, em desvios (HU_PART); form: sorteio do porte, a parte do sorteio do rosto */
    int brute, custom; double k[HW_NP];      /* k: proporcoes pedidas (1 = normal); brute: muscle huge, um conjunto pronto delas; custom: alguma difere de 1 */
    HbObj *base; HbCube cube[200]; int ncube; BdV *p, *id; char skin[8]; BdJ *recipe;      /* id: tracos desta pessoa, ja em p */
} HuMan;
static double hu_gauss(uint32_t *r) { double u = hw_rnd(r); const double v = hw_rnd(r); if (u < 1e-9) u = 1e-9; return bd_clamp(sqrt(-2 * log(u)) * cos(2 * BD_PI * v) * .5, -1, 1); }
static double hu_norm(uint32_t *r) { double s = 0; for (int i = 0; i < 6; i++) s += hw_rnd(r); return bd_clamp((s - 3) * 1.41421356, -2.1, 2.1); }      /* normal, sem os extremos */
static void hu_add(HuMan *h, const char *t, double w) {      /* soma um alvo, dos dois lados se tem "@", e anota na receita */
    const char *at = strchr(t, '@'); char nm[160]; if (fabs(w) < 1e-6) return;
    for (int s = 0; s < (at ? 2 : 1); s++) { if (at) snprintf(nm, sizeof nm, "%.*s%c%s", (int)(at - t), t, "lr"[s], at + 1); else snprintf(nm, sizeof nm, "%s", t); if (hb_target(h->id, h->base->n, nm, w)) { const BdJ *o = bj_get(h->recipe, nm); bj_set(h->recipe, nm, bj_num((o ? o->n : 0) + w)); } }
}
static double hu_grow(double age, int woman) {      /* altura mediana (m) */
    static const double G[][3] = {{1, .76, .74}, {2, .87, .86}, {5, 1.09, 1.08}, {8, 1.28, 1.28}, {11, 1.44, 1.45}, {13, 1.56, 1.57}, {15, 1.70, 1.62}, {18, 1.76, 1.63}, {55, 1.76, 1.63}, {90, 1.70, 1.57}};
    for (int i = 1; i < 10; i++) if (age <= G[i][0]) { const double t = (age - G[i - 1][0]) / (G[i][0] - G[i - 1][0]); return G[i - 1][1 + woman] + bd_clamp(t, 0, 1) * (G[i][1 + woman] - G[i - 1][1 + woman]); } return G[9][1 + woman];
}
static void hu_hex(const char *h, double *c) { unsigned v = 0; sscanf(h + 1, "%6x", &v); for (int i = 0; i < 3; i++) c[i] = (v >> (16 - 8 * i) & 255) / 255.0; }
/* quem e a pessoa: medidas e tons, da resposta das palavras */
static void hu_who(HuMan *h) {
    const HwAsk *q = h->q; h->woman = hw_is(q, "sex", "female"); h->age = bd_clamp(atof(hw_get(q, "age")), 1, 90); const char *t = hw_get(q, "height"); const double med = hu_grow(h->age, h->woman), sd = med * .039; h->recipe = bj_new(BJ_OBJ);
    h->tall = isdigit((unsigned char)*t) ? bd_clamp(atof(t), .5, 3.0) : !strcmp(t, "very_tall") ? med + (2.9 + .5 * hu_norm(&h->form)) * sd : !strcmp(t, "tall") ? med + (1.7 + .25 * hu_norm(&h->form)) * sd : !strcmp(t, "short") ? med - (1.7 + .25 * hu_norm(&h->form)) * sd : med + (q->v[hw_id("height")].said ? .35 : .95) * sd * hu_norm(&h->form);
    int b = 0; for (int i = 0; i < (int)(sizeof HU_BUILD / sizeof *HU_BUILD); i++) if (hw_is(q, "build", HU_BUILD[i].name)) b = i; h->mass = HU_BUILD[b].mass;
    { static const struct { const char *name; double v; } MU[] = {{"weak", .20}, {"average", .52}, {"strong", .84}, {"very_strong", .97}}; const double was = HU_BUILD[b].muscle; h->muscle = was; for (int i = 0; i < 4; i++) if (hw_is(q, "muscle", MU[i].name) && !(hw_is(q, "build", "athletic") && i == 2)) h->muscle = MU[i].v; h->mass *= 1 + .22 * (h->muscle - was); h->muscle = bd_clamp(h->muscle + .055 * hu_norm(&h->form), .02, .99); const double dw = .055 * hu_norm(&h->form); h->weight = bd_clamp(HU_BUILD[b].weight + dw, .02, .99); h->mass *= 1 + .8 * dw; } if (h->woman && h->muscle > .55) h->muscle = .55 + (h->muscle - .55) * .6;      /* na base, musculo tambem engrossa pescoco e queixo */
    h->brute = hw_is(q, "muscle", "huge") && h->age >= 18; if (h->brute) { h->muscle = .99; h->weight = .55; h->mass = 1.9; }      /* o porte pedido (heavy) nao vira barriga */
    { static const double BRUTE[HW_NP] = {2, .9, 1.5, 1.3, 1.25, 1.05, 1.04, 1.85, 1.85, 1.38, 1.6, 1.55, 1.25, 0};
      for (int i = 0; i < HW_NP; i++) { const int kid_ok = i == HW_P_HEAD || i == HW_P_HANDS || i == HW_P_FEET || i == HW_P_EARS; double v = q->prop[i] > 0 && (h->age >= 18 || kid_ok) ? q->prop[i] : h->brute ? BRUTE[i] : i == HW_P_EARS ? 0 : 1; h->k[i] = v; h->custom |= i == HW_P_EARS ? v > 0 : fabs(v - 1) > 1e-3; }      /* num menor so cabeca, maos, pes e orelhas mudam */
      h->mass *= bd_clamp(1 + .5 * (h->k[HW_P_ARMS] + h->k[HW_P_CHEST] + h->k[HW_P_THIGHS] - 3) * (h->brute ? 0 : 1), .6, 2.5); }
    double lo[3] = {0}, hi[3] = {0}, u = hw_rnd(&h->rng); int n = 0; const char *an = hw_get(q, "ancestry");
    for (const char *p = an; *p; ) { const size_t l = strcspn(p, ","); for (size_t i = 0; i < sizeof HU_PEOPLE / sizeof *HU_PEOPLE; i++) if (strlen(HU_PEOPLE[i].name) == l && !strncmp(HU_PEOPLE[i].name, p, l)) { const HuPeople *P = HU_PEOPLE + i; double r[3], s = 0, a[3], c[3]; for (int k = 0; k < 3; k++) { r[k] = P->race[k]; if (!strcmp(P->name, "mixed")) r[k] = .15 - log(1e-6 + hw_rnd(&h->rng)); s += r[k]; } hu_hex(P->lo, a); hu_hex(P->hi, c); for (int k = 0; k < 3; k++) { h->race[k] += r[k] / s; lo[k] += a[k]; hi[k] += c[k]; } n++; } p += l; if (*p) p++; }
    for (int k = 0; k < 3; k++) { h->race[k] /= n ? n : 1; lo[k] /= n ? n : 1; hi[k] /= n ? n : 1; } if (!n) { h->race[2] = 1; hu_hex(HU_PEOPLE[2].lo, lo); hu_hex(HU_PEOPLE[2].hi, hi); }
    h->top = h->race[0] >= h->race[1] && h->race[0] >= h->race[2] ? "african" : h->race[1] >= h->race[2] ? "asian" : "caucasian";
    if (!strcmp(an, "mixed")) u = bd_clamp(.55 * u + .75 * h->race[0], 0, 1);      /* o tom acompanha a mistura */
    if (n > 1 && h->race[0] > .2 && h->race[0] < .8) { u = .3 + .7 * u; for (int k = 0; k < 3; k++) lo[k] *= .95; }      /* a media simples de uma pele escura e uma clara sai clara demais na luz do retrato */
    const char *sk = hw_get(q, "skin"); if (sk[0] == '#') { snprintf(h->skin, sizeof h->skin, "%.7s", sk); return; }
    double c[3]; for (int k = 0; k < 3; k++) c[k] = lo[k] + (hi[k] - lo[k]) * u; for (size_t i = 0; i < sizeof HU_TONE / sizeof *HU_TONE; i++) if (!strcmp(HU_TONE[i].name, sk)) { double z[3]; hu_hex(HU_TONE[i].hex, z); const double j = 1 + .05 * hu_gauss(&h->rng); for (int k = 0; k < 3; k++) c[k] = bd_clamp(z[k] * j, 0, 1); }
    /* pele clara saia lavada sob as luzes de um jogo: aquece e escurece; o peso cai a zero na pele media */
    { static const double k[3] = {0.86, 0.78, 0.73}; const double w = bd_clamp((c[0] - 0.68) / 0.12, 0, 1); for (int i = 0; i < 3; i++) c[i] *= 1 - w * (1 - k[i]); }
    snprintf(h->skin, sizeof h->skin, "#%02x%02x%02x", (int)lround(c[0] * 255), (int)lround(c[1] * 255), (int)lround(c[2] * 255));
}
/* corpo: a partir da malha base */
typedef struct { const char *n[2]; double w[2]; } HuPart;
static HuPart hu_part(const BdJ *macro, const char *key, double v) {      /* os dois nomes entre os quais v cai, e quanto de cada */
    HuPart r = {{"", ""}, {0, 0}}; const BdJ *p = bj_get(bj_get(bj_get(macro, "macrotargets"), key), "parts");
    for (int i = 0; p && i < p->nv; i++) { const double a = bj_d(p->v[i], "lowest", 0), b = bj_d(p->v[i], "highest", 1); if (v <= a || v >= b) continue; r.n[0] = bj_s(p->v[i], "low", ""); r.n[1] = bj_s(p->v[i], "high", ""); r.w[1] = (v - a) / (b - a); r.w[0] = 1 - r.w[1]; }
    return r;
}
static void hu_body(HuMan *h) {
    char p[1500], t[260]; snprintf(p, sizeof p, "%s/3dobjs/base.obj", g_hb.core); h->base = hb_obj(p, h->cube, &h->ncube); const int n = h->base->n; h->p = BD_NEW(BdV, n); h->id = BD_NEW(BdV, n); memcpy(h->p, h->base->p, sizeof(BdV) * (size_t)n);
    const BdJ *mj = hb_json("targets/macrodetails/macro.json"); const double a = h->age, ma = a <= 10 ? .1875 * (a - 1) / 9 : a <= 25 ? .1875 + (.5 - .1875) * (a - 10) / 15 : .5 + .5 * (a - 25) / 65;      /* a escala de idade: 1 ano, 10, 25 e 90 */
    const HuPart G = hu_part(mj, "gender", h->woman ? 0 : 1), A = hu_part(mj, "age", ma), M = hu_part(mj, "muscle", h->muscle), W = hu_part(mj, "weight", h->weight), P = hu_part(mj, "proportions", .75), C = hu_part(mj, "cupsize", bd_clamp(.5 + .22 * hu_gauss(&h->rng) + (h->weight - .5) * .25, .1, .9)), F = hu_part(mj, "firmness", bd_clamp(.55 - (a - 25) * .006, .15, .6)); static const char *const R[3] = {"african", "asian", "caucasian"};
    #define HU_LT 1e-3
    for (int g = 0; g < 2; g++) for (int i = 0; i < 2; i++) {
        const double ga = G.w[g] * A.w[i]; if (ga < HU_LT) continue; for (int r = 0; r < 3; r++) if (ga * h->race[r] > HU_LT) { snprintf(t, sizeof t, "macrodetails/%s-%s-%s", R[r], G.n[g], A.n[i]); if (!hb_target(h->p, n, t, ga * h->race[r])) bd_fail(g_hb_fix, "a body shape is missing: %s", t); }
        for (int m = 0; m < 2; m++) for (int w = 0; w < 2; w++) { const double x = ga * M.w[m] * W.w[w]; if (x < HU_LT) continue; snprintf(t, sizeof t, "macrodetails/universal-%s-%s-%s-%s", G.n[g], A.n[i], M.n[m], W.n[w]); hb_target(h->p, n, t, x);
            for (int k = 0; k < 2; k++) if (*P.n[k] && x * P.w[k] > HU_LT) { snprintf(t, sizeof t, "macrodetails/proportions/%s-%s-%s-%s-%s", G.n[g], A.n[i], M.n[m], W.n[w], P.n[k]); hb_target(h->p, n, t, x * P.w[k]); }
            for (int c = 0; c < 2 && h->woman && h->age >= 18; c++) for (int f = 0; f < 2; f++) if (x * C.w[c] * F.w[f] > HU_LT) { snprintf(t, sizeof t, "breast/%s-%s-%s-%s-%s-%s", G.n[g], A.n[i], M.n[m], W.n[w], C.n[c], F.n[f]); hb_target(h->p, n, t, x * C.w[c] * F.w[f]); } }
    }
    /* o maior peso dos dados ainda e magro: quem e gordo ganha barriga, quadril, bracos e pernas pelos alvos de cada parte */
    static const HuBias FAT[] = {{"stomach/stomach-pregnant-incr", .50}, {"stomach/stomach-tone-decr", .60}, {"torso/measure-waist-circ-incr", 1}, {"torso/torso-scale-horiz-incr", .45}, {"torso/torso-scale-depth-incr", .55}, {"hip/hip-scale-horiz-incr", .50}, {"hip/hip-scale-depth-incr", .40}, {"buttocks/buttocks-volume-incr", .50}, {"arms/@-upperarm-fat-incr", .90}, {"arms/@-lowerarm-fat-incr", .60}, {"legs/@-upperleg-fat-incr", .85}, {"legs/@-lowerleg-fat-incr", .55}};
    const double fat = bd_clamp((h->weight - .62) / .35, 0, 1) * (a < 12 ? .6 : 1); for (size_t i = 0; i < sizeof FAT / sizeof *FAT && fat > 0; i++) { const char *at = strchr(FAT[i].t, '@'); for (int e = 0; e < (at ? 2 : 1); e++) { if (at) snprintf(t, sizeof t, "%.*s%c%s", (int)(at - FAT[i].t), FAT[i].t, "lr"[e], at + 1); else snprintf(t, sizeof t, "%s", FAT[i].t); hb_target(h->p, n, t, FAT[i].w * fat); } }
}
/* musculo alem de 1 (alvos extrapolados), pescoco, orelhas e, no brutamontes, o rosto */
static void hu_brute(HuMan *h) {
    static const HuBias MUS[] = {{"torso/torso-muscle-pectoral-incr", 1.5}, {"torso/torso-muscle-dorsi-incr", 1.6}, {"torso/torso-vshape-incr", .55}, {"stomach/stomach-tone-incr", 1}, {"arms/@-upperarm-shoulder-muscle-incr", 1.6}, {"arms/@-upperarm-muscle-incr", 1.5}, {"arms/@-lowerarm-muscle-incr", 1.5}, {"legs/@-upperleg-muscle-incr", 1.3}, {"legs/@-lowerleg-muscle-incr", 1.3}};
    static const HuBias FACE[] = {{"chin/chin-width-incr", .8}, {"chin/chin-prominent-incr", .7}, {"chin/chin-bones-incr", .9}, {"eyebrows/eyebrows-angle-up", .8}, {"eyebrows/eyebrows-trans-down", 1}, {"eyebrows/eyebrows-trans-forward", 1.3}, {"forehead/forehead-trans-forward", .5}, {"mouth/mouth-angles-down", .9}, {"mouth/mouth-scale-horiz-incr", .5}, {"nose/nose-scale-horiz-incr", .6}, {"nose/nose-scale-vert-decr", .4}};
    const double mus = bd_clamp(h->k[HW_P_MUSCLE] - 1, 0, 2), neck = h->k[HW_P_NECK] - 1, ear = h->k[HW_P_EARS];
    for (size_t i = 0; i < sizeof MUS / sizeof *MUS && mus > 0; i++) hu_add(h, MUS[i].t, MUS[i].w * mus);
    for (size_t i = 0; i < sizeof FACE / sizeof *FACE && h->brute; i++) hu_add(h, FACE[i].t, FACE[i].w);
    if (fabs(neck) > 1e-3) hu_add(h, neck > 0 ? "neck/measure-neck-circ-incr" : "neck/measure-neck-circ-decr", fabs(neck) * 3);
    if (ear > 0) hu_add(h, "ears/@-ear-shape-pointed", ear);
    for (int i = 0; i < h->base->n; i++) h->p[i] = bv_add(h->p[i], h->id[i]); memset(h->id, 0, sizeof(BdV) * (size_t)h->base->n);
}
/* rosto: sem isto, todo homem e toda mulher da mesma idade tem a mesma cara */
static void hu_face(HuMan *h) {
    const double k = h->age < 14 ? .6 : 1; const HwAsk *q = h->q; const char *an = hw_get(q, "ancestry");
    for (size_t i = 0; i < sizeof HU_TRAIT / sizeof *HU_TRAIT; i++) {
        const double w = hu_gauss(&h->rng) * HU_TRAIT[i].amp * 1.35 * k; int off = 0; for (size_t s = 0; s < sizeof HU_SAID / sizeof *HU_SAID; s++) if (hw_is(q, HU_SAID[s].key, HU_SAID[s].val)) for (const char *o = HU_SAID[s].off; *o; ) { const size_t l = strcspn(o, "|"); off |= !strncmp(HU_TRAIT[i].less, o, l); o += l; if (*o) o++; }
        if (!off) hu_add(h, w > 0 ? HU_TRAIT[i].more : HU_TRAIT[i].less, fabs(w));
    }
    for (size_t s = 0; s < sizeof HU_SAID / sizeof *HU_SAID; s++) if (hw_is(q, HU_SAID[s].key, HU_SAID[s].val)) for (int j = 0; j < 5 && HU_SAID[s].b[j].t; j++) hu_add(h, HU_SAID[s].b[j].t, HU_SAID[s].b[j].w * (.9 + .2 * hw_rnd(&h->rng)) * (.4 + .6 * k));
    const char *f = hw_get(q, "face"); if (!strcmp(f, "long")) f = "rectangular"; else if (!strcmp(f, "heart")) f = "invertedtriangular"; char t[80]; const double u = hw_rnd(&h->rng); const int hi = (int)(hw_rnd(&h->rng) * 7); snprintf(t, sizeof t, "head/head-%s", *f ? f : (h->woman ? HU_HEADW : HU_HEAD)[hi > 6 ? 6 : hi]); hu_add(h, t, (*f ? .60 + .20 * u : .15 + .45 * u) * k);
    if (!strcmp(f, "rectangular") && *hw_get(q, "face")) hu_add(h, "head/head-scale-vert-incr", .25); if (!strcmp(f, "round") && *hw_get(q, "face")) hu_add(h, "cheek/@-cheek-volume-incr", .35);
    int used = 0; for (int i = 0; i < 4; ) { int a = (int)(hw_rnd(&h->rng) * 10); if (a > 9) a = 9; if (used >> a & 1) continue; used |= 1 << a; snprintf(t, sizeof t, "asym/%s-%c", HU_ASYM[a], "lr"[hw_rnd(&h->rng) < .5]); hu_add(h, t, .10 + .20 * hw_rnd(&h->rng)); i++; }      /* nenhum rosto e igual dos dois lados */
    if (h->age < 13) { hu_add(h, "head/head-age-decr", .45); hu_add(h, "eyes/@-eye-scale-incr", .25); hu_add(h, "cheek/@-cheek-volume-incr", .25); }
    if (h->woman && h->age >= 13) { static const HuBias W[] = {{"chin/chin-width-decr", .30}, {"chin/chin-bones-decr", .22}, {"neck/neck-scale-horiz-decr", .30}, {"neck/neck-scale-depth-decr", .20}, {"eyes/@-eye-scale-incr", .16}, {"nose/nose-scale-horiz-decr", .14}, {"nose/nose-scale-depth-decr", .12}}; for (size_t i = *f == 's' ? 2 : 0; i < sizeof W / sizeof *W; i++) hu_add(h, W[i].t, W[i].w * (.6 + .8 * hw_rnd(&h->rng))); }      /* a mulher da base tem o queixo e o pescoco quase iguais aos do homem */
    int np = 1; for (const char *p = an; *p; p++) np += *p == ',';
    for (size_t i = 0; i < sizeof HU_PEOPLE / sizeof *HU_PEOPLE; i++) { const char *p = strstr(an, HU_PEOPLE[i].name); const size_t l = strlen(HU_PEOPLE[i].name); if (!p || (p > an && p[-1] != ',') || (p[l] && p[l] != ',')) continue; for (int j = 0; j < 7 && HU_PEOPLE[i].b[j].t; j++) hu_add(h, HU_PEOPLE[i].b[j].t, HU_PEOPLE[i].b[j].w * (.5 + hw_rnd(&h->rng)) * k / np); }      /* de metade a uma vez e meia: tendencia, nunca molde */
    if (h->weight > .6) { hu_add(h, "head/head-fat-incr", (h->weight - .6) * 1.2); if (h->weight > .75) hu_add(h, "neck/neck-double-incr", (h->weight - .75) * 2); } else if (h->weight < .28) hu_add(h, "head/head-fat-decr", (.28 - h->weight) * 1.5);
    if (h->age > 55) { hu_add(h, "eyes/@-eye-bag-incr", (h->age - 55) / 35 * .5); hu_add(h, "mouth/mouth-laugh-lines-in", (h->age - 55) / 35 * .4); }
    for (int i = 0; i < h->base->n; i++) h->p[i] = bv_add(h->p[i], h->id[i]);
}

/* ----- proporcoes: comprimento de cada segmento, entre centros de junta, em parte da altura -----
 * Na malha base o braco sai uns 12% curto (0,145 da altura) e a coxa e a canela mudam com a mistura; a junta esta no lugar certo da malha, quem erra e a malha.
 * Os alvos de comprimento movem malha, cubos de junta e o que se apoia neles (roupa), e os pesos por vertice continuam valendo.
 * Adultos: de Leva, 1996 (centros de junta; a medida de 0,186 do braco parte do acromio, uns 4 cm acima do centro do ombro). Criancas: por aproximacao, perna mais curta quanto mais nova */
enum { HU_UARM, HU_FARM, HU_HAND, HU_THIGH, HU_SHIN, HU_NSEG };
static const struct { const char *a, *b, *t[2]; double ref[5][2], tol; } HU_SEG[HU_NSEG] = {      /* a, b: juntas; t: alvo que encurta e que alonga; ref: aos 1, 5, 10, 16 e 20 anos, homem e mulher; tol: do meio ao percentil 1 ou 99 dos adultos (levantamento de soldados, ANSUR) */
    {"shoulder", "elbow", {"arms/measure-upperarm-length-decr", "arms/measure-upperarm-length-incr"}, {{.150, .150}, {.155, .154}, {.159, .157}, {.162, .159}, {.162, .159}}, .0155},
    {"elbow", "hand", {"arms/measure-lowerarm-length-decr", "arms/measure-lowerarm-length-incr"}, {{.138, .138}, {.144, .143}, {.149, .147}, {.154, .150}, {.154, .150}}, .0170},
    {"hand", "", {"hands/@-hand-scale-decr", "hands/@-hand-scale-incr"}, {{.114, .114}, {.110, .110}, {.108, .107}, {.108, .104}, {.108, .104}}, .0115},
    {"upper-leg", "knee", {"legs/measure-upperleg-height-decr", "legs/measure-upperleg-height-incr"}, {{.198, .198}, {.222, .222}, {.238, .236}, {.243, .238}, {.243, .238}}, .0260},
    {"knee", "ankle", {"legs/measure-lowerleg-height-decr", "legs/measure-lowerleg-height-incr"}, {{.186, .186}, {.218, .218}, {.240, .238}, {.249, .245}, {.249, .245}}, .0220} };
static double hu_ref(int k, double age, int woman) { static const double A[5] = {1, 5, 10, 16, 20}; int i = 1; while (i < 4 && age > A[i]) i++; const double t = bd_clamp((age - A[i - 1]) / (A[i] - A[i - 1]), 0, 1); return HU_SEG[k].ref[i - 1][woman] + t * (HU_SEG[k].ref[i][woman] - HU_SEG[k].ref[i - 1][woman]); }
static BdV hu_joint(const HuMan *h, const BdV *p, const char *name) { char t[40]; snprintf(t, sizeof t, "joint-l-%s", name); BdV s = bv(0, 0, 0); for (int i = 0; i < h->ncube; i++) if (!strcmp(h->cube[i].name, t) && h->cube[i].n) { for (int k = 0; k < h->cube[i].n; k++) s = bv_add(s, p[h->cube[i].v[k]]); return bv_mul(s, 1. / h->cube[i].n); } bd_fail(g_hb_fix, "the base body has no joint %s", name); return s; }
#define HU_SKIN 13380      /* os primeiros vertices da base sao a pele; depois vem as juntas e guias */
static double hu_high(const BdV *p) { double lo = 9, hi = -9; for (int i = 0; i < HU_SKIN; i++) { lo = fmin(lo, p[i].y); hi = fmax(hi, p[i].y); } return hi - lo; }
/* todos os segmentos de p, em parte da altura; tip: vertice da ponta do dedo medio */
static void hu_measure(const HuMan *h, const BdV *p, int tip, double *o) { const double H = hu_high(p); for (int k = 0; k < HU_NSEG; k++) o[k] = bv_dist(hu_joint(h, p, HU_SEG[k].a), k == HU_HAND ? p[tip] : hu_joint(h, p, HU_SEG[k].b)) / H; }
static int hu_tip(const HuMan *h) { const BdV c = hu_joint(h, h->base->p, "hand"), e = hu_joint(h, h->base->p, "elbow"), d = bv_norm(bv_sub(c, e)); int b = 0; double far = -9; for (int i = 0; i < HU_SKIN; i++) if (h->base->p[i].x > 0) { const BdV v = bv_sub(h->base->p[i], c); const double t = bv_dot(v, d); if (bv_len(v) < .30 && t > far) { far = t; b = i; } } return b; }
static void hu_limbs(HuMan *h) {
    const int n = h->base->n, tip = hu_tip(h); BdV *d[HU_NSEG][2], *p = BD_NEW(BdV, n); double w[HU_NSEG] = {0}, m[HU_NSEG];
    for (int k = 0; k < HU_NSEG; k++) for (int e = 0; e < 2; e++) { d[k][e] = BD_NEW(BdV, n); const char *t = HU_SEG[k].t[e], *at = strchr(t, '@'); char nm[100]; for (int s = 0; s < (at ? 2 : 1); s++) { if (at) snprintf(nm, sizeof nm, "%.*s%c%s", (int)(at - t), t, "lr"[s], at + 1); else snprintf(nm, sizeof nm, "%s", t); if (!hb_target(d[k][e], n, nm, 1)) bd_fail(g_hb_fix, "a body shape is missing: %s", nm); } }
    #define HU_MOVE(W) do { memcpy(p, h->p, sizeof(BdV) * (size_t)n); for (int k_ = 0; k_ < HU_NSEG; k_++) if ((W)[k_] != 0) { const BdV *q_ = d[k_][(W)[k_] > 0]; const double f_ = fabs((W)[k_]); for (int i_ = 0; i_ < n; i_++) p[i_] = bv_mad(p[i_], q_[i_], f_); } } while (0)
    for (int it = 0; it < 12; it++) {      /* cada alvo muda quase so o proprio segmento, mas a perna muda a altura e com ela todos: poucas voltas bastam */
        HU_MOVE(w); hu_measure(h, p, tip, m); double worst = 0, H = hu_high(p);
        for (int k = 0; k < HU_NSEG; k++) { const double miss = h->seg[k] - m[k]; worst = fmax(worst, fabs(miss)); const BdV a = hu_joint(h, d[k][miss > 0], HU_SEG[k].a), b = k == HU_HAND ? d[k][miss > 0][tip] : hu_joint(h, d[k][miss > 0], HU_SEG[k].b); const double gain = bv_len(bv_sub(b, a)) / H; if (gain > 1e-4) w[k] = bd_clamp(w[k] + miss / gain, -1.6, 1.6); }
        if (worst < 2e-4) break;
    }
    HU_MOVE(w); memcpy(h->p, p, sizeof(BdV) * (size_t)n); bd_free(p); for (int k = 0; k < HU_NSEG; k++) for (int e = 0; e < 2; e++) bd_free(d[k][e]);
}

/* ----- cada um com o seu corpo: quanto cada parte foge da media, na folga que as pessoas de verdade tem; o que foi dito vale mais que o sorteio ----- */
enum { HU_P_LEGS, HU_P_SHOULDER, HU_P_HIP, HU_P_NECKL, HU_P_NECKW, HU_P_HANDS, HU_P_HEAD, HU_NPART };
static const struct { const char *key, *more, *less, *t[3][2]; double amp; } HU_PART[HU_NPART] = {      /* t: alvos que diminuem e aumentam; amp: peso do alvo por desvio */
    {"legs", "long", "short", {{0}}, 0}, {"shoulders", "wide", "narrow", {{"torso/measure-shoulder-dist-decr", "torso/measure-shoulder-dist-incr"}}, .36}, {"hips", "wide", "narrow", {{"hip/hip-scale-horiz-decr", "hip/hip-scale-horiz-incr"}}, .24},
    {"neck", "long", "short", {{"neck/measure-neck-height-decr", "neck/measure-neck-height-incr"}}, .26}, {"neck", "thick", "thin", {{"neck/measure-neck-circ-decr", "neck/measure-neck-circ-incr"}}, .34}, {"hands", "big", "small", {{0}}, 0},
    {"head", "big", "small", {{"head/head-scale-horiz-decr", "head/head-scale-horiz-incr"}, {"head/head-scale-vert-decr", "head/head-scale-vert-incr"}, {"head/head-scale-depth-decr", "head/head-scale-depth-incr"}}, .22} };
static void hu_frame(HuMan *h) {
    const double grown = h->age < 14 ? .6 : 1; uint32_t *r = &h->form;
    for (int k = 0; k < HU_NPART; k++) { double z = .85 * hu_norm(r); if (hw_is(h->q, HU_PART[k].key, HU_PART[k].more)) z = 1.65 + .15 * z; else if (hw_is(h->q, HU_PART[k].key, HU_PART[k].less)) z = -1.65 + .15 * z; h->part[k] = z; for (int i = 0; i < 3 && HU_PART[k].t[i][0]; i++) hu_add(h, HU_PART[k].t[i][z > 0], fabs(z) * HU_PART[k].amp * grown); }
    static const HuBias FREE[][2] = {{{"torso/torso-scale-depth-decr", .22}, {"torso/torso-scale-depth-incr", .22}}, {{"torso/measure-waist-circ-decr", .30}, {"torso/measure-waist-circ-incr", .30}}, {{"torso/torso-vshape-decr", .22}, {"torso/torso-vshape-incr", .22}}, {{"buttocks/buttocks-volume-decr", .25}, {"buttocks/buttocks-volume-incr", .25}}, {{"feet/@-foot-scale-decr", .09}, {"feet/@-foot-scale-incr", .09}}};      /* o que ninguem pede por nome, mas tambem muda de uma pessoa para outra */
    for (size_t i = 0; i < sizeof FREE / sizeof *FREE; i++) { const double z = hu_norm(r); hu_add(h, FREE[i][z > 0].t, fabs(z) * FREE[i][z > 0].w * grown); }
    /* desvio de cada segmento: a perna inteira acompanha h->part, e cada osso ainda foge um pouco da proporcao */
    const double arm = .7 * hu_norm(r) + .4 * h->part[HU_P_LEGS], z[HU_NSEG] = {arm + .4 * hu_norm(r), arm + .4 * hu_norm(r), h->part[HU_P_HANDS], h->part[HU_P_LEGS] + .35 * hu_norm(r), h->part[HU_P_LEGS] + .35 * hu_norm(r)}; for (int k = 0; k < HU_NSEG; k++) h->seg[k] = hu_ref(k, h->age, h->woman) + bd_clamp(z[k], -2.1, 2.1) * HU_SEG[k].tol / 2.33;
    h->seg[HU_HAND] *= h->k[HW_P_HANDS]; if (h->brute) { h->seg[HU_UARM] *= 1.04; h->seg[HU_FARM] *= 1.06; h->seg[HU_THIGH] *= .95; h->seg[HU_SHIN] *= .95; }
}
/* ----- esqueleto: 53 ossos, pelos centros dos cubos de junta; nomes e papeis de docs/body/rig.md ----- */
#define HU_NB 96      /* 53 do corpo e os do pano que balanca (wear_swing.c) */
typedef struct { char name[32], role[16]; int parent, src; BdV a, b; BdM m; } HuBone;      /* a, b: comeco e fim; src: posicao no arquivo de pesos */
static const struct { const char *from, *to, *role; } HU_BONE[] = {{"Root", "root", "root"}, {"pelvis", "pelvis", "pelvis"}, {"spine_01", "spine_1", "spine"}, {"spine_02", "spine_2", "spine"}, {"spine_03", "chest", "chest"}, {"neck_01", "neck_1", "neck"}, {"head", "head", "head"}, {"clavicle", "clavicle", "girdle"}, {"upperarm", "upper_arm", "fore_1"}, {"lowerarm", "forearm", "fore_2"}, {"hand", "hand", "fore_3"}, {"thigh", "thigh", "hind_1"}, {"calf", "shin", "hind_2"}, {"foot", "foot", "hind_3"}, {"ball", "toes", "hind_4"}};
static BdV hu_cube(const HuMan *h, const BdJ *e) {
    const char *c = bj_s(e, "cube_name", ""); BdV s = bv(0, 0, 0); for (int i = 0; i < h->ncube; i++) if (!strcmp(h->cube[i].name, c) && h->cube[i].n) { for (int k = 0; k < h->cube[i].n; k++) s = bv_add(s, h->p[h->cube[i].v[k]]); return bv_mul(s, 1.0 / h->cube[i].n); }
    const BdJ *v = bj_get(e, "vertex_indices"); int n = 0; for (int i = 0; v && i < v->nv; i++) { const int k = (int)v->v[i]->n; if (k >= 0 && k < h->base->n) { s = bv_add(s, h->p[k]); n++; } } if (!n) bd_fail(g_hb_fix, "the skeleton file names a joint that the body does not have: %s", c); return bv_mul(s, 1.0 / n);
}
/* eixos do osso: Y ao longo dele, girado de `roll`, partindo do menor giro que leva o Y (para tras, no mundo) ate ele */
static BdM hu_axes(BdV a, BdV b, double roll) { const BdV d = bv_norm(bv_sub(b, a)); const BdQ q = bq_mul(bq_axis(d, roll), bq_mul(bq_between(bv(0, 0, -1), d), bq_axis(bv(1, 0, 0), -BD_PI / 2))); return bm_trs(a, bq_norm(q), bv(1, 1, 1)); }
static int hu_rig(HuMan *h, HuBone *B) {
    const BdJ *j = hb_json("rigs/standard/rig.game_engine.json"); int n = 0; char *done = BD_NEW(char, j->nv); int *at = BD_NEW(int, j->nv);
    while (n < j->nv && n < HU_NB) {
        int hit = 0; for (int i = 0; i < j->nv && n < HU_NB; i++) {
            if (done[i]) continue; const BdJ *e = j->v[i]; const char *pa = bj_s(e, "parent", ""); int p = -1; if (*pa) { for (int k = 0; k < j->nv; k++) if (!strcmp(j->v[k]->key, pa) && done[k]) p = at[k]; if (p < 0) continue; }
            HuBone *o = B + n; char base[32]; snprintf(base, sizeof base, "%s", e->key); const size_t l = strlen(base); char side = 0; if (l > 2 && base[l - 2] == '_' && (base[l - 1] == 'l' || base[l - 1] == 'r')) { side = (char)toupper(base[l - 1]); base[l - 2] = 0; }
            o->name[0] = 0; for (size_t k = 0; k < sizeof HU_BONE / sizeof *HU_BONE; k++) if (!strcmp(base, HU_BONE[k].from)) { snprintf(o->name, 24, "%s", HU_BONE[k].to); snprintf(o->role, sizeof o->role, "%s", HU_BONE[k].role); }
            if (!o->name[0]) { char *u = strrchr(base, '_'); if (!u) bd_fail(g_hb_fix, "unknown bone %s", base); *u = 0; snprintf(o->name, 24, "%.16s_%d", base, atoi(u + 1)); snprintf(o->role, sizeof o->role, "finger"); }
            if (side) { const size_t z = strlen(o->name); o->name[z] = '_'; o->name[z + 1] = side; o->name[z + 2] = 0; }
            o->parent = p; o->a = hu_cube(h, bj_get(e, "head")); o->b = hu_cube(h, bj_get(e, "tail")); o->m = hu_axes(o->a, o->b, bj_d(e, "roll", 0)); o->src = i; at[i] = n++; done[i] = 1; hit = 1;
        }
        if (!hit) bd_fail(g_hb_fix, "the skeleton file has a loop");
    }
    return n;
}
/* pesos do corpo: 8 por vertice (BD_K), osso na ordem de B */
static void hu_weights(HuMan *h, const HuBone *B, int nb, int **oj, double **ow) {
    const int n = h->base->n; int *J = BD_NEW(int, n * BD_K); double *W = BD_NEW(double, n * BD_K); const BdJ *j = bj_get(hb_json("rigs/standard/weights.game_engine.json"), "weights"), *r = hb_json("rigs/standard/rig.game_engine.json");
    for (int b = 0; b < nb; b++) { const BdJ *l = bj_get(j, r->v[B[b].src]->key); for (int i = 0; l && i < l->nv; i++) { double p[2]; if (bj_nums(l->v[i], p, 2) < 2 || p[0] < 0 || p[0] >= n || p[1] <= 0) continue; double *w = W + (int)p[0] * BD_K; int *q = J + (int)p[0] * BD_K, k = 0; for (int e = 1; e < BD_K; e++) if (w[e] < w[k]) k = e; if (p[1] > w[k]) { w[k] = p[1]; q[k] = b; } } }
    *oj = J; *ow = W;
}
/* ----- grossura de braco e perna -----
 * O maior erro da malha base: a mulher comum sai com 24 cm de braco, abaixo do percentil 5 das mulheres (24,7), e o homem muito magro com 26,8 (percentil 5: 29,2); o pulso de todos
 * tem 12 a 14 cm, contra 15 a 17. Aqui cada volta e medida na propria pele, como a fita mede (casco convexo do corte), e a pele se afasta do osso na proporcao que falta, com os pesos do
 * esqueleto: a transicao segue a da pele, e roupa, luva e armadura vem junto porque se apoiam nela.
 * Braco (meio, relaxado): NCHS, Vital and Health Statistics 3(46), tabelas 21 a 23, 2015-2018; homem de 30 a 39 anos: 29,2 no percentil 5, 32,5 no 25, 35,2 na mediana, 38,4 no 75, 42 no 90; mulher: 25,1,
 * 28,5, 32, 36 e 40,8. O corpo comum fica um pouco abaixo da mediana, que e a de uma populacao com sobrepeso. Antebraco, cotovelo, pulso, coxa e panturrilha: proporcoes com o braco, por aproximacao */
enum { HU_G_ARM, HU_G_ELBOW, HU_G_FORE, HU_G_WRIST, HU_G_PALM, HU_G_THIGH, HU_G_CALF, HU_G_N };
/* as voltas desta pessoa, em metros */
static void hu_girths(const HuMan *h, double *o) {
    const int w = h->woman; const double a = h->age, f = h->weight - .5, m = h->muscle - .52, big = h->tall / hu_grow(a, w); double C = w ? 29.5 + (f > 0 ? 20 : 8) * f + 10 * m : 33.5 + (f > 0 ? 16 : 10) * f + 13 * m;
    static const double K[][3] = {{1, 15.6, 15.2}, {3, 16.6, 16.4}, {6, 18.6, 18.4}, {9, 21.6, 21.4}, {12, 24.6, 24.6}, {15, 28.4, 26.8}, {18, 31.6, 28.4}, {25, 33, 29}, {32, 33.5, 29.5}, {58, 33.3, 29.6}, {68, 32.6, 29.1}, {78, 31.2, 28.4}, {90, 28.6, 26.4}};      /* a volta do corpo comum em cada idade; os outros portes se afastam dela na mesma proporcao */
    int i = 1; while (i < 12 && a > K[i][0]) i++; const double t = bd_clamp((a - K[i - 1][0]) / (K[i][0] - K[i - 1][0]), 0, 1), mid = K[i - 1][1 + w] + t * (K[i][1 + w] - K[i - 1][1 + w]), base = w ? 29.5 : 33.5, d = C / base, kid = bd_clamp((17 - a) / 12, 0, 1); C = mid * (1 + (d - 1) * (1 - .3 * kid)); const double e = C / mid - 1;
    o[HU_G_ARM] = C; o[HU_G_FORE] = mid * (w ? .815 : .835) * (1 + .06 * kid) * (1 + .62 * e); o[HU_G_ELBOW] = mid * (w ? .825 : .840) * (1 + .06 * kid) * (1 + .55 * e); o[HU_G_WRIST] = mid * (w ? .520 : .512) * (1 + .17 * kid) * (1 + .32 * e); o[HU_G_PALM] = mid * (w ? .630 : .630) * (1 + .14 * kid) * (1 + .20 * e);
    o[HU_G_THIGH] = mid * (w ? 1.76 : 1.62) * (1 + .75 * e); o[HU_G_CALF] = mid * (w ? 1.21 : 1.145) * (1 + .50 * e); for (int k = 0; k < HU_G_N; k++) o[k] *= .01 * big;
    { const double a_ = h->k[HW_P_ARMS], f_ = h->k[HW_P_FOREARMS], X[HU_G_N] = {a_, .5 * (a_ + f_), f_, pow(f_, .8), pow(f_, .8), h->k[HW_P_THIGHS], h->k[HW_P_CALVES]}; for (int k = 0; k < HU_G_N; k++) o[k] *= X[k]; }
}
/* a volta da pele em volta do osso a-b, na altura t dele: casco convexo do corte. on: vertices que sao do membro */
static int hu_cmp2(const void *x, const void *y) { const double *a = x, *b = y; return a[0] < b[0] ? -1 : a[0] > b[0] ? 1 : a[1] < b[1] ? -1 : a[1] > b[1]; }
static double hu_round(const HuMan *h, const char *on, BdV a, BdV b, double t) {
    const BdV d = bv_norm(bv_sub(b, a)), o = bv_mad(a, bv_sub(b, a), t), e1 = bv_norm(bv_cross(d, fabs(d.z) < .9 ? bv(0, 0, 1) : bv(1, 0, 0))), e2 = bv_cross(d, e1); static double p[4000][2], q[4100][2]; int n = 0;
    for (int f = 0; f < h->base->nf; f++) { const int *v = h->base->f + 4 * f, k = v[3] >= 0 ? 4 : 3; int in = 1; for (int e = 0; e < k; e++) in &= v[e] < HU_SKIN && on[v[e]]; if (!in) continue;
        for (int e = 0; e < k && n < 4000; e++) { const BdV x = bv_sub(h->p[v[e]], o), y = bv_sub(h->p[v[(e + 1) % k]], o); const double u = bv_dot(x, d), z = bv_dot(y, d); if ((u < 0) == (z < 0)) continue; const BdV c = bv_mad(x, bv_sub(y, x), u / (u - z)); p[n][0] = bv_dot(c, e1); p[n][1] = bv_dot(c, e2); n++; } }
    if (n < 6) return 0; qsort(p, (size_t)n, sizeof *p, hu_cmp2); int m = 0;
    #define HU_TURN(i) (q[m - 1][0] - q[m - 2][0]) * (p[i][1] - q[m - 2][1]) - (q[m - 1][1] - q[m - 2][1]) * (p[i][0] - q[m - 2][0]) <= 0
    for (int i = 0; i < n; i++) { while (m > 1 && HU_TURN(i)) m--; memcpy(q[m++], p[i], sizeof *p); } const int lo = m + 1; for (int i = n - 2; i >= 0; i--) { while (m >= lo && HU_TURN(i)) m--; memcpy(q[m++], p[i], sizeof *p); }
    #undef HU_TURN
    double s = 0; for (int i = 1; i < m; i++) s += hypot(q[i][0] - q[i - 1][0], q[i][1] - q[i - 1][1]); return s;
}
/* escala ao longo do membro: x crescente, y; meio cosseno entre os pontos */
static double hu_along(const double (*k)[2], int n, double t) { if (t <= k[0][0]) return k[0][1]; for (int i = 1; i < n; i++) if (t < k[i][0]) { const double u = (t - k[i - 1][0]) / (k[i][0] - k[i - 1][0]); return k[i - 1][1] + (k[i][1] - k[i - 1][1]) * (.5 - .5 * cos(BD_PI * u)); } return k[n - 1][1]; }
static int hu_bone(const HuBone *B, int nb, const char *n, char side) { char t[32]; snprintf(t, sizeof t, "%s_%c", n, side); for (int i = 0; i < nb; i++) if (!strcmp(B[i].name, t)) return i; bd_fail(g_hb_fix, "the skeleton has no bone %s", t); return 0; }
/* quanto cada vertice segue o osso de cima, o de baixo e a ponta (mao ou pe) */
static void hu_share(int n, const HuBone *B, const int *J, const double *W, int b0, int b1, int b2, float *wb) {
    memset(wb, 0, sizeof(float) * 3 * (size_t)n); for (int v = 0; v < n; v++) { double all = 0; for (int e = 0; e < BD_K; e++) { const double x = W[v * BD_K + e]; int b = J[v * BD_K + e]; all += x; if (x <= 0) continue; if (b == b0) wb[3 * v] += (float)x; else if (b == b1) wb[3 * v + 1] += (float)x; else { for (int u = 0; u < 4 && b >= 0 && b != b2; u++) b = B[b].parent; if (b == b2) wb[3 * v + 2] += (float)x; } } if (all > 0) for (int e = 0; e < 3; e++) wb[3 * v + e] /= (float)all; }
}
/* as voltas do braco (ou da perna) de um lado, na escala da malha */
static void hu_tape(const HuMan *h, const HuBone *B, int nb, const int *J, const double *W, int leg, char sd, double *c) {
    const int n = h->base->n, b0 = hu_bone(B, nb, leg ? "thigh" : "upper_arm", sd), b1 = hu_bone(B, nb, leg ? "shin" : "forearm", sd), b2 = hu_bone(B, nb, leg ? "foot" : "hand", sd); const BdV A = B[b0].a, E = B[b1].a, H = B[b2].a; float *wb = BD_NEW(float, 3 * n); char *on = BD_NEW(char, n); hu_share(n, B, J, W, b0, b1, b2, wb); for (int v = 0; v < n; v++) on[v] = wb[3 * v] + wb[3 * v + 1] + wb[3 * v + 2] > .55f;
    if (leg) { c[HU_G_THIGH] = hu_round(h, on, A, E, .50); c[HU_G_CALF] = fmax(hu_round(h, on, E, H, .25), hu_round(h, on, E, H, .32)); }
    else { const BdV K = B[hu_bone(B, nb, "middle_1", sd)].a; c[HU_G_ARM] = fmax(hu_round(h, on, A, E, .50), hu_round(h, on, A, E, .60)); c[HU_G_ELBOW] = hu_round(h, on, A, E, 1); c[HU_G_FORE] = fmax(hu_round(h, on, E, H, .15), hu_round(h, on, E, H, .25)); c[HU_G_WRIST] = fmin(hu_round(h, on, E, H, .90), hu_round(h, on, E, H, .96));
        const int th = hu_bone(B, nb, "thumb_1", sd); for (int v = 0; v < n; v++) for (int e = 0; e < BD_K && on[v]; e++) if (W[v * BD_K + e] > .02) { int b = J[v * BD_K + e]; while (b >= 0 && b != th) b = B[b].parent; if (b == th) on[v] = 0; } c[HU_G_PALM] = hu_round(h, on, H, K, .90); }      /* a palma se mede sem o polegar */
    bd_free(wb); bd_free(on);
}
static void hu_girth(HuMan *h) {
    HuBone *B = BD_NEW(HuBone, HU_NB); const int nb = hu_rig(h, B), n = h->base->n; int *J; double *W; hu_weights(h, B, nb, &J, &W); double want[HU_G_N]; hu_girths(h, want); BdV *add = BD_NEW(BdV, n); float *wb = BD_NEW(float, 3 * n);
    for (int pass = 0; pass < 3; pass++) { const double size = h->tall / hu_high(h->p); memset(add, 0, sizeof(BdV) * (size_t)n);
        for (int limb = 0; limb < 2; limb++) for (int s = 0; s < 2; s++) { const char sd = "LR"[s]; const int leg = limb; const int b0 = hu_bone(B, nb, leg ? "thigh" : "upper_arm", sd), b1 = hu_bone(B, nb, leg ? "shin" : "forearm", sd), b2 = hu_bone(B, nb, leg ? "foot" : "hand", sd), b3 = leg ? b2 : hu_bone(B, nb, "middle_1", sd);
            const BdV A = B[b0].a, E = B[b1].a, H = B[b2].a, K = B[b3].a; double c[HU_G_N], g[HU_G_N]; hu_share(n, B, J, W, b0, b1, b2, wb); hu_tape(h, B, nb, J, W, leg, sd, c);
            for (int k = leg ? HU_G_THIGH : 0; k < (leg ? HU_G_N : HU_G_THIGH); k++) { if (leg && !pass && !s) want[k] = fmax(want[k], c[k] * size * fmin(1, h->k[k == HU_G_THIGH ? HW_P_THIGHS : HW_P_CALVES])); /* perna so engrossa, salvo pedido */ g[k] = c[k] > 0 ? bd_clamp(want[k] / (c[k] * size), h->custom ? .5 : .75, h->custom ? 2.6 : 1.6) : 1; }
            const double sh = 1 + (g[HU_G_ARM] - 1) * .85, UP[][2] = {{-.25, 1}, {.10, sh}, {.35, g[HU_G_ARM]}, {.68, g[HU_G_ARM]}, {1, g[HU_G_ELBOW]}, {1.1, g[HU_G_ELBOW]}}, FO[][2] = {{-.10, g[HU_G_ELBOW]}, {.26, g[HU_G_FORE]}, {.36, g[HU_G_FORE]}, {.90, g[HU_G_WRIST]}, {1, g[HU_G_WRIST]}}, HA[][2] = {{0, g[HU_G_WRIST]}, {.45, g[HU_G_PALM]}, {1.1, g[HU_G_PALM]}, {1.6, 1}}, TH[][2] = {{.02, 1}, {.32, g[HU_G_THIGH]}, {.62, g[HU_G_THIGH]}, {.95, 1}}, CA[][2] = {{.06, 1}, {.24, g[HU_G_CALF]}, {.42, g[HU_G_CALF]}, {.85, 1}};
            #define HU_OUT(P, Q, KEY, w_) do { const BdV d_ = bv_sub(Q, P), r_ = bv_sub(h->p[v], P); const double L2 = bv_dot(d_, d_), t_ = bv_dot(r_, d_) / L2; const double f_ = (w_) * (hu_along(KEY, (int)(sizeof KEY / sizeof *KEY), t_) - 1); add[v] = bv_mad(add[v], bv_sub(r_, bv_mul(d_, t_)), f_); } while (0)
            for (int v = 0; v < n; v++) { const float *w = wb + 3 * v; if (leg) { if (w[0] > 0) HU_OUT(A, E, TH, w[0]); if (w[1] > 0) HU_OUT(E, H, CA, w[1]); } else { if (w[0] > 0) HU_OUT(A, E, UP, w[0]); if (w[1] > 0) HU_OUT(E, H, FO, w[1]); if (w[2] > 0) HU_OUT(H, K, HA, w[2]); } }
            #undef HU_OUT
        }
        for (int v = 0; v < n; v++) h->p[v] = bv_add(h->p[v], add[v]); }
    bd_free(add); bd_free(wb); bd_free(J); bd_free(W); bd_free(B);
}
/* proporcoes que nenhum alvo alcanca: deforma o espaco inteiro (pele, juntas e guias juntas, entao esqueleto e roupa acompanham). Por altura (0 no chao, 1 no topo):
 * largura e fundura do tronco, trapezio que sobe do ombro ao pescoco, cabeca menor. A furia fica na propria forma, e nao so numa chave de rosto */
static void hu_mass(HuMan *h) {
    if (!h->custom) return; const int n = h->base->n; double lo = 9, hi = -9; for (int i = 0; i < HU_SKIN; i++) { lo = fmin(lo, h->p[i].y); hi = fmax(hi, h->p[i].y); } const double H = hi - lo;
    const double sh = h->k[HW_P_SHOULDERS], ch = h->k[HW_P_CHEST], wa = h->k[HW_P_WAIST], hp = h->k[HW_P_HIPS];
    const double X[][2] = {{0, 1}, {.30, 1}, {.50, hp}, {.60, wa}, {.72, ch}, {.82, sh}, {.87, .5 + .5 * sh}, {.90, 1}}, Z[][2] = {{0, 1}, {.30, 1}, {.50, hp}, {.62, wa}, {.74, ch}, {.82, ch}, {.87, .5 + .5 * ch}, {.90, 1}};
    const double trap = bd_clamp((h->k[HW_P_NECK] - 1) * 2, 0, 1.4);
    for (int i = 0; i < n; i++) { BdV *p = h->p + i; const double t = (p->y - lo) / H, ax = fabs(p->x) / H; p->x *= hu_along(X, 8, t); p->z *= hu_along(Z, 8, t);
        const double ty = bd_clamp(1 - fabs(t - .835) / .05, 0, 1), tx = bd_clamp(1 - fabs(ax - .075) / .07, 0, 1); p->y += .040 * trap * H * ty * tx * bd_clamp((.02 * H - p->z) / (.05 * H) + .5, 0, 1); }
    const double chin = lo + .875 * H; BdV c = bv(0, 0, 0); int m = 0; for (int i = 0; i < HU_SKIN; i++) if (h->p[i].y > chin) { c = bv_add(c, h->p[i]); m++; } if (m) c = bv_mul(c, 1. / m);
    for (int i = 0; i < n; i++) { const double k = bd_clamp((h->p[i].y - (chin - .025 * H)) / (.04 * H), 0, 1); if (k > 0) h->p[i] = bv_add(h->p[i], bv_mul(bv_sub(bv(c.x, chin, c.z), h->p[i]), (1 - h->k[HW_P_HEAD]) * k)); }
    static const struct { const char *t; double w; } FURY[] = {{"eyebrows-left-down", .8}, {"eyebrows-right-down", .8}, {"nose-left-elevation", 1}, {"nose-right-elevation", 1}, {"mouth-open", .35}, {"mouth-upward-retraction", .7}, {"mouth-depression", .5}};
    if (hw_is(h->q, "expression", "angry")) for (size_t i = 0; i < sizeof FURY / sizeof *FURY; i++) for (int r = 0; r < 3; r++) if (h->race[r] > .05) { static const char *const R[3] = {"african", "asian", "caucasian"}; char t[200]; snprintf(t, sizeof t, "expression/units/%s/%s", R[r], FURY[i].t); hb_target(h->p, n, t, FURY[i].w * h->race[r]); }
}
/* a forma inteira de uma pessoa: h zerado, pedido ja preenchido */
static void hu_make(HuMan *h, const HwAsk *q, uint32_t seed) {
    h->q = q; h->rng = seed * 2654435761u + 17; h->form = seed * 3266489917u + 41; h->wear = seed * 2246822519u + 29; for (int i = 0; i < 8; i++) { hw_rnd(&h->rng); hw_rnd(&h->wear); hw_rnd(&h->form); }
    hu_who(h); hu_body(h); hu_frame(h); hu_face(h); { const double f = h->k[HW_P_FEET] - 1; if (fabs(f) > 1e-3) hu_add(h, f > 0 ? "feet/@-foot-scale-incr" : "feet/@-foot-scale-decr", fabs(f) * 4); } hu_brute(h); hu_limbs(h); hu_girth(h); hu_mass(h);
}

/* os quatro pesos maiores de uma mistura, somando 1 */
static void hu_four(double *acc, int nb, int *j, double *w) {
    double s = 0; for (int k = 0; k < 4; k++) { int b = 0; for (int i = 1; i < nb; i++) if (acc[i] > acc[b]) b = i; j[k] = acc[b] > 0 ? b : 0; w[k] = acc[b] > 0 ? acc[b] : 0; s += w[k]; acc[b] = 0; } if (s <= 0) { w[0] = s = 1; } for (int k = 0; k < 4; k++) w[k] /= s;
}
