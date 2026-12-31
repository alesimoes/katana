/* ---------- studio/vehicle/order.c: o pedido como a pessoa fala vira o JSON do gerador, e o carro pronto vira recurso de FiveM ----------
 * "crie um carro preto com chamas laranja e rodas pretas e gere no FiveM": as palavras completam so o que o JSON nao diz. Em portugues a cor vem
 * depois do nome ("rodas pretas"); em ingles, antes ("black wheels"): a lingua do pedido decide a quem cada cor pertence. */
#include "body/human_words.c"
#include "body/hold_words.c"
enum { WK_NONE, WK_BODY, WK_NOBODY, WK_THING, WK_DECAL, WK_FINISH, WK_NEG, WK_FIVEM, WK_IN, WK_WITH, WK_DARK, WK_LIGHT, WK_DOORS, WK_NUM, WK_NAME, WK_TINT, WK_FILL };
enum { WT_PAINT, WT_DECAL, WT_WHEEL, WT_CALIPER, WT_SEAT, WT_TRIM, WT_GLASS, WT_OTHER, WT_N };
typedef struct { const char *words; int kind, val; } VqWord;      /* "|" separa; "*" = qualquer fim. en: ingles; o resto e portugues ou serve nas duas */
static const VqWord VQ_EN[] = {
    {"sedan|saloon", WK_BODY, 20 + VB_SEDAN}, {"hatch|hatchback", WK_BODY, 20 + VB_HATCH}, {"pickup|truck|ute", WK_BODY, 20 + VB_PICKUP}, {"wedge|angular|cybertruck", WK_BODY, 30 + VB_WEDGE}, {"sport|sports|sporty|coupe|supercar", WK_BODY, 10 + VB_SPORT}, {"compact", WK_BODY, 10 + VB_HATCH},
    {"suv|van|minivan|bus|motorcycle|motorbike|moto|bike|convertible|cabriolet|limousine|limo|jeep|boat|plane|helicopter", WK_NOBODY, 0},
    {"car|vehicle|body|paint|bodywork|automobile", WK_THING, WT_PAINT}, {"wheel|wheels|rim|rims", WK_THING, WT_WHEEL}, {"caliper|calipers|brake|brakes", WK_THING, WT_CALIPER}, {"interior|seat|seats|cabin|upholstery|leather", WK_THING, WT_SEAT}, {"trim|bumper|bumpers", WK_THING, WT_TRIM}, {"glass|window|windows|windshield", WK_THING, WT_GLASS},
    {"roof|headlight|headlights|taillights|lights|neon|mirrors|tire|tires|spoiler|hood", WK_THING, WT_OTHER}, {"flame|flames|flaming|fire", WK_DECAL, VD_FLAMES}, {"stripe|stripes|striped", WK_DECAL, VD_STRIPES}, {"tone|colors|colours", WK_DECAL, VD_TWOTONE},
    {"metallic", WK_FINISH, 0}, {"gloss|glossy|shiny", WK_FINISH, 1}, {"pearl|pearlescent", WK_FINISH, 2}, {"satin", WK_FINISH, 3}, {"matte|matt|flat", WK_FINISH, 4},
    {"no|without|not", WK_NEG, 0}, {"in|painted|colored", WK_IN, 0}, {"with", WK_WITH, 0}, {"dark", WK_DARK, 0}, {"light", WK_LIGHT, 0}, {"door|doors", WK_DOORS, 0}, {"two", WK_NUM, 2}, {"four", WK_NUM, 4}, {"named|called", WK_NAME, 0}, {"tinted", WK_TINT, 0},
    {"a|an|the|and|of|for|on|make|create|generate|build|give|me|my|please|it|to|into|server|resource|want|i|nice|cool", WK_FILL, 0},
};
static const VqWord VQ_PT[] = {
    {"seda|sedans", WK_BODY, 20 + VB_SEDAN}, {"hatches|hatchs", WK_BODY, 20 + VB_HATCH}, {"picape|picapes|picapi|caminhonete|camionete|caminhoneta", WK_BODY, 20 + VB_PICKUP}, {"cunha|facetad*|futurista", WK_BODY, 30 + VB_WEDGE}, {"esportiv*|cupe|supercarro|esporte|corrida", WK_BODY, 10 + VB_SPORT}, {"compact*|popular|carrinho", WK_BODY, 10 + VB_HATCH},
    {"motocicleta|onibus|caminhao|conversivel|limusine|kombi|jipe|perua|barco|aviao|helicoptero|furgao", WK_NOBODY, 0},
    {"carro|carros|automovel|veiculo|cor|cores|pintura|lataria|carroceria", WK_THING, WT_PAINT}, {"roda|rodas|aro|aros|calota*", WK_THING, WT_WHEEL}, {"pinca|pincas|freio|freios", WK_THING, WT_CALIPER}, {"banco|bancos|cabine|estofad*|couro|assento*", WK_THING, WT_SEAT}, {"para|friso*|acabamento*", WK_FILL, 0}, {"vidro|vidros|janela|janelas", WK_THING, WT_GLASS},
    {"teto|farol|farois|lanterna*|luzes|retrovisor*|pneu|pneus|aerofolio|capo", WK_THING, WT_OTHER}, {"chama|chamas|fogo|labareda*|flamejante*", WK_DECAL, VD_FLAMES}, {"faixa|faixas|listra|listras|listrad*", WK_DECAL, VD_STRIPES}, {"bicolor|tons", WK_DECAL, VD_TWOTONE},
    {"metalic*|metalizad*", WK_FINISH, 0}, {"brilhante*|brilhos*|polid*", WK_FINISH, 1}, {"perolad*|perolizad*", WK_FINISH, 2}, {"acetinad*", WK_FINISH, 3}, {"fosc*", WK_FINISH, 4},
    {"sem|nao|nem", WK_NEG, 0}, {"em|na|no|pintad*", WK_IN, 0}, {"com", WK_WITH, 0}, {"escur*|marinho", WK_DARK, 0}, {"clar*|bebe|celeste", WK_LIGHT, 0}, {"porta|portas", WK_DOORS, 0}, {"duas|dois", WK_NUM, 2}, {"quatro", WK_NUM, 4}, {"chamad*|nome", WK_NAME, 0}, {"fume|insulfilm|pelicula", WK_TINT, 0},
    {"um|uma|o|a|os|as|e|de|do|da|dos|das|por|pro|pra|crie|cria|criar|faca|faz|fazer|gere|gera|gerar|monte|quero|meu|minha|nas|nos|desenho|desenhos|pintada|lado|lados|laterais|servidor|recurso|bem|bonit*|favor|mim|tipo|estilo", WK_FILL, 0},
};
static const struct { const char *spec, *en, *pt; } VQ_COL[] = {
    {"black", "black", "pret*|negr*"}, {"white", "white", "branc*"}, {"silver", "silver", "prata|pratead*"}, {"gray", "gray|grey", "cinza*|cinzent*"}, {"graphite", "graphite", "grafite|chumbo"}, {"red", "red", "vermelh*"}, {"dark red", "burgundy|maroon|wine", "vinho|bordo|bordeaux"}, {"orange", "orange", "laranja*|alaranjad*"}, {"yellow", "yellow", "amarel*"},
    {"green", "green", "verde*"}, {"blue", "blue", "azul|azuis"}, {"dark blue", "navy", ""}, {"purple", "purple|violet", "rox*|violeta|lilas"}, {"pink", "pink|magenta", "rosa*"}, {"brown", "brown", "marrom|marrons|castanh*"}, {"beige", "beige|cream|champagne", "bege*|creme|champanhe"}, {"gold", "gold|golden", "dourad*|ouro"}, {"bronze", "bronze|copper", "cobre"}, {"#1f9aa0", "teal|cyan|turquoise", "turquesa|ciano"},
};
static int vq_in(const char *list, const char *w) {
    const size_t n = strlen(w); for (const char *p = list; *p; ) { const size_t l = strcspn(p, "|"); if (l && p[l - 1] == '*' ? n >= l - 1 && !strncmp(p, w, l - 1) : l == n && !strncmp(p, w, n)) return 1; p += l; if (*p) p++; } return 0;
}
typedef struct { char spec[16]; int on; } VqCol;
typedef struct { int body, prio, decal, finish, doors, tint, fivem, pt; VqCol c[WT_N][3]; int nc[WT_N]; char name[24], nobody[20], other[20], odd[200]; } VqSaid;      /* o que as palavras disseram; -1 = nada */
static int vq_col(const char *w, int *pt) {      /* cor na tabela, -1 se nao e */
    for (size_t i = 0; i < sizeof VQ_COL / sizeof *VQ_COL; i++) { if (vq_in(VQ_COL[i].en, w)) { *pt = 0; return (int)i; } if (vq_in(VQ_COL[i].pt, w)) { *pt = 1; return (int)i; } } return -1;
}
static const VqWord *vq_word(const char *w, int *pt) {
    for (size_t i = 0; i < sizeof VQ_EN / sizeof *VQ_EN; i++) if (vq_in(VQ_EN[i].words, w)) { *pt = 0; return &VQ_EN[i]; }
    for (size_t i = 0; i < sizeof VQ_PT / sizeof *VQ_PT; i++) if (vq_in(VQ_PT[i].words, w)) { *pt = 1; return &VQ_PT[i]; } return NULL;
}
static void vq_shade(char *spec, int dark) {      /* escuro ou claro: a cor pronta do gerador, ou a conta em sRGB */
    static const char *const D[] = {"red", "green", "blue"}; if (dark) for (int i = 0; i < 3; i++) if (!strcmp(spec, D[i])) { snprintf(spec, 16, "dark %s", D[i]); return; }
    if (dark && !strcmp(spec, "gray")) { strcpy(spec, "graphite"); return; } if (!dark && !strcmp(spec, "gray")) { strcpy(spec, "silver"); return; } float c[3]; if (!vh_color(spec, c)) return; int v[3];
    for (int i = 0; i < 3; i++) { const double s = c[i] <= .0031308 ? c[i] * 12.92 : 1.055 * pow(c[i], 1 / 2.4) - .055; v[i] = (int)(255 * (dark ? s * .5 : s + (1 - s) * .45) + .5); } snprintf(spec, 16, "#%02x%02x%02x", v[0] & 255, v[1] & 255, v[2] & 255);
}
static VqCol *vq_put(VqSaid *s, int t, const char *spec) { if (s->nc[t] >= 3) return NULL; for (int i = 0; i < s->nc[t]; i++) if (!strcmp(s->c[t][i].spec, spec)) return &s->c[t][i]; VqCol *c = &s->c[t][s->nc[t]++]; snprintf(c->spec, sizeof c->spec, "%s", spec); return c; }
static void vq_read(const char *text, VqSaid *s) {
    memset(s, 0, sizeof *s); s->body = s->decal = s->finish = s->tint = s->fivem = -1; char *f = malloc(strlen(text) * 3 + 2), *raw = malloc(strlen(text) + 1), *w[400], *sv = NULL; if (!f || !raw) abort(); int n = 0, en = 0, pt = 0, p;
    sh_fold(text, raw, "#,.;:"); { char *o = f; for (const char *q = raw; *q; q++) if (*q == '#' || isalnum((unsigned char)*q) || *q == ' ') *o++ = *q; else { *o++ = ' '; *o++ = ','; *o++ = ' '; } *o = 0; } free(raw);
    for (char *t = strtok_r(f, " ", &sv); t && n < 400; t = strtok_r(NULL, " ", &sv)) w[n++] = t;
    for (int i = 0; i < n; i++) { if (vq_col(w[i], &p) >= 0 || vq_word(w[i], &p)) { if (!vq_in("a|no|sport|sedan|hatch|pickup|interior", w[i])) { pt += p; en += !p; } } } s->pt = pt >= en && pt;
    char pend[4][16]; int np = 0, cur = WT_PAINT, neg = 0, num = 0, post = s->pt, shade = 0, fin = -1, after = 0; VqCol *last = NULL;
#define FLUSH(t) { for (int k_ = 0; k_ < np; k_++) last = vq_put(s, t, pend[k_]); np = 0; if (fin >= 0 && (t) == WT_PAINT) s->finish = fin; fin = -1; }
    for (int i = 0; i < n; i++) {
        const char *t = w[i]; float rgb[3]; if (!strcmp(t, ",")) { FLUSH(cur) post = s->pt; neg = after = 0; continue; }
        if (!strcmp(t, "fivem") || !strcmp(t, "gta") || (!strcmp(t, "five") && i + 1 < n && !strcmp(w[i + 1], "m"))) { s->fivem = !neg; neg = 0; continue; }
        if (!strcmp(t, "pick") && i + 1 < n && !strcmp(w[i + 1], "up")) { t = "pickup"; i++; } if (isdigit((unsigned char)*t) && !t[1]) { num = *t - '0'; continue; }
        const int c = *t == '#' && vh_color(t, rgb) ? 1000 : vq_col(t, &p);
        if (c >= 0) {
            char spec[16]; snprintf(spec, sizeof spec, "%s", c == 1000 ? t : VQ_COL[c].spec); if (!strcmp(t, "navy") && i + 1 < n && !strcmp(w[i + 1], "blue")) i++; if (shade) { vq_shade(spec, shade > 0); shade = 0; } after = 0;
            if (post || c == 1000) last = vq_put(s, cur, spec); else if (np < 4) strcpy(pend[np++], spec); continue;
        }
        const VqWord *v = vq_word(t, &p); if (!strcmp(t, "no") && s->pt) v = NULL;      /* "no FiveM" em portugues nao e negacao */
        if (!v) { if (strlen(t) > 3 && (after || !hw_says(t, HW_FILL "|crie|gere|quero|carro*|usar|dirigir|rapido|esportivo*|fast|drive"))) { const size_t l = strlen(s->odd); if (l < 150) snprintf(s->odd + l, sizeof s->odd - l, "%s%.40s", l ? ", " : "", t); after = 0; } continue; }
        if (v->kind != WK_FILL && v->kind != WK_WITH && v->kind != WK_FINISH) after = 0;
        switch (v->kind) {
        case WK_BODY: if (!neg && v->val / 10 > s->prio) { s->prio = v->val / 10; s->body = v->val % 10; } neg = 0; FLUSH(WT_PAINT) cur = WT_PAINT; break;
        case WK_NOBODY: if (!neg && !s->nobody[0]) snprintf(s->nobody, sizeof s->nobody, "%s", t); neg = 0; FLUSH(WT_PAINT) cur = WT_PAINT; break;
        case WK_THING: if (!strcmp(t, "cores") && num == 2) { s->decal = VD_TWOTONE; num = 0; } if (neg) { np = 0; cur = WT_OTHER; neg = 0; break; } FLUSH(v->val) cur = v->val; if (cur == WT_OTHER) { snprintf(s->other, sizeof s->other, "%.19s", t); if (vq_in("aerofolio|spoiler|neon", t)) { const size_t l = strlen(s->odd); if (l < 150) snprintf(s->odd + l, sizeof s->odd - l, "%s%.40s", l ? ", " : "", t); } } if (cur == WT_GLASS && shade > 0) s->tint = 1; shade = 0; post = s->pt; break;
        case WK_DECAL: if (v->val == VD_TWOTONE && num != 2 && strcmp(t, "bicolor")) break; num = 0; if (neg) { if (s->decal < 0) s->decal = VD_NONE; np = 0; neg = 0; break; } if (v->val == VD_TWOTONE) { s->decal = s->decal > 0 ? s->decal : VD_TWOTONE; break; } s->decal = v->val; FLUSH(WT_DECAL) cur = WT_DECAL; post = s->pt; break;
        case WK_FINISH: if (s->pt) { if (cur == WT_PAINT) s->finish = v->val; } else fin = v->val; break;
        case WK_NEG: neg = 1; break; case WK_IN: FLUSH(cur) post = 1; break; case WK_WITH: FLUSH(cur) post = s->pt; after = 1; break;
        case WK_DARK: if (s->pt) { if (cur == WT_GLASS) s->tint = 1; else if (last) { vq_shade(last->spec, 1); last = NULL; } } else shade = 1; break;
        case WK_LIGHT: if (s->pt) { if (last && cur != WT_GLASS) { vq_shade(last->spec, 0); last = NULL; } } else shade = -1; break;
        case WK_DOORS: if (num == 2 || num == 4) s->doors = num; num = 0; break; case WK_NUM: num = v->val; break; case WK_TINT: s->tint = !neg; neg = 0; break;
        case WK_NAME: { int k = i + 1; while (k < n && vq_in("de|e|is|as|,", w[k])) k++; int q; const VqWord *x = k < n ? vq_word(w[k], &q) : NULL; if (k < n && !(x && (x->kind == WK_FILL || x->kind == WK_THING))) { snprintf(s->name, sizeof s->name, "%.20s", w[k]); i = k; } break; }
        default: break;
        }
    }
    FLUSH(cur) if (s->nc[WT_OTHER] && s->other[0]) { const size_t l = strlen(s->odd); snprintf(s->odd + l, sizeof s->odd - l, "%scolor of %s", l ? ", " : "", s->other); }      /* o gerador nao tem cor propria para essa parte */
#undef FLUSH
    free(f);
}
static StJ *vq_cols(const VqSaid *s, int t, int from) { StJ *a = sj_new(SJ_ARR); for (int i = from; i < s->nc[t]; i++) sj_push(a, sj_str(s->c[t][i].spec)); return a; }
/* um valor do JSON escrito em portugues, ou uma cor com palavra a mais, vira o que o gerador le */
static void vq_value(StJ *j, const char *k, int what) {
    static const char *const FN[] = {"metallic", "gloss", "pearl", "satin", "matte"}; const char *t = sj_s(j, k, NULL); if (!t) return; if (!t[0]) { sj_del(j, k); return; } VqSaid s; vq_read(t, &s); const char *o = NULL; float c[3];
    if (what == 0 && s.body >= 0) o = VB_NAME[s.body]; else if (what == 1 && s.decal >= 0) o = VD_NAME[s.decal]; else if (what == 2 && s.finish >= 0) o = FN[s.finish]; else if (what == 2 && !s.pt) return; else if (what == 3 && !vh_color(t, c)) for (int i = 0; i < WT_N; i++) if (s.nc[i]) { o = s.c[i][0].spec; break; }
    char b[24]; if (!o) return; snprintf(b, sizeof b, "%s", o); if (what == 3 && s.finish >= 0 && !sj_get(j, "finish") && !strcmp(k, "color")) sj_set(j, "finish", sj_str(FN[s.finish])); sj_set(j, k, sj_str(b));
}
/* j: os argumentos como vieram; volta com as chaves do gerador. fivem: o que foi pedido. 0: erro escrito */
static int vh_words(StJ *j, int *fivem, char *odd, size_t cap) {
    static const char *const C[] = {"color", "color2", "wheel_color", "caliper_color", "interior_color", "trim_color"}; static const int T[] = {WT_PAINT, -1, WT_WHEEL, WT_CALIPER, WT_SEAT, WT_TRIM}; static const char *const FN[] = {"metallic", "gloss", "pearl", "satin", "matte"};
    StB b = {0}; static const char *const R[] = {"request", "description"}; sb_add(&b, "", 0); for (int i = 0; i < 2; i++) { sb_f(&b, "%s , ", sj_s(j, R[i], "")); sj_del(j, R[i]); } VqSaid s; vq_read(b.p, &s); free(b.p); odd[0] = 0;
    vq_value(j, "body", 0); vq_value(j, "decal", 1); vq_value(j, "finish", 2); for (int i = 0; i < 6; i++) vq_value(j, C[i], 3);
    { StJ *d = sj_get(j, "decal_colors"); if (d && d->t == SJ_STR) { VqSaid x; vq_read(d->s, &x); for (int i = 0; i < WT_N; i++) if (x.nc[i]) { sj_set(j, "decal_colors", vq_cols(&x, i, 0)); break; } if (sj_get(j, "decal_colors")->t == SJ_STR) { StJ *a = sj_new(SJ_ARR); if (d->s[0]) sj_push(a, sj_str(d->s)); if (a->kid) sj_set(j, "decal_colors", a); else { sj_free(a); sj_del(j, "decal_colors"); } } }
      else if (d && d->t == SJ_ARR) { StJ *a = sj_new(SJ_ARR); for (const StJ *c = d->kid; c; c = c->next) { StJ *o = sj_new(SJ_OBJ); if (c->t == SJ_STR) { sj_set(o, "c", sj_str(c->s)); vq_value(o, "c", 3); } const char *v = sj_s(o, "c", NULL); if (v) sj_push(a, sj_str(v)); sj_free(o); } if (a->kid) sj_set(j, "decal_colors", a); else { sj_free(a); sj_del(j, "decal_colors"); } } }
    if (s.nobody[0] && s.body < 0 && !sj_get(j, "body")) { fprintf(stderr, "error: \"%s\" is not a body this makes\nnext: tell the user, or choose the closest with \"body\": sedan, hatch, sport, pickup or wedge (the angular pickup)\n", s.nobody); return 0; }
    if (s.body >= 0 && !sj_get(j, "body")) sj_set(j, "body", sj_str(VB_NAME[s.body])); if (s.finish >= 0 && !sj_get(j, "finish")) sj_set(j, "finish", sj_str(FN[s.finish]));
    for (int i = 0; i < 6; i++) if (T[i] >= 0 && s.nc[T[i]] && !sj_get(j, C[i])) sj_set(j, C[i], sj_str(s.c[T[i]][0].spec));
    int d = s.decal; if (d < 0 && s.nc[WT_PAINT] > 1) d = VD_TWOTONE; if (d >= 0 && !sj_get(j, "decal")) sj_set(j, "decal", sj_str(VD_NAME[d])); if (d == VD_TWOTONE && s.nc[WT_PAINT] > 1 && !sj_get(j, "color2")) sj_set(j, "color2", sj_str(s.c[WT_PAINT][1].spec)); if (s.nc[WT_DECAL] && !sj_get(j, "decal_colors")) sj_set(j, "decal_colors", vq_cols(&s, WT_DECAL, 0));
    if (s.tint > 0 && !sj_get(j, "tint")) sj_set(j, "tint", sj_num(.85)); const char *bd = sj_s(j, "body", "sedan"); if (s.doors && !sj_get(j, "doors") && strcmp(bd, "sport") && strcmp(bd, "wedge")) sj_set(j, "doors", sj_num(s.doors));
    if (s.name[0] && !sj_get(j, "name")) sj_set(j, "name", sj_str(s.name)); { const StJ *v = sj_get(j, "fivem"); *fivem = v ? sh_true(v) : s.fivem > 0; sj_del(j, "fivem"); } snprintf(odd, cap, "%s", s.odd); return 1;
}
/* carroceria, cor e desenho em ate 20 letras */
static void vh_named(const StJ *j, char *o, size_t cap) {
    static const char *const N[] = {"black", "white", "silver", "gray", "graphite", "red", "orange", "yellow", "green", "blue", "purple", "pink", "brown", "beige", "gold", "bronze"}; const char *c = sj_s(j, "color", NULL), *d = sj_s(j, "decal", "none"), *b = sj_s(j, "body", "sedan"); char k[24] = ""; float a[3], e[3];
    if (c && *c != '#') snprintf(k, sizeof k, "%s%.12s", !strncmp(c, "dark ", 5) ? "dark" : "", !strncmp(c, "dark ", 5) ? c + 5 : c); else if (c && vh_color(c, a)) { double best = 9; for (int i = 0; i < 16; i++) { vh_color(N[i], e); double q = 0; for (int m = 0; m < 3; m++) { const double x = pow(a[m], 1 / 2.2) - pow(e[m], 1 / 2.2); q += x * x; } if (q < best) { best = q; snprintf(k, sizeof k, "%s", N[i]); } } }
    snprintf(o, cap, "%s%s%s", b, k[0] ? " " : "", k[0] ? k : d[0] == 'n' ? " stock" : ""); if (strcmp(d, "none")) { const size_t l = strlen(o); snprintf(o + l, cap - l, " %s", !strcmp(d, "two_tone") ? "duo" : strlen(o) + 1 + strlen(d) > 20 && !strcmp(d, "flames") ? "fire" : d); }
}
static void vh_order_help(FILE *f) {
    fputs("katana studio vehicle \"<words>\" [--fivem] [-o folder]     the request as you say it, in English or Portuguese:\n  katana studio vehicle \"picape preta com chamas laranja e rodas pretas\" --fivem\n"
          "  --fivem: the finished FiveM resource, checked, and installed when the server folder is configured\n  --plan: only shows what was understood\nor every detail:\n", f); fputs(VH_HELP, f); fputs("  request, fivem, label and out are also keys of the JSON\n", f);
}
static int vh_order(int argc, char **argv) {
    const char *dir = NULL, *txt = NULL; int fm = 0, plan = 0; if (argc < 1 || !strcmp(argv[0], "help") || !strcmp(argv[0], "--help")) { vh_order_help(argc ? stdout : stderr); return argc ? 0 : 2; }
    for (int i = 0; i < argc; i++) { const char *a = argv[i]; if (!strcmp(a, "--fivem")) fm = 1; else if (!strcmp(a, "--plan")) plan = 1; else if (!strcmp(a, "-o") && i + 1 < argc) dir = argv[++i]; else if (a[0] == '-') { fprintf(stderr, "error: %s is not an option\n", a); vh_order_help(stderr); return 2; } else if (!txt && (*a == '{' || *a == '@' || strchr(a, ' '))) txt = a; else if (!dir) dir = a; else { fprintf(stderr, "error: too many arguments: %s\n", a); return 2; } }
    char *own = NULL, er[200] = "", odd[200], name[60] = "", out[1300]; size_t n = txt ? strlen(txt) : 0; int rc = 1, ask = 0; StJ *j; const double t0 = tq_now(); if (txt && *txt == '@' && !(txt = own = stu_slurp(txt + 1, &n))) { fprintf(stderr, "error: cannot read the request file\n"); return 2; }
    if (!txt || *txt == '{' || own) j = sj_parse(txt ? txt : "{}", txt ? n : 2, er, sizeof er); else { j = sj_new(SJ_OBJ); sj_set(j, "request", sj_str(txt)); }
    if (!j || j->t != SJ_OBJ) { fprintf(stderr, "error: the request is not a JSON object: %s\nnext: katana studio vehicle \"black sedan with flames\" --fivem\n", er); sj_free(j); free(own); return 1; }
    VhAskd *q = xalloc(1, sizeof *q); StB b = {0}; Ship *s = xalloc(1, sizeof *s); char *label = NULL; if (!vh_words(j, &ask, odd, sizeof odd)) goto end; fm |= ask;
    { const char *l = sj_s(j, "label", NULL); if (l && l[0]) label = sj_dup(l); sj_del(j, "label"); const char *o = sj_s(j, "out", ""); if (!dir && o[0]) { snprintf(out, sizeof out, "%s", o); dir = out; } sj_del(j, "out"); }
    if (fm && !sj_get(j, "texture")) sj_set(j, "texture", sj_num(2048));      /* o conjunto de texturas abaixo dos 16 MB de que o servidor reclama */
    const char *given = sj_s(j, "name", ""); if (given[0]) { snprintf(name, sizeof name, "%.50s", given); if (!label) label = sj_dup(given); } else if (fm || !dir) vh_named(j, name, sizeof name);
    if (!vh_request(j, q)) { fprintf(stderr, "error: %s\nnext: %s\n", q->err, q->next); goto end; }
    if (plan) { sj_write(&b, j, -1); printf("%s\nfivem: %s\n", b.p, fm ? "yes" : "no"); if (name[0]) { char sn[24]; sh_name(name, sn, 20); printf("name: %s\n", sn); } if (odd[0]) printf("not understood: %s\n", odd); rc = 0; goto end; }
    char def[80]; if (!dir) { char sn[24]; sh_name(name, sn, 20); snprintf(def, sizeof def, "vehicles/%s", sn); dir = def; }
    if (fm) { if (!sh_begin(s, "vehicle", dir, name)) goto end; sj_set(j, "name", sj_str(s->name)); } else if (name[0]) { char sn[32]; sh_name(name, sn, 28); sj_set(j, "name", sj_str(sn)); }
    if (!vh_request(j, q)) goto end; sj_write(&b, j, -1); char *av[2] = {(char *)dir, b.p};
    if (!fm) { rc = vh_main(2, av); if (odd[0]) printf("NOT DONE (tell the user): not understood: %s\n", odd); goto end; }
    {   /* com fivem a resposta e curta: a lista de arquivos do gerador so interessa se der errado */
        fflush(stdout); FILE *lg = tmpfile(); const int keep = dup(1); if (!lg || keep < 0) { fprintf(stderr, "error: no temporary file\n"); if (lg) fclose(lg); if (keep >= 0) close(keep); goto end; } dup2(fileno(lg), 1); rc = vh_main(2, av); fflush(stdout); dup2(keep, 1); close(keep);
        rewind(lg); char ln[1600]; while (fgets(ln, sizeof ln, lg)) if (rc || !strncmp(ln, "ignored", 7)) fputs(ln, stdout); fclose(lg); if (rc) goto end; rc = 1;
    }
    {
        static const char *const CL[] = {"VC_SEDAN", "VC_COMPACT", "VC_SPORT", "VC_OFF_ROAD", "VC_OFF_ROAD"}, *const AU[] = {"tailgater", "blista", "comet2", "bison", "raiden"}; const VhSpec *v = &q->s; char glb[1500], mass[24], hex[2][10]; const float *c[2] = {v->paint, v->rimc};
        for (int i = 0; i < 2; i++) { int x[3]; for (int k = 0; k < 3; k++) { const double l = c[i][k]; x[k] = (int)(255 * (l <= .0031308 ? l * 12.92 : 1.055 * pow(l, 1 / 2.4) - .055) + .5) & 255; } snprintf(hex[i], sizeof hex[i], "#%02x%02x%02x", x[0], x[1], x[2]); }
        snprintf(glb, sizeof glb, "%s/%s.glb", dir, s->name); snprintf(mass, sizeof mass, "%.0f", q->mass); const char *m[16] = {"--class", CL[v->body], "--audio", AU[v->body], "--mass", mass, "--paint", hex[0], "--rim", hex[1]}; int k = 10; if (v->rough > .6) m[k++] = "--matte"; if (v->body != VB_WEDGE) m[k++] = "--petrol"; m[k] = NULL;
        if (!label) { label = sj_dup(s->name); for (char *p = label; *p; p++) if (*p == '_') *p = ' '; else if (p == label || p[-1] == ' ') *p = (char)toupper((unsigned char)*p); } s->label = label;
        printf("made: %s, %s%s%s\n", VB_NAME[v->body], sj_s(j, "color", "the usual color of this body"), v->decal ? ", " : "", v->decal ? v->decal_name : ""); if (odd[0]) printf("NOT DONE (tell the user): not understood: %s\n", odd); if (!sh_finish(s, glb, m)) goto end;
        for (int i = 0; i < q->nv && i < 2; i++) printf("%s%s/%s_%s.png", i ? ", " : "picture: ", dir, s->name, q->view[i]); if (q->nv) printf("\n"); printf("studio vehicle: ok, %.0f s\n", tq_now() - t0); rc = 0;
    }
end:
    sj_free(j); free(own); free(q); free(s); free(b.p); free(label); return rc;
}
/* o pedido da conversa fala de fazer um carro? entao a chamada pronta vai junto dele */
static size_t vh_hint(const char *req, char *out, size_t cap) {
    out[0] = 0; if (!req || !*req || strlen(req) > 1200) return 0; char *f = malloc(strlen(req) + 1), *sv = NULL; if (!f) return 0; sh_fold(req, f, ""); int make = 0, car = 0, code = 0, pos = 0;
    for (char *w = strtok_r(f, " ", &sv); w; w = strtok_r(NULL, " ", &sv)) {
        pos++; if (vq_in("crie|cria|criar|gere|gera|gerar|faca|faz|fazer|monte|quero|modele|make|create|generate|build|model", w)) make = pos; if (make && pos - make <= 5 && vq_in("carro|picape|caminhonete|sedan|seda|hatch|car|pickup|truck|veiculo|vehicle", w)) car = 1;
        if (vq_in("classe|class|funcao|function|script|codigo|code|site|pagina|page|app|aplicativo|tabela|table|imagem|image|foto|picture|video|api|teste|tests", w)) code = 1;
    }
    free(f); if (!car || code) return 0; VqSaid s; vq_read(req, &s);
    return (size_t)snprintf(out, cap, "[katana: this katana models cars by itself. One call does the whole request: StudioVehicle(request=\"<the user's words>\"%s). It takes a few minutes and needs no other tool; then give the user its last lines.]", s.fivem > 0 ? ", fivem=true" : "");
}
