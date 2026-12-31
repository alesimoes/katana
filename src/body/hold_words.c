/* ---------- body/hold_words.c: o que a pessoa leva consigo ("com o elmo debaixo do braco") e o que o pedido diz e ninguem entende (docs/studio/hold.md) ----------
 * Duas leituras do mesmo texto. hk_read tira dele cada coisa segurada, com o lugar e o lado, para que a palavra "elmo" nao vire elmo na cabeca.
 * hw_left devolve as palavras que nenhuma tabela conhece: a resposta diz quais sao, em vez de ignorar em silencio. So usa human_words.c e a libc. */
#ifndef HK_WORDS
#define HK_WORDS
typedef struct { char what[120], place[10]; char side; int two, said; } HkItem;      /* place: arm hand waist back shoulder head; side: L R ou 0; said: 1 lugar dito, 0 escolhido aqui */
#define HK_MAX 6
static const struct { const char *place, *say; } HK_PLACE[] = {
    {"arm", "debaixo do|embaixo do|em baixo do|por baixo do|sob o|debaixo de um|embaixo de um|sob um|under the|under his|under her|under one|under an|tucked under his|tucked under her|tucked under the|tucked under one|beneath his|beneath her"},      /* mais a palavra braco/arm: hk_place */
    {"hand", "com as duas maos|com ambas as maos|nas duas maos|em ambas as maos|with both hands|in both hands|with two hands|na outra mao|em uma das maos|em uma mao|numa das maos|numa mao|na mao|nas maos|a mao|in the other hand|in his other hand|in her other hand|in one hand|in his hand|in her hand|in the hand|in his hands|in her hands|in hand"},
    {"waist", "pendurad* na cintura|pendurad* no cinto|pres* na cintura|pres* no cinto|na cintura|no cinto|no quadril|hanging from his belt|hanging from her belt|on his belt|on her belt|on the belt|at his belt|at her belt|on his hip|on her hip|at his hip|at her hip|at the hip|at the waist|at his waist|at her waist|on his waist|on her waist"},
    {"back", "pendurad* nas costas|pres* nas costas|nas costas|a tiracolo|on his back|on her back|on the back|across his back|across her back|across the back"},
    {"shoulder", "no ombro|sobre o ombro|em cima do ombro|on his shoulder|on her shoulder|on the shoulder|over his shoulder|over her shoulder|over the shoulder"},
    {"head", "na cabeca|on his head|on her head|on the head"},
};
#define HK_VERB "segurando|segura|carregando|carrega|empunhando|empunha|levando|leva|portando|trazendo|holding|holds|carrying|carries|wielding|wields|gripping"
#define HK_ART "o|a|os|as|um|uma|uns|umas|seu|sua|seus|suas|the|an|his|her|its|their|some"
#define HK_JOIN "com|with|e|and|tendo|having|mais|plus"
#define HK_BODY "mao|maos|hand|hands|braco*|arm|arms|cabelo*|hair|tranca*|braid*|tatuage*|tattoo*|cicatri*|scar|scars|barba*|beard|brasao|brasoes|emblem*|logo|cruz|cross|estampa*|desenho*"      /* parte ou marca do corpo e da roupa: nao se segura */
/* so estas contam como seguradas sem que se diga onde: "guerreira com espada e escudo" */
#define HK_ARMS "espada*|sword*|escudo*|shield*|lanca|lancas|spear*|machado*|axe|axes|arco|bow|faca|facas|knife|punhal|adaga*|dagger*|katana*|facao|machete*|besta|crossbow*|cajado*|staff|taco|bastao|pistola*|pistol*|revolver*|fuzil|rifle*|espingarda*|escopeta*|shotgun*|metralhadora*|machine gun"
/* o maior termo da lista a|b|c que comeca em p; "pendurad* na cintura": * no fim de uma palavra. Devolve onde acaba */
static const char *hk_term(const char *t, const char *p, const char *list) {
    const char *best = NULL; if (p > t && isalnum((unsigned char)p[-1])) return NULL;
    for (const char *w = list; *w; ) {
        const size_t n = strcspn(w, "|"); const char *a = p, *x = w; int ok = n > 0;
        while (ok && x < w + n) { size_t m = 0; while (x + m < w + n && x[m] != ' ') m++; const char *y = hw_word(t, a, x, m); if (!y) ok = 0; else { a = y; x += m; if (x < w + n) { x++; if (*a != ' ') ok = 0; while (*a == ' ') a++; } } }
        if (ok && (!best || a > best)) best = a; w += n; if (*w) w++;
    }
    return best;
}
static const char *hk_skip(const char *p) { while (*p == ' ') p++; return p; }
static char hk_side(const char *t, const char **p) {      /* "esquerdo", "da esquerda", "direita": o lado logo depois do lugar */
    const char *a = hk_skip(*p), *e = hk_term(t, a, "do lado|da|de|dele|dela"); if (e) a = hk_skip(e); if ((e = hk_term(t, a, "esquerd*|left"))) { *p = e; return 'L'; } if ((e = hk_term(t, a, "direit*|right"))) { *p = e; return 'R'; } return 0;
}
/* um lugar do corpo comeca em p? */
static const char *hk_place(const char *t, const char *p, HkItem *o) {
    static const struct { const char *a, *b, *place; } EN[] = {{"under his|under her|under the|tucked under his|tucked under her|tucked under the|beneath his|beneath her", "arm", "arm"}, {"in his|in her|in the|on his|on her", "hand", "hand"}, {"on his|on her|on the|over his|over her", "shoulder", "shoulder"}, {"at his|at her|on his|on her|at the", "hip", "waist"}};      /* o lado vem no meio: "under his left arm" */
    for (int i = 0; i < 4; i++) { const char *e = hk_term(t, p, EN[i].a); if (!e) continue; const char *s = hk_skip(e), *z = hk_term(t, s, "left|right"); if (!z) continue; const char side = *s == 'l' ? 'L' : 'R'; if (!(z = hk_term(t, hk_skip(z), EN[i].b))) continue; snprintf(o->place, sizeof o->place, "%s", EN[i].place); o->side = side; return z; }
    for (size_t i = 0; i < sizeof HK_PLACE / sizeof *HK_PLACE; i++) {
        const char *e = hk_term(t, p, HK_PLACE[i].say); if (!e) continue; if (!i && !(e = hk_term(t, hk_skip(e), "braco|bracos|arm|arms|axila"))) continue;
        snprintf(o->place, sizeof o->place, "%s", HK_PLACE[i].place); o->two = i == 1 && hk_term(t, p, "com as duas maos|com ambas as maos|nas duas maos|em ambas as maos|with both hands|in both hands|with two hands") != NULL; o->side = hk_term(t, p, "na outra mao|in the other hand|in his other hand|in her other hand") ? 'O' : hk_side(t, &e); return e;
    }
    return NULL;
}
static int hk_sep(char c) { return c == ',' || c == ';' || c == '.' || c == ':' || c == '\n' || c == '(' || c == ')' || !c; }
/* o nome da coisa entre a e b, sem artigos; 0 = nada */
static int hk_name(const char *t, const char *a, const char *b, char *o, size_t cap) {
    for (;;) { a = hk_skip(a); const char *e = a < b ? hk_term(t, a, HK_ART "|" HK_JOIN "|" HK_VERB "|a sua|o seu") : NULL; if (!e || e > b) break; a = e; } while (b > a && (b[-1] == ' ' || hk_sep(b[-1]))) b--; if (b <= a) return 0; snprintf(o, cap, "%.*s", (int)(b - a), a); return 1;
}
/* fim da coisa que comeca em p: o separador, a palavra que junta, ou outro lugar */
static const char *hk_stop(const char *t, const char *p) { HkItem x; const char *q = p; for (; *q; q++) { if (hk_sep(*q) && !(*q == '.' && isalpha((unsigned char)q[1]))) break; if (q > p && q[-1] == ' ' && (hk_term(t, q, HK_JOIN "|" HK_VERB) || hk_place(t, q, &x))) break; } return q; }
/* tira de t (sem acento, minusculas) o que e segurado; o trecho lido vira espacos. loose: conta tambem a arma sem lugar dito */
static int hk_read(char *t, HkItem *v, int max, int loose) {
    int n = 0;
    for (char *p = t; *p && n < max; p++) {
        HkItem o; memset(&o, 0, sizeof o); const char *pl = p > t && isalnum((unsigned char)p[-1]) ? NULL : hk_place(t, p, &o), *vb = pl ? NULL : hk_term(t, p, HK_VERB); if (!pl && !vb) continue; const char *a = p, *b, *z;
        if (pl) {      /* "o elmo debaixo do braco": o nome vem antes, desde o separador; se antes nao ha nada, vem depois: "na mao esquerda um livro" */
            const char *s; const char *cut = t; for (const char *q = t; q < p; q++) { if (hk_sep(*q) && !(*q == '.' && isalpha((unsigned char)q[1]))) cut = q + 1; else if (q > t && q[-1] == ' ' && hk_term(t, q, HK_JOIN "|" HK_VERB)) cut = q; } s = cut; o.said = 1; { char w[120]; if (hk_name(t, s, p, w, sizeof w) && hk_term(w, w, HK_BODY)) { p = (char *)pl - 1; continue; } }
            if (hk_name(t, s, p, o.what, sizeof o.what)) { a = s; z = pl; } else { b = hk_stop(t, hk_skip(pl)); if (!hk_name(t, pl, b, o.what, sizeof o.what)) { p = (char *)pl - 1; continue; } a = s; z = b; }
        } else {      /* "segurando um livro", com ou sem o lugar logo depois */
            const char *s = hk_skip(vb); HkItem x; if (hk_term(t, p, "segura|leva|carrega") && !hk_term(t, s, HK_ART)) continue;      /* "mulher segura e confiante" */ memset(&x, 0, sizeof x); if (hk_place(t, s, &x)) continue; b = hk_stop(t, s); if (!hk_name(t, s, b, o.what, sizeof o.what)) continue; const char *e = hk_place(t, b, &x); z = b; if (e) { memcpy(o.place, x.place, sizeof o.place); o.side = x.side; o.two = x.two; o.said = 1; z = e; }
        }
        v[n++] = o; for (char *q = (char *)a; q < z; q++) *q = ' '; p = (char *)z - 1; if (p < t) p = t;
    }
    if (loose) for (char *p = t; *p && n < max; p++) {      /* "com uma espada", "de escudo e lanca": so depois de uma palavra que junta */
        const char *e = hk_term(t, p, HK_ARMS); if (!e) continue; const char *a = p; int ok = 0; for (;;) { const char *q = a; while (q > t && q[-1] == ' ') q--; if (q > t && (q[-1] == ',' || q[-1] == ';')) { ok = 1; break; } while (q > t && isalnum((unsigned char)q[-1])) q--; if (q == a) break; if (hk_term(t, q, HK_JOIN "|armad*|armed")) { ok = 1; a = q; break; } if (!hk_term(t, q, HK_ART "|de|a")) break; a = q; }
        if (!ok || hw_not(t, a)) continue; HkItem o; memset(&o, 0, sizeof o); const char *z = hk_stop(t, p); if (!hk_name(t, p, z, o.what, sizeof o.what)) continue; v[n++] = o; for (char *q = (char *)a; q < z; q++) *q = ' '; p = (char *)z - 1; (void)e;
    }
    /* lados: a outra mao, e a segunda coisa vai para a mao livre */
    int L = 0, R = 0; for (int i = 0; i < n; i++) if (!strcmp(v[i].place, "arm") || !strcmp(v[i].place, "hand") || !v[i].place[0]) { L |= v[i].side == 'L'; R |= v[i].side == 'R'; }
    for (int i = 0; i < n; i++) { HkItem *o = v + i; const int arm = !strcmp(o->place, "arm"), sh = hk_term(o->what, o->what, "escudo|shield|broquel|arco|bow") != NULL; if (strcmp(o->place, "arm") && strcmp(o->place, "hand") && o->place[0]) { if (o->side == 'O') o->side = 0; continue; } if (o->side == 'L' || o->side == 'R') continue;
        const int left = o->side == 'O' ? R && !L : arm || sh ? !L : R && !L; o->side = left ? 'L' : 'R'; if (left) L = 1; else R = 1; }
    return n;
}

/* ---- as palavras que ninguem entende ---- */
#define HW_FILL "giant|gigante|bright|huge|expression|tone|all|over|o|a|os|as|um|uma|uns|umas|the|an|de|do|da|dos|das|em|no|na|nos|nas|num|numa|ao|aos|pelo|pela|com|sem|e|ou|para|pra|por|que|se|como|mais|menos|muito|muita|bem|bastante|meio|pouco|quase|of|in|on|at|to|with|without|and|or|for|from|by|is|are|his|her|its|he|she|it|who|that|very|quite|rather|some|seu|sua|seus|suas|ele|ela|dele|dela|este|esta|esse|essa|isso|" \
    "quero|queria|preciso|faca|faz|fazer|crie|cria|criar|gere|gerar|gera|make|create|generate|want|need|please|favor|me|mim|meu|minha|my|personagem|personagens|character|pessoa|person|npc|ped|boneco|jogo|game|fivem|gta|modelo|model|realista|realistic|estilo|style|tipo|like|cerca|uns|about|around|anos|ano|years|year|old|idade|age|aged|m|cm|metros|metro|altura|height|tall|" \
    "cabelo*|hair|haired|olho*|eye*|eyed|pele|skin|rosto|cara|face|corpo|body|barba*|beard*|roupa*|clothes|clothing|outfit|dressed|vestid*|vestindo|usando|usa|wearing|wears|wear|traje*|cor|color|cores|colour|tom|bonit*|lind*|beautiful|handsome|pretty|cool|legal|principal|main|heroi|heroina|hero|heroine|inimig*|enemy|vila*|villain|protagonista|lado|side|natural|normal|comum|jovem|inteir*|complet*|full|whole|set|conjunto|look|looking|suit|clar*|escur*|light|dark|guerreir*|warrior*|soldad*|soldier*|placa*|plates|braco*|arm|arms|mao|maos|hand|hands|perna*|leg|legs|peito|chest|costas|back|testa|forehead|boca|mouth|nariz|nose|cabeca|head|pescoco|neck|ombro*|shoulder*|cintura|waist"
static void hw_blank(char *t, const char *words) {      /* apaga de t os termos achados; "a+b" apaga as duas pontas */
    for (const char *w = words; *w; ) {
        const size_t n = strcspn(w, "|"); const char *g = memchr(w, '+', n); if (n) for (char *p = t; *p; p++) {
            if (p > t && isalnum((unsigned char)p[-1])) continue; char one[90]; snprintf(one, sizeof one, "%.*s", (int)(g ? (size_t)(g - w) : n), w); const char *e = hk_term(t, p, one); if (!e) continue; if (!g) { memset(p, '_', (size_t)(e - p)); p = (char *)e - 1; continue; }
            const char *q = e; snprintf(one, sizeof one, "%.*s", (int)(n - (size_t)(g - w) - 1), g + 1); for (int k = 0; k < 3; k++) { while (*q && *q != ' ' && *q != '-' && !hk_sep(*q)) q++; if (hk_sep(*q)) break; q++; const char *z = hk_term(t, q, one); if (z) { memset((char *)q, '_', (size_t)(z - q)); memset(p, '_', (size_t)(e - p)); break; } }
        }
        w += n; if (*w) w++;
    }
}
static void hw_left(char *t, char *o, size_t cap) {      /* t: o texto ja sem o que as outras tabelas leram. o: as palavras que sobram, "tatuagem, oculos" */
    for (int i = 0; i < HW_NT; i++) hw_blank(t, HW_T[i].text); for (int i = 0; i < HW_ND; i++) { hw_blank(t, HW_DYE[i].en); hw_blank(t, HW_DYE[i].pt); } hw_blank(t, HW_HE); hw_blank(t, HW_SHE); hw_blank(t, HW_FILL); size_t n = 0; o[0] = 0; int join = 0;
    for (char *p = t; *p; ) { if (!isalnum((unsigned char)*p)) { if (*p != ' ') join = 0; p++; continue; } char *e = p; while (isalnum((unsigned char)*e) || *e == '-') e++; if (isdigit((unsigned char)*p) || e - p < 3) { p = e; continue; } char w[60]; snprintf(w, sizeof w, "%.*s", (int)(e - p), p); if (n + strlen(w) + 3 < cap) n += (size_t)snprintf(o + n, cap - n, "%s%s", !n ? "" : join ? " " : ", ", w); join = 1; p = e; }
}
/* o que se pede com frequencia e nao sai daqui, com o caminho quando ha um */
static const struct { const char *say, *why; } HW_CANT[] = {
    {"tatuage*|tatuad*|tattoo*", "tattoos: no picture is painted on the skin"},
    {"cicatri*|scar|scars|scarred", "scars: the skin has no such mark"},
    {"oculos|glasses|sunglasses|eyeglasses", "glasses: make them with StudioMake(request=\"oculos\") and put them on with StudioWear(request=\"head:<file>.glb\")"},
    {"mascara*|mask|masks|tapa-olho|tapa olho|eyepatch|eye patch", "a mask or eye patch: make it with StudioMake and put it on with StudioWear(request=\"head:<file>.glb\")"},
    {"brinco*|earring*|piercing*|colar|colares|necklace*|corrente*|pulseira*|bracelet*|anel|aneis|ring|rings|relogio|watch|joia*|jewel*|medalha*|medal*|broche*|brooch*|pingente*", "jewelry, watches and small ornaments: the wardrobe has only crown and circlet"},
    {"mochila*|backpack*|bolsa*|handbag*|bag|aljava|quiver|bainha*|scabbard*|coldre*|holster*", "bags, quiver, scabbard and holster: make the object with StudioMake and give its file in hold, \"<file>.glb nas costas\" or \"<file>.glb na cintura\""},
    {"asa|asas|wing|wings|chifre*|horns|cauda|rabo|tail|orelhas de *|elf ears|orelhas pontudas", "wings, horns, tail or pointed ears: the body is of a common person"},
    {"montad*|a cavalo|cavalgando|riding|on horseback|on a horse", "riding: the person comes alone, on foot; the animal needs a model of the user"},
    {"mao na cintura|maos na cintura|maos no bolso|maos nos bolsos|hands on hips|hands in his pockets|hands in her pockets|sentad*|sitting|seated|ajoelhad*|kneeling|deitad*|lying|bracos cruzados|arms crossed|crossed arms|pose|posando|posing|apontando|pointing|acenando|waving|dancando|dancing|pulando|jumping|lutando|fighting", "a pose or action: the person stands, walks and runs; for others call StudioMotion on the file"},
    {"unha*|nails|maquiage*|makeup|make-up|batom|lipstick|sarda*|sardent*|freckle*", ""},      /* sarda e lida pela pele; o resto cai em baixo */
    {"laco|gravata|necktie|tie|bow tie|suspensorio*|suspenders|bolso*|pocket*|lapela|lapel*|ziper|zipper", "tie, pockets, lapels, zip and suspenders: the wardrobe does not have them"},
    {"cachorro*|cao|dog|gato*|cat|papagaio|parrot|falcao|falcon|coruja|owl|lobo ao lado", "an animal beside or on the person: only the person is made"},
    {"fundo|cenario|background|scenery|numa floresta|num castelo|in a forest|in a castle", "the place around: StudioWorld or StudioEra makes places"},
    {"cego|cega|blind|sem um braco|one-armed|perna de pau|peg leg|protese|prosthetic|robotic*|ciborgue|cyborg", "a changed or missing part of the body"},
    {"molhad*|wet|ensanguentad*|sangue|bloody|blood|ferid*|wounded|injured|suado|sweaty|neve|snow", "wet, blood, wounds or snow on the person"},
};
/* linhas "NOT DONE" para o que o texto pede e ninguem faz; cada uma termina em \n. t e mudado */
static void hw_undone(char *t, char *o, size_t cap) {
    size_t n = strlen(o); for (size_t i = 0; i < sizeof HW_CANT / sizeof *HW_CANT; i++) { int hit = 0; for (char *p = t; *p && HW_CANT[i].why[0]; p++) { const char *e = hk_term(t, p, HW_CANT[i].say); if (!e) continue; hit |= !hw_not(t, p); memset(p, '_', (size_t)(e - p)); p = (char *)e - 1; } if (hit && n + 40 < cap) n += (size_t)snprintf(o + n, cap - n, "NOT DONE (tell the user): %s\n", HW_CANT[i].why); if (n >= cap) n = cap - 1; }
    char w[400]; hw_blank(t, "sardas|sardent*|freckle*"); hw_left(t, w, sizeof w); if (w[0] && n + 60 < cap) snprintf(o + n, cap - n, "NOT DONE (tell the user): not understood, so nothing was made of it: %s\n", w);
}
#endif
