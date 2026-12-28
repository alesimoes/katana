/* ---------- studio/gen/profile.c: a qualidade que sai sem ninguem pedir (docs/studio/generate.md) ----------
 * O modelo escolhe no maximo o papel da peca na cena; os numeros moram aqui. */
typedef struct {
    const char *kind, *role; long lo, hi;      /* triangulos do nivel 0: subdivide ate passar de lo, sem passar de hi */
    int tex, relief;                            /* lado maximo das texturas e do mapa de microrrelevo (pele; as outras partes usam metade); 0 = sem relevo */
    int lods, strands;                          /* copias de distancia; fios de cabelo */
} SnProfile;
static const SnProfile SN_PROFILES[] = {
    {"person", "main", 100000, 200000, 4096, 4096, 3, 120000}, {"person", "medium", 40000, 80000, 2048, 2048, 3, 60000}, {"person", "distant", 5000, 20000, 1024, 0, 2, 12000},
    {"object", "main", 50000, 150000, 4096, 4096, 3, 0},       {"object", "medium", 15000, 50000, 2048, 2048, 3, 0},      {"object", "distant", 1000, 8000, 1024, 0, 2, 0},
    {"vehicle", "main", 100000, 300000, 4096, 0, 3, 0},        {"vehicle", "medium", 40000, 100000, 2048, 0, 3, 0},       {"vehicle", "distant", 5000, 20000, 1024, 0, 2, 0},
    {"scene", "main", 500000, 3000000, 4096, 4096, 4, 0},      {"scene", "medium", 150000, 500000, 2048, 2048, 3, 0},     {"scene", "distant", 20000, 100000, 1024, 0, 2, 0} };
static const SnProfile *sn_profile(const char *kind, const char *role) { for (size_t i = 0; i < sizeof SN_PROFILES / sizeof *SN_PROFILES; i++) if (!strcmp(SN_PROFILES[i].kind, kind) && !strcmp(SN_PROFILES[i].role, role)) return &SN_PROFILES[i]; return NULL; }
static double sn_lodtris(int l) { static const double K[5] = {.5, .2, .08, .032, .0128}; return K[l - 1]; }

/* ---- a descricao em palavras (ingles ou portugues) vira os parametros; chave escrita no pedido vale mais ---- */
typedef struct { const char *key, *val, *words; } SnWord;      /* words: termos separados por |; o primeiro da tabela que aparece vale. "gord*": comeco de palavra; "short+hair": as duas, com ate duas palavras no meio */
static const SnWord SN_WORDS[] = {
    {"sex", "female", "woman|women|girl*|female|lady|she|mulher*|menina*|moca|garota|senhora|feminin*"}, {"sex", "male", "man|men|boy*|male|guy|he|homem|homens|menino*|rapaz|garoto|senhor|masculin*"},
    {"age", "9", "child|kid|girl|boy|crianca|menino|menina"}, {"age", "15", "teen*|adolescente"}, {"age", "23", "young|jovem|garoto|garota|rapaz|moca"}, {"age", "68", "elderly|old man|old woman|idos*|velh*|senhora"}, {"age", "48", "middle-aged|middle aged|meia-idade|meia idade|mature|madur*"},
    {"build", "heavy", "heavy|fat|overweight|gord*|obes*"}, {"build", "strong", "strong|muscular|muscul*|forte"}, {"build", "athletic", "athletic|athlete|fit|atlet*"}, {"build", "slim", "slim|thin|skinny|magr*"},
    {"ancestry", "african", "black man|black woman|black skin|african|negro|negra|afro"}, {"ancestry", "asian", "asian|japanese|chinese|korean|asiatic*|japones*|chines*"}, {"ancestry", "caucasian", "caucasian|white man|white woman|european|pale|mulher branca|homem branco|pele clara"},
    {"outfit", "elegant", "elegant*|suit|formal|terno|business|executiv*|gravata"}, {"outfit", "work", "worker|work clothes|overalls|mechanic|operari*|mecanic*|macacao"}, {"outfit", "sport", "sport*|gym|runner|esport*|academia"},
    {"top", "suit", "suit|terno|tuxedo"}, {"top", "overalls", "overalls|macacao"}, {"top", "jacket", "jacket|coat|jaqueta|casaco"}, {"top", "long_sleeve", "long sleeve|long-sleeve|long-sleeved|manga longa|manga comprida|sweater|sweatshirt|sueter|moletom"}, {"top", "tee", "t-shirt|tshirt|tee|camiseta"}, {"top", "blouse", "blouse|blusa"}, {"top", "shirt", "shirt|camisa"},
    {"bottom", "jeans", "jeans|denim"}, {"bottom", "skirt", "skirt|saia"}, {"bottom", "shorts", "shorts|bermuda"}, {"bottom", "leggings", "legging*"}, {"bottom", "chinos", "trousers|pants|slacks|chinos|calca|calcas"},
    {"pattern", "pinstripe", "pinstripe*|risca de giz"}, {"pattern", "plaid", "plaid|checkered|checked|flannel|xadrez"}, {"pattern", "stripes", "striped|stripes|listrad*|listras"},
    {"expression", "laugh", "laughing|laughs|rindo|gargalhando"}, {"expression", "smile", "smil*|sorri*|happy|cheerful|feliz|alegre"}, {"expression", "angry", "angry|furious|raiva|brav*|furios*"}, {"expression", "sad", "sad|triste|crying|chorando"}, {"expression", "surprised", "surprised|shocked|surpres*|espantad*|assustad*"}, {"expression", "tired", "tired|exhausted|cansad*|exaust*"}, {"expression", "serious", "serious|stern|serio|seria"},
    {"hair", "none", "bald|careca|no hair|sem cabelo"}, {"hair", "buzz", "buzz|shaved|raspado"}, {"hair", "coily", "coily|afro|crespo*|kinky"}, {"hair", "curly", "curly|curls|cachead*|cacho*"}, {"hair", "wavy", "wavy|waves|ondulad*"}, {"hair", "back", "slicked|swept back|para tras"}, {"hair", "crop", "short+hair|cabelo+curto|cropped"}, {"hair", "straight", "straight|long+hair|liso|cabelo+longo|cabelo+comprido"},
    {"hair_color", "blonde", "blond*|loir*"}, {"hair_color", "red", "red+hair|redhead|ginger|ruiv*"}, {"hair_color", "gray", "gray+hair|grey+hair|white+hair|grisalh*|cabelo+branco"}, {"hair_color", "black", "black+hair|dark+hair|cabelo+preto|cabelo+escuro"}, {"hair_color", "brown", "brown+hair|brunette|castanh*"},
    {"eyes", "blue", "blue eyes|blue-eyed|olhos azuis"}, {"eyes", "green", "green eyes|olhos verdes"},
    {"role", "distant", "background|crowd|distant|far away|figurante*|multidao|ao fundo"}, {"role", "medium", "secondary|supporting|secundari*|coadjuvante"} };
static const char *sn_word(const char *text, const char *p, const char *w, size_t n) {      /* o termo w[0..n) comeca em p, numa palavra inteira? devolve onde acaba */
    const int stem = n && w[n - 1] == '*'; if (stem) n--; if (strncasecmp(p, w, n) || (p > text && isalnum((unsigned char)p[-1])) || (!stem && isalnum((unsigned char)p[n]))) return NULL;
    p += n; while (isalnum((unsigned char)*p)) p++; return p;
}
static int sn_starts(const char *text, const char *p, const char *words) { for (const char *w = words; *w; ) { const size_t n = strcspn(w, "|"); if (sn_word(text, p, w, n)) return 1; w += n; if (*w) w++; } return 0; }      /* algum destes termos comeca em p? */
static int sn_says(const char *text, const char *words) {
    for (const char *w = words; *w; ) {
        const size_t n = strcspn(w, "|"); const char *g = memchr(w, '+', n); const size_t a = g ? (size_t)(g - w) : n;
        for (const char *p = text; *p; p++) {
            const char *e = sn_word(text, p, w, a); if (!e) continue; if (!g) return 1;
            for (int k = 0; k < 3; k++) { while (*e && *e != ' ' && *e != '-') { if (strchr(",.;", *e)) { k = 3; break; } e++; } if (k == 3 || !*e) break; e++; if (sn_word(text, e, g + 1, n - a - 1)) return 1; }
        }
        w += n; if (*w) w++;
    }
    return 0;
}
/* tira os acentos do portugues (UTF-8, bloco Latin-1) */
static void sn_plain(const char *s, char *o, size_t cap) {
    static const char T[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty"; size_t k = 0;
    for (; *s && k + 1 < cap; s++) if ((unsigned char)*s == 0xC3 && s[1]) { s++; o[k++] = T[(unsigned char)*s & 63]; } else o[k++] = *s;
    o[k] = 0;
}
/* cor da roupa: a palavra inglesa vem antes da peca ("dark red shirt"), a portuguesa depois ("camisa vermelha") */
static void sn_dye(StJ *q, const char *t) {
    static const struct { const char *key, *words; } G[] = {{"top_color", "t-shirt|tshirt|shirt|tee|camiseta|camisa|blouse|blusa|jacket|coat|jaqueta|casaco|sweater|sweatshirt|sueter|moletom|suit|terno|overalls|macacao"}, {"bottom_color", "jeans|trousers|pants|slacks|chinos|calca|calcas|skirt|saia|shorts|bermuda|legging*"}};
    static const struct { const char *c, *en, *pt; } C[] = {{"white", "white", "branc*"}, {"black", "black", "pret*"}, {"gray", "gray|grey", "cinza*"}, {"navy", "navy", "marinho"}, {"blue", "blue", "azul|azuis"}, {"red", "red", "vermelh*"}, {"burgundy", "burgundy|maroon", "vinho|bordo"}, {"green", "green", "verde*"}, {"olive", "olive|khaki", "oliva|caqui"}, {"yellow", "yellow|mustard", "amarel*|mostarda"},
        {"orange", "orange|rust", "laranja"}, {"brown", "brown", "marrom|marrons"}, {"beige", "beige|cream|tan", "bege"}, {"pink", "pink", "rosa"}, {"purple", "purple|violet", "rox*"}, {"teal", "teal", "petroleo"}};
    const char *w[600]; int n = 0; for (const char *p = t; *p && n < 600; ) { while (*p && !isalnum((unsigned char)*p) && !strchr(",.;", *p)) p++; if (!*p) break; w[n++] = p; if (strchr(",.;", *p)) p++; else while (isalnum((unsigned char)*p) || *p == '-') p++; }
#define SN_IS(i, set) sn_starts(t, w[i], set)
    for (int i = 0; i < n; i++) for (int g = 0; g < 2; g++) if (!sj_get(q, G[g].key) && SN_IS(i, G[g].words)) for (int side = 0; side < 2 && !sj_get(q, G[g].key); side++) for (int d = 1; d < 4; d++) {
        const int k = side ? i + d : i - d; if (k < 0 || k >= n || strchr(",.;", *w[k]) || SN_IS(k, "and|with|in|e|com|de")) break; int hit = 0;
        for (size_t c = 0; c < sizeof C / sizeof *C && !hit; c++) if (SN_IS(k, side ? C[c].pt : C[c].en)) { sj_set(q, G[g].key, sj_str(C[c].c)); hit = 1; } if (hit) break;
    }
#undef SN_IS
}
static void sn_read(StJ *q, const char *text) {
    char t[4000]; sn_plain(text, t, sizeof t);
    for (size_t i = 0; i < sizeof SN_WORDS / sizeof *SN_WORDS; i++) if (!sj_get(q, SN_WORDS[i].key) && sn_says(t, SN_WORDS[i].words)) sj_set(q, SN_WORDS[i].key, !strcmp(SN_WORDS[i].key, "age") ? sj_num(atof(SN_WORDS[i].val)) : sj_str(SN_WORDS[i].val));
    sn_dye(q, t);
    if (!sj_get(q, "height") && sj_d(q, "age", 30) >= 17) { const int man = !strcmp(sj_s(q, "sex", ""), "male"), up = sn_says(t, "tall|alto|alta"), dn = sn_says(t, "short man|short woman|baixo|baixa|baixinh*"); if (up || dn) sj_set(q, "height", sj_num(up ? man ? 1.9 : 1.77 : man ? 1.65 : 1.52)); }
    for (const char *p = t; *p; p++) if (isdigit((unsigned char)*p) && (p == t || (!isalnum((unsigned char)p[-1]) && p[-1] != '.' && p[-1] != ','))) {      /* "45 anos", "45-year-old", "1.80 m", "180 cm" */
        char *e; char b[16]; snprintf(b, sizeof b, "%.15s", p); for (char *c = b; *c; c++) if (*c == ',') *c = '.'; const double v = strtod(b, &e); const char *u = p + (e - b); while (*u == ' ' || *u == '-') u++;
        if ((!strncasecmp(u, "year", 4) || !strncasecmp(u, "ano", 3) || !strncasecmp(u, "yo", 2)) && v >= 1 && v <= 90) sj_set(q, "age", sj_num(v)); else if (v > .5 && v < 2.4 && *u == 'm') sj_set(q, "height", sj_num(v)); else if (v > 50 && v < 240 && !strncasecmp(u, "cm", 2)) sj_set(q, "height", sj_num(v / 100));
        p += e - b - 1;
    }
}
