/* ---------- body/human_words.c: as palavras de um pedido de pessoa, em portugues ou ingles (docs/body/models.md) ----------
 * Quem pede so diz palavras simples; aqui elas viram valores conhecidos. Palavra desconhecida nunca e erro: vale a mais parecida, e a nota diz qual.
 * Incluido por src/body e por src/studio/gen, que falam por processo e por isso leem com a mesma tabela; so usa a libc. */
#ifndef HW_WORDS
#define HW_WORDS
#include <ctype.h>
#include <stdint.h>
typedef struct { const char *key, *val, *text, *own; } HwWord;      /* text: termos que valem no meio de uma frase; own: os que so valem no proprio campo. "gord*": comeco de palavra; "short+hair": as duas, com ate duas no meio */
static const HwWord HW_T[] = {
    {"sex", "female", "woman|women|girl*|female|lady|she|mulher*|menina*|moca|garota|senhora|feminin*", "f|w|femea"}, {"sex", "male", "man|men|boy*|male|guy|he|homem|homens|menino*|rapaz|garoto|senhor|masculin*", "m|h|macho"},
    {"age", "2", "baby|toddler|bebe", ""}, {"age", "9", "child|kid|girl|boy|crianca|menino|menina", "infantil"}, {"age", "15", "teen*|adolescente", ""}, {"age", "68", "elderly|old man|old woman|idos*|velh*|senhora", "old|senior|terceira idade"}, {"age", "48", "middle-aged|middle aged|meia-idade|meia idade|mature|madur*", ""}, {"age", "23", "young|jovem|garoto|garota|rapaz|moca", ""}, {"age", "32", "adult*", ""},
    {"height", "very_tall", "very tall|muito alto|muito alta", ""}, {"height", "tall", "tall|alto|alta", "high"}, {"height", "short", "short man|short woman|baixo|baixa|baixinh*", "short|small|low|pequen*"}, {"height", "average", "", "average|medium|normal|medi*"},
    {"build", "very_slim", "skinny|very thin|very slim|muito magr*|magerrim*|magrel*", ""}, {"build", "heavy", "heavy|fat|pesad*|gordo*|gorda*|obes*|muito gord*|overweight", "big|large"}, {"build", "chubby", "chubby|plump|gordinh*|cheinh*", "stocky|robust*"}, {"build", "strong", "strong|muscular|muscul*|forte|fortao|bodybuilder|bombado", "musculos*"}, {"build", "athletic", "athletic|athlete|fit|atlet*", "sarado|definid*"}, {"build", "slim", "slim|thin|slender|magr*|esbelt*", "lean"}, {"build", "average", "average build|corpo medio", "average|normal|medi*|regular"},
    {"ancestry", "indigenous", "indigenous|native american|indigena*|indio|india brasileira|amerind*|tupi|guarani|quechua|andean|andin*", "native|indio*|india|indias"}, {"ancestry", "southeast_asian", "southeast asian|filipin*|vietnam*|thai|tailand*|indones*|malay*|malai*|khmer|sudeste asiatico", ""}, {"ancestry", "south_asian", "south asian|indian|indiano|indiana|from india|pakistan*|paquistan*|bengal*|bangla*|sri lank*|hindu|sul-asiatic*|sul asiatic*|nepal*", "desi"},
    {"ancestry", "arab", "arab*|middle eastern|middle-eastern|persian|iranian|persa|iranian*|turk*|turc*|leban*|liban*|egyptian|egipci*|oriente medio|moroccan|marroquin*|berber*", "mideast"}, {"ancestry", "east_asian", "east asian|asian|japanese|chinese|korean|asiatic*|japones*|chines*|corean*|oriental|leste asiatico|mongol*", "yellow|amarel*"},
    {"ancestry", "black", "black man|black woman|black girl|black boy|black person|black skin|african*|negro|negra|afro|nigerian*|angolan*|homem preto|mulher preta|menino preto|menina preta", "black|pret*|negr*|afro*"}, {"ancestry", "pacific", "pacific*|polynesian|maori|samoan|hawaiian|polines*|aborigin*|melanesi*", "pacific|pacific islander"},
    {"ancestry", "latino", "latino|latina|hispanic|latin*|mexican*", ""}, {"ancestry", "mixed", "mixed|mixed race|biracial|pardo|parda|mestic*|mulat*|moreno|morena|brasileir*|brazilian|caboclo|cabocla", "mix|mistur*|brown|pard*|moren*"}, {"ancestry", "mediterranean", "mediterranean|italian*|spanish man|spanish woman|greek|grego|grega|mediterrane*|portuguese|portugues|portuguesa|espanhol*", ""},
    {"ancestry", "white", "caucasian|white man|white woman|white girl|white boy|european*|nordic|scandinavian|german|pale|mulher branca|homem branco|menina branca|menino branco|pele clara|europe*|nordic*|ruiv*", "white|branc*|caucas*"},
    {"skin", "very_light", "very fair skin|very light skin|pele muito clara|pale skin|pele palida|porcelain", "very light|very fair|pale|muito clar*|palid*"}, {"skin", "very_dark", "very dark skin|pele muito escura|pele retinta|retinta|retinto", "very dark|muito escur*|retint*|deep"}, {"skin", "light", "fair skin|light skin|pele clara", "light|fair|white|clar*|branc*"}, {"skin", "tan", "tanned|tan skin|olive skin|bronzead*|pele morena clara", "tan|olive|bronze*|moren*|oliva|amarel*|yellow"}, {"skin", "brown", "brown skin|pele morena|pele parda", "brown|pard*|marrom|medium dark"}, {"skin", "dark", "dark skin|pele escura|pele negra|pele preta", "dark|black|escur*|pret*|negr*"}, {"skin", "medium", "medium skin|pele media", "medium|medi*|average"},
    {"face", "heart", "heart-shaped face|heart shaped face|rosto coracao|rosto em forma de coracao", "heart|coracao|inverted triangle|triangulo invertido"}, {"face", "round", "round face|rosto+redondo|chubby face", "round|redond*"}, {"face", "square", "square face|square jaw|rosto+quadrado|queixo+quadrado", "square|quadrad*"}, {"face", "long", "long face|narrow face|rosto+comprido|rosto+longo|rosto+alongado", "long|rectangular|retangul*|comprid*|alongad*|longo"}, {"face", "diamond", "diamond face|angular face|rosto+anguloso", "diamond|diamante|angular|angulos*"}, {"face", "triangular", "triangular face|rosto triangular", "triang*|pear"}, {"face", "oval", "oval face|rosto+oval", "oval"},
    {"eye_shape", "almond", "almond eyes|almond-shaped eyes|olhos amendoados", "almond|amendoad*"}, {"eye_shape", "narrow", "narrow eyes|slanted eyes|olhos puxados|olhos estreitos", "narrow|puxad*|estreit*"}, {"eye_shape", "hooded", "hooded eyes|palpebra* caid*|olhos caidos", "hooded|caid*|encapuzad*"}, {"eye_shape", "deep", "deep-set eyes|deep set eyes|olhos fundos", "deep|deep set|fund*"}, {"eye_shape", "big", "big eyes|large eyes|olhos grandes", "big|large|grand*"}, {"eye_shape", "small", "small eyes|olhos pequenos", "small|pequen*"}, {"eye_shape", "round", "round eyes|olhos redondos", "round|redond*"},
    {"eyes", "deepblue", "dark blue eyes|olhos azuis escuros|olhos azul-escuros", "deepblue|dark blue|azul escuro|azuis escuros"}, {"eyes", "lightblue", "light blue eyes|olhos azuis claros|olhos azul-claros", "lightblue|light blue|azul claro|azuis claros"}, {"eyes", "bluegreen", "blue-green eyes|turquoise eyes", "bluegreen|blue green|turquoise|turquesa|verde azul*"}, {"eyes", "blue", "blue eyes|blue-eyed|olhos azuis", "blue|azul|azuis"}, {"eyes", "green", "green eyes|green-eyed|olhos verdes", "green|verde*"}, {"eyes", "grey", "gray eyes|grey eyes|olhos cinza*", "gray|grey|cinz*"}, {"eyes", "brownlight", "hazel eyes|light brown eyes|amber eyes|olhos cor de mel|olhos castanhos claros|olhos mel", "brownlight|light brown|hazel|amber|honey|mel|castanho claro|castanhos claros|ambar"}, {"eyes", "ice", "ice eyes", "ice|gelo"}, {"eyes", "brown", "brown eyes|dark eyes|olhos castanhos|olhos escuros|olhos pretos", "brown|black|dark|castanh*|pret*|escur*|marrom"},
    {"nose", "hooked", "aquiline nose|hooked nose|roman nose|nariz aquilino|nariz adunco", "hooked|aquilin*|adunc*|roman*"}, {"nose", "flat", "flat nose|nariz achatado|nariz chato", "flat|achatad*|chato"}, {"nose", "wide", "wide nose|broad nose|nariz largo", "wide|broad|larg*"}, {"nose", "narrow", "narrow nose|thin nose|nariz fino|nariz estreito", "narrow|thin|fin*|estreit*|afilad*"}, {"nose", "upturned", "upturned nose|button nose|snub nose|nariz arrebitado|nariz empinado", "upturned|button|snub|arrebitad*|empinad*"}, {"nose", "bulbous", "bulbous nose|nariz de batata", "bulbous|round|batata|redond*"}, {"nose", "big", "big nose|large nose|nariz grande|narigud*", "big|large|grand*"}, {"nose", "small", "small nose|tiny nose|nariz pequeno", "small|tiny|pequen*"}, {"nose", "straight", "straight nose|nariz reto", "straight|ret*"},
    {"mouth", "full", "full lips|thick lips|labios carnudos|labios grossos|boca carnuda", "full|thick|carnud*|gross*"}, {"mouth", "thin", "thin lips|labios finos|boca fina", "thin|fin*"}, {"mouth", "wide", "wide mouth|big mouth|boca larga|boca grande", "wide|big|large|larg*|grand*"}, {"mouth", "small", "small mouth|boca pequena", "small|pequen*"},
    {"hair", "none", "bald|careca|calvo|calva|no hair|sem cabelo", "none|nenhum|sem|shaved head"}, {"hair", "buzz", "buzz|buzz cut|shaved head|raspado|cabeca raspada", "shaved|maquina"}, {"hair", "braids", "braid*|cornrow*|tranca|trancas|trancad*|dreadlock*|dreads|rastafari*|rasta|box braids|nago", ""}, {"hair", "fade", "fade|degrade|low fade", ""}, {"hair", "coily", "coily|afro hair|afro|crespo*|crespa*|kinky|black power", ""}, {"hair", "curly", "curly|curls|cachead*|cacho*|encaracolad*", ""}, {"hair", "wavy", "wavy|waves|ondulad*", ""}, {"hair", "back", "slicked|swept back|penteado para tras|cabelo para tras|combed back", "back|para tras"}, {"hair", "crop", "cropped|crop|undercut|topete", ""}, {"hair", "straight", "straight hair|cabelo+liso|lisos|liso", "straight|lis*"},
    {"hair_length", "long", "long+hair|cabelo*+longo*|cabelo*+comprid*", "long|long*|comprid*"}, {"hair_length", "short", "short+hair|cabelo*+curt*|short-haired", "short|curt*|baix*"}, {"hair_length", "medium", "medium+hair|shoulder-length|shoulder length|cabelo*+medio*|ombro", "medium|medi*|chin length|chanel|bob"},
    {"hair_color", "white", "white+hair|cabelo*+branco*", "white|branc*"}, {"hair_color", "platinum", "platinum|platinad*", ""}, {"hair_color", "blonde", "blond*|loir*", "golden|yellow|dourad*"}, {"hair_color", "auburn", "auburn|acaju|castanho avermelhado", ""}, {"hair_color", "red", "red+hair|redhead|ginger|ruiv*|cabelo*+vermelh*", "red|vermelh*"}, {"hair_color", "gray", "gray+hair|grey+hair|grisalh*", "gray|grey|cinz*|silver|prat*"}, {"hair_color", "dark_brown", "dark brown+hair|castanho*+escur*", "dark brown"}, {"hair_color", "light_brown", "light brown+hair|castanho*+clar*", "light brown"}, {"hair_color", "black", "black+hair|dark+hair|dark-haired|cabelo*+pret*|cabelo*+escur*|cabelo*+negr*|trancas pretas", "black|dark|pret*|escur*|negr*"}, {"hair_color", "brown", "brown+hair|brunette|castanh*", "brown|marrom"},
    {"beard", "none", "clean-shaven|clean shaven|no beard|beardless|sem barba|imberbe|barbeado|barba feita", "none|no|nao|nenhum*|sem|false"}, {"beard", "stubble", "stubble|unshaven|barba por fazer|barba rala|barba+rala", "por fazer|ral*|light"}, {"beard", "goatee", "goatee|cavanhaque", ""}, {"beard", "mustache", "mustache|moustache|bigode", ""}, {"beard", "full", "full beard|long beard|big beard|thick beard|barba cheia|barba longa|barba grande|barba comprida|barbud*|lumberjack|lenhador", "full|long|big|chei*|long*|grand*|comprid*"}, {"beard", "short", "beard|bearded|barba", "short|trimmed|yes|sim|curt*|aparad*|true"},
    {"outfit", "armor", "armor|armour|armored|knight|plate mail|armadura|cavaleir*|guerreir* medieval", "plate"}, {"outfit", "historical", "historical|medieval|peasant|villager|renaissance|viking|ancient|tunic|historic*|campones*|alde*|epoca|epoca antiga|tunica|antig*", "period|fantasy|fantasia"}, {"outfit", "elegant", "elegant*|formal|business|executiv*|gravata|wedding|social|suit|terno", "smart|chique|office|escritorio"}, {"outfit", "work", "worker|work clothes|overalls|mechanic|operari*|mecanic*|macacao|roupa de trabalho|construction|pedreiro|farmer|fazendeir*", "work|trabalh*|uniform*"}, {"outfit", "sport", "sportswear|sport*|gym|runner|esport*|academia|corredor*", "gym|fitness"}, {"outfit", "urban", "streetwear|street style|urban|hip hop|hip-hop|skater|urban*|rua|skatista", "street|estilo de rua"}, {"outfit", "casual", "casual*|everyday|dia a dia|jeans e camiseta", "normal|simple|simples"}, {"outfit", "none", "naked|nude|sem roupa|undressed", "none|nenhum*|sem"},
    {"top", "suit", "suit|terno|tuxedo|smoking", ""}, {"top", "overalls", "overalls|macacao|jardineira", ""}, {"top", "jacket", "jacket|coat|blazer|jaqueta|casaco", ""}, {"top", "long_sleeve", "long sleeve|long-sleeve|long-sleeved|manga longa|manga comprida|sweater|sweatshirt|hoodie|sueter|moletom", ""}, {"top", "loose_tee", "loose t-shirt|oversized t-shirt|loose tee|camiseta larga|camisetao", ""}, {"top", "sport_top", "sport top|sports bra|top esportivo", ""}, {"top", "fitted_tee", "fitted tee|fitted t-shirt|baby look", ""}, {"top", "tee", "t-shirt|tshirt|tee|camiseta|regata", ""}, {"top", "blouse", "blouse|blusa", ""}, {"top", "work_shirt", "work shirt|camisa de trabalho|flannel shirt", ""}, {"top", "shirt", "shirt|camisa", ""},
    {"bottom", "slim_jeans", "slim jeans|skinny jeans|jeans justo|calca justa", ""}, {"bottom", "slim_trousers", "slim trousers|calca social feminina", ""}, {"bottom", "jeans", "jeans|denim", ""}, {"bottom", "skirt", "skirt|saia|vestido|dress", ""}, {"bottom", "shorts", "shorts|bermuda|short jeans", ""}, {"bottom", "leggings", "legging*", ""}, {"bottom", "chinos", "trousers|pants|slacks|chinos|calca|calcas", ""},
    {"pattern", "pinstripe", "pinstripe*|risca de giz", ""}, {"pattern", "plaid", "plaid|checkered|checked|flannel|xadrez", ""}, {"pattern", "breton", "breton|horizontal stripes|listras horizontais", ""}, {"pattern", "stripes", "striped|stripes|listrad*|listras", ""}, {"pattern", "herringbone", "herringbone|espinha de peixe", ""}, {"pattern", "melange", "melange|heather|mescla", ""}, {"pattern", "oxford", "", "oxford"}, {"pattern", "plain", "", "plain|solid|lis*|none"},
    {"expression", "laugh", "laughing|laughs|rindo|gargalhando", "laugh|ris*"}, {"expression", "smile", "smil*|sorri*|happy|cheerful|feliz|alegre", ""}, {"expression", "angry", "angry|furious|raiva|brav*|furios*", "mad|irritad*"}, {"expression", "sad", "sad|triste|crying|chorando", ""}, {"expression", "surprised", "surprised|shocked|surpres*|espantad*|assustad*", "scared"}, {"expression", "tired", "tired|exhausted|cansad*|exaust*", "sleepy"}, {"expression", "serious", "serious|stern|serio|seria", "sério"}, {"expression", "neutral", "", "neutral|neutr*|none"}, {"expression", "relaxed", "relaxed|calm|calmo|calma|tranquil*", "normal"},
};
#define HW_NT ((int)(sizeof HW_T / sizeof *HW_T))
static const char *const HW_KEYS[] = {"sex", "age", "height", "build", "ancestry", "skin", "face", "eye_shape", "eyes", "nose", "mouth", "hair", "hair_length", "hair_color", "beard", "outfit", "top", "bottom", "top_color", "bottom_color", "pattern", "expression"};
#define HW_NK ((int)(sizeof HW_KEYS / sizeof *HW_KEYS))
/* nomes que o campo tambem aceita */
static const char *const HW_ALIAS[][2] = {{"gender", "sex"}, {"sexo", "sex"}, {"genero", "sex"}, {"idade", "age"}, {"altura", "height"}, {"body", "build"}, {"corpo", "build"}, {"porte", "build"}, {"weight", "build"}, {"peso", "build"}, {"muscle", "build"}, {"ethnicity", "ancestry"}, {"etnia", "ancestry"}, {"race", "ancestry"}, {"raca", "ancestry"}, {"origin", "ancestry"}, {"pele", "skin"}, {"skin_color", "skin"}, {"cor da pele", "skin"}, {"rosto", "face"}, {"olhos", "eyes"}, {"eye_color", "eyes"}, {"eye color", "eyes"}, {"nariz", "nose"}, {"boca", "mouth"}, {"lips", "mouth"}, {"labios", "mouth"}, {"cabelo", "hair"}, {"cor do cabelo", "hair_color"}, {"barba", "beard"}, {"clothing", "outfit"}, {"style", "outfit"}, {"estilo", "outfit"}, {"roupa", "outfit"}, {"roupas", "outfit"}, {"clothes_style", "outfit"}, {"shirt", "top"}, {"camisa", "top"}, {"pants", "bottom"}, {"calca", "bottom"}, {"expressao", "expression"}, {"mood", "expression"}, {"estampa", "pattern"}};
static const struct { const char *c, *en, *pt; } HW_DYE[] = {{"navy", "navy", "marinho"}, {"light_blue", "light blue", "azul claro|azul-claro|azul-claros"}, {"white", "white", "branc*"}, {"black", "black", "pret*"}, {"gray", "gray|grey", "cinza*"}, {"blue", "blue", "azul|azuis"}, {"red", "red", "vermelh*"}, {"burgundy", "burgundy|maroon", "vinho|bordo"}, {"green", "green", "verde*"}, {"olive", "olive|khaki", "oliva|caqui"}, {"yellow", "yellow|mustard", "amarel*|mostarda"},
    {"orange", "orange|rust", "laranja"}, {"brown", "brown", "marrom|marrons"}, {"beige", "beige|cream|tan", "bege"}, {"pink", "pink", "rosa"}, {"purple", "purple|violet", "rox*"}, {"teal", "teal", "petroleo"}, {"indigo", "indigo", "indigo"}};
#define HW_ND ((int)(sizeof HW_DYE / sizeof *HW_DYE))

typedef struct { struct { char val[64]; int said; } v[HW_NK]; char note[1400]; } HwAsk;      /* said: 2 no campo, 1 na descricao, 0 escolhido aqui */
static int hw_id(const char *key) { for (int i = 0; i < HW_NK; i++) if (!strcmp(HW_KEYS[i], key)) return i; return -1; }
static const char *hw_get(const HwAsk *a, const char *key) { const int i = hw_id(key); return i < 0 ? "" : a->v[i].val; }
static int hw_said(const HwAsk *a, const char *key) { const int i = hw_id(key); return i >= 0 && a->v[i].val[0] ? a->v[i].said : 0; }
static int hw_is(const HwAsk *a, const char *key, const char *val) { return !strcmp(hw_get(a, key), val); }
static void hw_put(HwAsk *a, const char *key, const char *val, int said) { const int i = hw_id(key); if (i >= 0) { snprintf(a->v[i].val, sizeof a->v[i].val, "%s", val); a->v[i].said = said; } }
static void hw_say(HwAsk *a, const char *fmt, ...) { const size_t n = strlen(a->note); if (n + 8 > sizeof a->note) return; va_list p; if (n) strcat(a->note, "; "); va_start(p, fmt); vsnprintf(a->note + strlen(a->note), sizeof a->note - strlen(a->note), fmt, p); va_end(p); }

static const char *hw_word(const char *text, const char *p, const char *w, size_t n) {      /* o termo w[0..n) comeca em p, numa palavra inteira? devolve onde acaba */
    const int stem = n && w[n - 1] == '*'; if (stem) n--; if (!n || strncasecmp(p, w, n) || (p > text && isalnum((unsigned char)p[-1])) || (!stem && isalnum((unsigned char)p[n]))) return NULL;
    p += n; while (isalnum((unsigned char)*p)) p++; return p;
}
static int hw_starts(const char *text, const char *p, const char *words) { for (const char *w = words; *w; ) { const size_t n = strcspn(w, "|"); if (hw_word(text, p, w, n)) return 1; w += n; if (*w) w++; } return 0; }      /* algum destes termos comeca em p? */
static int hw_not(const char *text, const char *p) {      /* "sem barba", "no beard": a palavra logo antes nega */
    while (p > text && p[-1] == ' ') p--; const char *e = p; while (p > text && isalpha((unsigned char)p[-1])) p--; const size_t n = (size_t)(e - p); return (n == 2 && !strncasecmp(p, "no", 2)) || (n == 3 && (!strncasecmp(p, "sem", 3) || !strncasecmp(p, "not", 3) || !strncasecmp(p, "nao", 3))) || (n == 7 && !strncasecmp(p, "without", 7));
}
static size_t hw_says(const char *text, const char *words) {      /* 0, ou o tamanho do maior termo achado */
    size_t best = 0;
    for (const char *w = words; *w; ) {
        const size_t n = strcspn(w, "|"); const char *g = memchr(w, '+', n); const size_t a = g ? (size_t)(g - w) : n;
        for (const char *p = text; *p && n > best; p++) {
            const char *e = hw_word(text, p, w, a); if (!e) continue; if (!g) { if (!hw_not(text, p)) best = n; continue; }
            for (int k = 0; k < 3; k++) { while (*e && *e != ' ' && *e != '-') { if (strchr(",.;", *e)) { k = 3; break; } e++; } if (k == 3 || !*e) break; e++; if (hw_word(text, e, g + 1, n - a - 1)) { best = n; break; } }
        }
        w += n; if (*w) w++;
    }
    return best;
}
/* "a full suit of medieval plate armor" e a armadura, nao o terno: "suit of" sai do texto quando a armadura vem ate 4 palavras depois */
static void hw_suit(char *t) {
    for (char *p = t; *p; p++) {
        const int n = (p == t || !isalnum((unsigned char)p[-1])) ? !strncasecmp(p, "suit of ", 8) ? 8 : !strncasecmp(p, "suits of ", 9) ? 9 : 0 : 0; if (!n) continue;
        const char *q = p + n; for (int k = 0; k < 5 && *q; k++) { size_t w = 0; while (isalnum((unsigned char)q[w]) || q[w] == '-') w++; if ((w == 5 && !strncasecmp(q, "armor", 5)) || (w == 6 && !strncasecmp(q, "armour", 6)) || (w == 4 && !strncasecmp(q, "mail", 4))) { memset(p, ' ', (size_t)n); break; } if (!w || q[w] != ' ') break; q += w + 1; }
    }
}
/* tira os acentos do portugues (UTF-8, bloco Latin-1) */
static void hw_plain(const char *s, char *o, size_t cap) {
    static const char T[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty"; size_t k = 0;
    for (; *s && k + 1 < cap; s++) if ((unsigned char)*s == 0xC3 && s[1]) { s++; o[k++] = T[(unsigned char)*s & 63]; } else o[k++] = *s;
    o[k] = 0; hw_suit(o);
}
/* cor da roupa: a palavra inglesa vem antes da peca ("dark red shirt"), a portuguesa depois ("camisa vermelha") */
static void hw_dye(HwAsk *q, const char *t, int said) {
    static const struct { const char *key, *words; } G[] = {{"top_color", "t-shirt|tshirt|shirt|tee|camiseta|camisa|blouse|blusa|jacket|coat|jaqueta|casaco|sweater|sweatshirt|hoodie|sueter|moletom|suit|terno|overalls|macacao|tunic|tunica|dress|vestido"}, {"bottom_color", "jeans|trousers|pants|slacks|chinos|calca|calcas|skirt|saia|shorts|bermuda|legging*|dress|vestido"}};
    const char *w[600]; int n = 0; for (const char *p = t; *p && n < 600; ) { while (*p && !isalnum((unsigned char)*p) && !strchr(",.;", *p)) p++; if (!*p) break; w[n++] = p; if (strchr(",.;", *p)) p++; else while (isalnum((unsigned char)*p) || *p == '-') p++; }
#define HW_IS(i, set) hw_starts(t, w[i], set)
    for (int i = 0; i < n; i++) for (int g = 0; g < 2; g++) if (!*hw_get(q, G[g].key) && HW_IS(i, G[g].words)) for (int side = 0; side < 2 && !*hw_get(q, G[g].key); side++) for (int d = 1; d < 4; d++) {
        const int k = side ? i + d : i - d; if (k < 0 || k >= n || strchr(",.;", *w[k]) || HW_IS(k, "and|with|in|e|com|de")) break; int hit = 0;
        for (int c = 0; c < HW_ND && !hit; c++) if (HW_IS(k, side ? HW_DYE[c].pt : HW_DYE[c].en)) { hw_put(q, G[g].key, HW_DYE[c].c, said); hit = 1; } if (hit) break;
    }
#undef HW_IS
}
/* numeros com unidade: "45 anos", "45-year-old", "1.80 m", "180 cm"; bare: no proprio campo a unidade pode faltar */
static int hw_number(HwAsk *q, const char *t, const char *bare, int said) {
    int hit = 0;
    for (const char *p = t; *p; p++) if (isdigit((unsigned char)*p) && (p == t || (!isalnum((unsigned char)p[-1]) && p[-1] != '.' && p[-1] != ',' && p[-1] != '#'))) {
        char b[16], z[24], *e; int m = 0; while (m < 15 && (isdigit((unsigned char)p[m]) || ((p[m] == ',' || p[m] == '.') && isdigit((unsigned char)p[m + 1])))) { b[m] = p[m] == ',' ? '.' : p[m]; m++; } b[m] = 0; double v = strtod(b, &e); const char *u = p + m; while (*u == ' ' || *u == '-') u++; const char *k = NULL;
        if (!strncasecmp(u, "year", 4) || !strncasecmp(u, "ano", 3) || !strncasecmp(u, "yo", 2)) k = "age"; else if (!strncasecmp(u, "cm", 2)) { k = "height"; v /= 100; } else if (v > .4 && v < 2.6 && (*u | 32) == 'm' && !isalpha((unsigned char)u[1])) k = "height"; else if (bare && !strcmp(bare, "age")) k = bare; else if (bare && !strcmp(bare, "height")) { k = bare; if (v > 3) v /= 100; }
        if (k && !strcmp(k, "age")) { const double c = v < 1 ? 1 : v > 90 ? 90 : v; if (c != v) hw_say(q, "age %g: used %g", v, c); v = c; } else if (k) { const double c = v < .5 ? .5 : v > 2.4 ? 2.4 : v; if (c != v) hw_say(q, "height %g m: used %g", v, c); v = c; }
        if (k && (said > 1 || !*hw_get(q, k) || !isdigit((unsigned char)*hw_get(q, k)))) { snprintf(z, sizeof z, "%g", v); hw_put(q, k, z, said); hit = 1; }
        p += m - 1;
    }
    return hit;
}
/* o que a frase diz de cada campo ainda vazio. Vale o termo mais comprido: "castanho claro" antes de "castanho" */
static void hw_text(HwAsk *q, const char *text, int said) {
    char full[4000], skinless[4000], *t = full; hw_plain(text, full, sizeof full); hw_number(q, t, NULL, said); memcpy(skinless, full, sizeof full);
    for (char *p = skinless; *p; p++) if (hw_starts(skinless, p, "cabelo*|cabeleira|olho*|barba|bigode|sobrancelha*|hair|eye*|beard")) { while (isalpha((unsigned char)*p)) p++; for (int i = 0; i < 3 && *p == ' '; i++) { char *w = p + 1; while (isalpha((unsigned char)*++p)) {} if (hw_starts(w, w, "negr*|afro")) memset(w, '.', (size_t)(p - w)); } if (!*p) break; }      /* "cabelo negro" nao diz a cor da pessoa */
    for (int k = 0; k < HW_NK; k++) {
        t = strcmp(HW_KEYS[k], "ancestry") ? full : skinless;
        if (q->v[k].val[0]) continue; size_t best = 0; const char *val = NULL; const int an = !strcmp(HW_KEYS[k], "ancestry"); char two[64] = "";
        for (int i = 0; i < HW_NT; i++) if (!strcmp(HW_T[i].key, HW_KEYS[k])) { const size_t n = hw_says(t, HW_T[i].text); if (n > best) { best = n; val = HW_T[i].val; } if (n && an && strlen(two) + strlen(HW_T[i].val) + 2 < sizeof two) { if (two[0]) strcat(two, ","); strcat(two, HW_T[i].val); } }
        if (val) hw_put(q, HW_KEYS[k], an && strchr(two, ',') && hw_says(t, "half|mixed|mix|mestic*|mistur*|filho de|filha de") ? two : val, said);
    }
    hw_dye(q, full, said);
}
static int hw_dist(const char *a, const char *b, int nb) {      /* trocas de letra entre a e b (Levenshtein) */
    int d[48]; const int na = (int)strlen(a); if (na > 40 || nb > 40) return 99; for (int j = 0; j <= nb; j++) d[j] = j;
    for (int i = 1; i <= na; i++) { int up = d[0]; d[0] = i; for (int j = 1; j <= nb; j++) { const int old = d[j], c = up + (a[i - 1] != b[j - 1]); d[j] = d[j] + 1 < d[j - 1] + 1 ? d[j] + 1 : d[j - 1] + 1; if (c < d[j]) d[j] = c; up = old; } } return d[nb];
}
static const char *hw_match(const char *key, const char *t, char *list, size_t cap) {      /* o valor do campo para o texto t; list: todos os achados, separados por virgula */
    size_t best = 0; const char *val = NULL; if (list) list[0] = 0; for (int i = 0; i < HW_NT; i++) if (!strcmp(HW_T[i].key, key)) { size_t n = hw_says(t, HW_T[i].text), m = hw_says(t, HW_T[i].own); char c[40]; snprintf(c, sizeof c, "%s", HW_T[i].val); for (char *z = c; *z; z++) if (*z == '_') *z = ' '; const size_t v = hw_says(t, c); n = n > m ? n : m; n = n > v ? n : v; if (n > best) { best = n; val = HW_T[i].val; } if (n && list && strlen(list) + strlen(HW_T[i].val) + 2 < cap) { if (list[0]) strcat(list, ","); strcat(list, HW_T[i].val); } }
    return val;
}
/* um campo dito por quem pede; aceita outros nomes de campo, frases e palavras desconhecidas. 0 = este campo nao e daqui */
static int hw_field(HwAsk *q, const char *name, const char *value) {
    char key[40], t[600], u[600]; hw_plain(name, key, sizeof key); for (char *c = key; *c; c++) *c = (char)tolower((unsigned char)*c); for (size_t i = 0; i < sizeof HW_ALIAS / sizeof *HW_ALIAS; i++) if (!strcmp(HW_ALIAS[i][0], key)) snprintf(key, sizeof key, "%s", HW_ALIAS[i][1]);
    if (hw_id(key) < 0) return 0; hw_plain(value, t, sizeof t); int w = 0; for (char *c = t; *c; c++) { char z = (char)tolower((unsigned char)*c); if (z == '_') z = ' '; if (z == ' ' && (!w || u[w - 1] == ' ')) continue; u[w++] = z; } while (w && u[w - 1] == ' ') w--; u[w] = 0; if (!w) return 1;
    if (!strcmp(key, "skin") && u[0] == '#') { int ok = strlen(u) == 7; for (int i = 1; ok && i < 7; i++) ok = isxdigit((unsigned char)u[i]) != 0; if (ok) hw_put(q, key, u, 2); else hw_say(q, "\"skin\": \"%.20s\" is not a color like #8a5a3c: chosen from the ancestry", value); return 1; }
    if ((!strcmp(key, "age") || !strcmp(key, "height")) && hw_number(q, u, key, 2)) return 1;
    if (!strcmp(key, "top_color") || !strcmp(key, "bottom_color")) {
        int bd = 99; const char *bv = NULL; for (int i = 0; i < HW_ND; i++) { char c[24]; snprintf(c, sizeof c, "%s", HW_DYE[i].c); for (char *z = c; *z; z++) if (*z == '_') *z = ' '; if (hw_says(u, c) || hw_says(u, HW_DYE[i].en) || hw_says(u, HW_DYE[i].pt)) { hw_put(q, key, HW_DYE[i].c, 2); return 1; } const int d = hw_dist(u, c, (int)strlen(c)); if (d < bd) { bd = d; bv = HW_DYE[i].c; } }
        if (bv && bd * 2 <= w) { hw_put(q, key, bv, 2); hw_say(q, "\"%s\": \"%.24s\" read as %s", key, value, bv); } else hw_say(q, "\"%s\": \"%.24s\" is not a known color: one was chosen", key, value); return 1;
    }
    char list[64]; const char *v = hw_match(key, u, list, sizeof list); const int an = !strcmp(key, "ancestry");
    if (an) {      /* "negro e asiatico", "half black half asian": mistura dos dois */
        char p[600]; list[0] = 0; snprintf(p, sizeof p, "%s", u); static const char *const SEP[] = {" e ", " and ", " com ", " with ", " half ", "half ", ",", "/", "+", "&"}; for (int i = 0; i < 10; i++) for (char *z; (z = strstr(p, SEP[i])); ) memset(z, ';', strlen(SEP[i]));
        for (char *z = p; *z; ) { const size_t n = strcspn(z, ";"); const char q0 = z[n]; z[n] = 0; const char *w1 = n ? hw_match(key, z, NULL, 0) : NULL; if (w1 && !strstr(list, w1) && strlen(list) + strlen(w1) + 2 < sizeof list) { if (list[0]) strcat(list, ","); strcat(list, w1); } z[n] = q0; z += n; while (*z == ';') z++; } if (list[0]) v = list;
    }
    /* o campo tambem pode trazer coisas de um vizinho: "curto preto" em hair */
    static const char *const KIN[][4] = {{"hair", "hair_length", "hair_color", ""}, {"hair_length", "hair", "hair_color", ""}, {"hair_color", "hair", "", ""}, {"eyes", "eye_shape", "", ""}, {"eye_shape", "eyes", "", ""}, {"build", "height", "", ""}, {"height", "build", "", ""}, {"face", "expression", "", ""}, {"ancestry", "skin", "", ""}}; int extra = 0;
    for (size_t i = 0; i < sizeof KIN / sizeof *KIN; i++) if (!strcmp(KIN[i][0], key)) for (int k = 1; k < 4; k++) if (KIN[i][k][0] && !*hw_get(q, KIN[i][k])) { const char *o = an ? NULL : hw_match(KIN[i][k], u, NULL, 0); if (o && (strcmp(o, "average") || !v)) { hw_put(q, KIN[i][k], o, 2); extra = 1; } }
    if (!strcmp(key, "outfit") || !strcmp(key, "top") || !strcmp(key, "bottom")) { HwAsk z = *q; hw_text(&z, u, 2); static const char *const C[] = {"top", "bottom", "top_color", "bottom_color", "pattern"}; for (int i = 0; i < 5; i++) if (!*hw_get(q, C[i]) && *hw_get(&z, C[i]) && strcmp(C[i], key)) { hw_put(q, C[i], hw_get(&z, C[i]), 2); extra = 1; } }
    if (v) { hw_put(q, key, v, 2); return 1; } if (extra) return 1;
    if (!strcmp(u, "random") || !strcmp(u, "any") || !strcmp(u, "qualquer")) return 1;
    int bd = 99, bl = 1; for (int i = 0; i < HW_NT; i++) if (!strcmp(HW_T[i].key, key)) for (int s = 0; s < 3; s++) for (const char *p = s == 0 ? HW_T[i].val : s == 1 ? HW_T[i].text : HW_T[i].own; *p; ) { const int n = (int)strcspn(p, "|"), m = n && p[n - 1] == '*' ? n - 1 : n; if (m > 2 && !memchr(p, '+', (size_t)n)) { const int d = hw_dist(u, p, m); if (d * bl < bd * m) { bd = d; bl = m; v = HW_T[i].val; } } p += n; if (*p) p++; }
    if (v && bd * 5 <= 2 * (bl > w ? bl : w)) { hw_put(q, key, v, 2); hw_say(q, "\"%s\": \"%.24s\" read as %s", key, value, v); } else hw_say(q, "\"%s\": \"%.24s\" is not known here: chosen by the program", key, value);
    return 1;
}
static uint32_t hw_hash(const char *s, uint32_t h) { for (; ; s++) { h = (h ^ (unsigned char)*s) * 16777619u; if (!*s) break; } return h ^ h >> 15; }
static double hw_rnd(uint32_t *s) { uint32_t x = *s ? *s : 2463534242u; x ^= x << 13; x ^= x >> 17; x ^= x << 5; *s = x; return (double)(x >> 1) / 2147483648.0; }
/* o que ninguem disse: um conjunto que combina, sorteado pela semente */
static void hw_fill(HwAsk *q, uint32_t seed) {
    uint32_t s = seed * 2654435761u + 97u; for (int i = 0; i < 8; i++) hw_rnd(&s); double r[8]; for (int i = 0; i < 8; i++) r[i] = hw_rnd(&s);
#define HW_DEF(k, x) do { if (!*hw_get(q, k)) hw_put(q, k, x, 0); } while (0)
    if (*hw_get(q, "beard") && !hw_is(q, "beard", "none")) HW_DEF("sex", "male"); if (hw_is(q, "bottom", "skirt") || hw_is(q, "top", "blouse") || hw_is(q, "top", "sport_top")) HW_DEF("sex", "female"); HW_DEF("sex", r[0] < .5 ? "female" : "male");
    if (!*hw_get(q, "age")) { char a[16]; snprintf(a, sizeof a, "%d", 22 + (int)(r[1] * r[1] * 38)); hw_put(q, "age", a, 0); } const double age = atof(hw_get(q, "age")); const int man = hw_is(q, "sex", "male");
    if (!*hw_get(q, "ancestry")) { const char *k = hw_get(q, "skin"); hw_put(q, "ancestry", !strcmp(k, "very_light") || !strcmp(k, "light") ? "white" : !strcmp(k, "dark") || !strcmp(k, "very_dark") ? "black" : "mixed", 0); }
    const char *an = hw_get(q, "ancestry"); const int bl = !!strstr(an, "black"), as = !!strstr(an, "asian") && !strstr(an, "south_asian"), in = !strcmp(an, "indigenous"), so = !strcmp(an, "south_asian") || !strcmp(an, "arab"), wh = !strcmp(an, "white"), mx = !strcmp(an, "mixed") || !strcmp(an, "latino") || !strcmp(an, "pacific");
    const char *ln = hw_get(q, "hair_length"); const int shrt = !strcmp(ln, "short"), lng = !strcmp(ln, "long") || !strcmp(ln, "medium");
    HW_DEF("hair", shrt || (man && !lng) ? bl ? "fade" : man && r[2] < .15 && !shrt ? "back" : man && age > 55 && r[2] > .8 && !shrt ? "none" : "crop" : bl ? r[2] < .4 ? "braids" : "coily" : as || in ? "straight" : mx ? r[2] < .5 ? "curly" : "wavy" : r[2] < .4 ? "straight" : "wavy");
    if (man && shrt && (hw_is(q, "hair", "straight") || hw_is(q, "hair", "wavy"))) hw_put(q, "hair", "crop", 1);      /* curto num homem e corte, nao cabelo repartido na altura do queixo */
    HW_DEF("hair_length", hw_is(q, "hair", "coily") || hw_is(q, "hair", "back") ? "medium" : hw_is(q, "hair", "straight") || hw_is(q, "hair", "wavy") || hw_is(q, "hair", "curly") || hw_is(q, "hair", "braids") ? man || age < 12 || r[3] < .45 ? "medium" : "long" : "short");
    HW_DEF("hair_color", age >= 70 ? r[4] < .5 ? "white" : "gray" : age >= 58 ? "gray" : bl || as || in ? "black" : so ? r[4] < .6 ? "black" : "dark_brown" : wh ? r[4] < .35 ? "brown" : r[4] < .55 ? "dark_brown" : r[4] < .72 ? "blonde" : r[4] < .85 ? "light_brown" : r[4] < .93 ? "auburn" : "red" : r[4] < .5 ? "dark_brown" : "black");
    HW_DEF("beard", !man || age < 20 || as || in ? "none" : r[5] < .5 ? "none" : r[5] < .75 ? "stubble" : r[5] < .92 ? "short" : "full"); HW_DEF("outfit", hw_is(q, "top", "suit") ? "elegant" : hw_is(q, "top", "overalls") ? "work" : hw_is(q, "top", "sport_top") || hw_is(q, "bottom", "leggings") ? "sport" : r[6] < .25 ? "urban" : "casual");
    HW_DEF("build", r[7] < .22 ? "slim" : r[7] < .72 ? "average" : r[7] < .86 ? "athletic" : "chubby"); HW_DEF("height", "average"); HW_DEF("expression", "relaxed"); HW_DEF("eyes", "");
    if (hw_is(q, "beard", "none") == 0 && (!man || age < 16)) { if (q->v[hw_id("beard")].said) hw_say(q, "a beard is only made on adult men"); hw_put(q, "beard", "none", 0); }
    if (age < 18 && hw_is(q, "outfit", "none")) { hw_say(q, "a person under 18 is always dressed: used casual clothes"); hw_put(q, "outfit", "casual", 0); }
#undef HW_DEF
}
#endif
