/* ---------- uioe/fresh_linear.c: atualidade por classificador linear sobre n-gramas (estilo fastText), treinado no proprio katana ----------
 * Detector 2 da cascata. Rotula o pedido em UF_STABLE / UF_SLOW / UF_LIVE (as tres categorias de FreshQA: nunca muda / muda devagar / muda rapido).
 * Atributos: unigramas e bigramas de palavras + n-gramas de caracteres (3 a 5) por palavra, em hash de 2^16 baldes; regressao logistica
 * multinomial (softmax) treinada por SGD com taxa decrescente e L2. Os pesos (int8) ficam em fresh_weights.inc, gerado por
 * `katana uioe fresh-train` a partir de um gerador deterministico de exemplos (modelos de frase x topicos x variacoes, pt e en).
 * Os numeros de validacao sao sinteticos: nao medem pedidos reais. */
#define UF_NB 65536          /* baldes de hash (o .inc tem que ter sido gerado com o mesmo valor) */
#define UF_MAXF 6144         /* atributos por pedido */
#define UF_MAXW 256          /* palavras por pedido */
#define UF_NORM 2048         /* bytes do texto normalizado */
#include "fresh_weights.inc"

/* normaliza um trecho: minusculas, sem acento (UTF-8 latino), so letras e digitos; digitos viram '#'; o resto vira espaco */
static int uf_fold_part(const char *t, size_t n, char *o, int cap) {
    int k = 0;
    for (size_t i = 0; i < n && t[i] && k < cap - 2; i++) {
        unsigned char c = (unsigned char)t[i]; char r = ' ';
        if (c < 0x80) {
            if (isalpha(c)) r = (char)tolower(c);
            else if (isdigit(c)) r = '#';
        } else if (c == 0xC3 && i + 1 < n && t[i + 1]) {
            unsigned char d = (unsigned char)t[++i]; if (d >= 0x80 && d <= 0x9F) d += 0x20; /* maiuscula latina -> minuscula */
            if (d >= 0xA0 && d <= 0xA5) r = 'a'; else if (d == 0xA7) r = 'c'; else if (d >= 0xA8 && d <= 0xAB) r = 'e';
            else if (d >= 0xAC && d <= 0xAF) r = 'i'; else if (d == 0xB1) r = 'n'; else if ((d >= 0xB2 && d <= 0xB6) || d == 0xB8) r = 'o';
            else if (d >= 0xB9 && d <= 0xBC) r = 'u';
        } else if (c >= 0xC0) { while (i + 1 < n && ((unsigned char)t[i + 1] & 0xC0) == 0x80) i++; } /* outra letra multibyte: espaco */
        if (r == '#' && k && o[k - 1] == '#') continue;
        if (r == ' ' && (k == 0 || o[k - 1] == ' ')) continue;
        o[k++] = r;
    }
    return k;
}
static int uf_fold(const char *t, char *o, int cap) {
    size_t L = strlen(t); int k;
    if (L <= 2000) k = uf_fold_part(t, L, o, cap);
    else { /* texto longo: 600 bytes do comeco e 1400 do fim (o pedido costuma estar no fim) */
        k = uf_fold_part(t, 600, o, cap); if (k < cap - 2) o[k++] = ' ';
        k += uf_fold_part(t + L - 1400, 1400, o + k, cap - k);
    }
    while (k && o[k - 1] == ' ') k--;
    o[k] = 0; return k;
}
static uint32_t uf_h(uint32_t h, const char *s, int n) { for (int i = 0; i < n; i++) { h ^= (unsigned char)s[i]; h *= 16777619u; } return h; }
/* atributos: idx[i] = balde, wd[i] = indice da palavra a que o atributo pertence (para explicar a decisao). Devolve o numero de atributos e de palavras. */
static int uf_feats(const char *s, int *idx, int *wd, int maxf, int *nwords, int *ws, int *wl) {
    int n = 0, nw = 0, p = 0, L = (int)strlen(s);
    while (p < L && nw < UF_MAXW) {
        while (p < L && s[p] == ' ') p++;
        int b = p; while (p < L && s[p] != ' ') p++;
        if (p > b) { ws[nw] = b; wl[nw] = p - b; nw++; }
    }
    for (int w = 0; w < nw; w++) {
        const char *x = s + ws[w]; int xl = wl[w]; if (xl > 40) xl = 40;
        if (n < maxf) { idx[n] = (int)(uf_h(2166136261u, x, xl) % UF_NB); wd[n++] = w; }
        if (w + 1 < nw && n < maxf) { /* bigrama */
            uint32_t h = uf_h(0x9E3779B1u, x, xl); h = uf_h(h, " ", 1); h = uf_h(h, s + ws[w + 1], wl[w + 1] > 40 ? 40 : wl[w + 1]);
            idx[n] = (int)(h % UF_NB); wd[n++] = w;
        }
        char bw[48]; bw[0] = '<'; memcpy(bw + 1, x, (size_t)xl); bw[xl + 1] = '>'; int bl = xl + 2;
        for (int g = 3; g <= 5; g++)
            for (int i = 0; i + g <= bl && n < maxf; i++) { idx[n] = (int)(uf_h(0x85EBCA6Bu + (uint32_t)g, bw + i, g) % UF_NB); wd[n++] = w; }
    }
    *nwords = nw; return n;
}
/* logits = bias + escala * soma(q[idx] * v), v = 1/sqrt(n) */
static void uf_logits(const int8_t *q, float scale, const float *bias, const int *idx, int n, float *z) {
    float a0 = 0, a1 = 0, a2 = 0;
    for (int i = 0; i < n; i++) { const int8_t *r = q + 3 * idx[i]; a0 += r[0]; a1 += r[1]; a2 += r[2]; }
    float v = n > 0 ? scale / sqrtf((float)n) : 0;
    z[0] = bias[0] + a0 * v; z[1] = bias[1] + a1 * v; z[2] = bias[2] + a2 * v;
}
static void uf_softmax(float *z, float *p) {
    float m = z[0]; if (z[1] > m) m = z[1]; if (z[2] > m) m = z[2];
    float s = 0; for (int c = 0; c < 3; c++) { p[c] = expf(z[c] - m); s += p[c]; }
    for (int c = 0; c < 3; c++) p[c] /= s;
}
static const char *const g_uf_names[3] = {"stable", "slow", "live"};

static int uf_linear(const char *text, UioeFresh *f) {
    f->has = 0; f->cls = UF_STABLE; f->conf = 0; f->why[0] = 0;
    if (!text || !text[0]) return 0;
    char s[UF_NORM]; int idx[UF_MAXF], wd[UF_MAXF], ws[UF_MAXW], wl[UF_MAXW], nw = 0;
    if (!uf_fold(text, s, UF_NORM)) return 0;
    int n = uf_feats(s, idx, wd, UF_MAXF, &nw, ws, wl);
    if (n < 3) return 0;
    float z[3], p[3]; uf_logits(uf_w, uf_wscale, uf_bias, idx, n, z); uf_softmax(z, p);
    int a = 0; for (int c = 1; c < 3; c++) if (p[c] > p[a]) a = c;
    int b = a == 0 ? 1 : 0; for (int c = 0; c < 3; c++) if (c != a && p[c] > p[b]) b = c;
    if (p[a] < 0.6f || p[a] - p[b] < 0.2f) return 0;
    /* explicacao: as palavras que mais empurraram a classe vencedora contra a segunda */
    float contrib[UF_MAXW]; memset(contrib, 0, sizeof(float) * (size_t)nw);
    float v = uf_wscale / sqrtf((float)n);
    for (int i = 0; i < n; i++) contrib[wd[i]] += v * (float)(uf_w[3 * idx[i] + a] - uf_w[3 * idx[i] + b]);
    char top[100]; top[0] = 0; int tl = 0;
    for (int k = 0; k < 3; k++) {
        int bi = -1; for (int w = 0; w < nw; w++) if (contrib[w] > 0.05f && (bi < 0 || contrib[w] > contrib[bi])) bi = w;
        if (bi < 0) break;
        int wlen = wl[bi] > 18 ? 18 : wl[bi];
        if (tl + wlen + 3 < (int)sizeof(top)) tl += snprintf(top + tl, sizeof(top) - (size_t)tl, "%s%.*s", k ? ", " : "", wlen, s + ws[bi]);
        contrib[bi] = 0;
    }
    f->cls = (uint8_t)a; f->has = 1; f->conf = (int)(p[a] * 100.f + 0.5f);
    snprintf(f->why, sizeof(f->why), "linear: %s p=%.2f top features: %s", g_uf_names[a], (double)p[a], top[0] ? top : "(bias)");
    return 1;
}

/* ================= treino: gerador de exemplos rotulados + SGD ================= */
/* topicos por tipo, "pt|en" (sem barra: igual nas duas linguas). Tipos: d remedio, s software, k conceito de programacao, c conceito geral, h pessoa historica,
 * g palavra, i doenca, e indicador economico, a ativo financeiro, t time, p cidade, o cargo, l tema legal, q valor lento, n assunto de noticia, w produto, r item do repo. */
static const char *const g_ug_d[] = {"trembolona", "enantato de testosterona", "venvanse", "ritalina", "metformina", "ozempic", "ibuprofeno", "paracetamol", "dipirona", "amoxicilina", "omeprazol", "creatina", "tamoxifeno", "finasterida", "minoxidil", "rivotril", "fluoxetina", "melatonina", "isotretinoína", "losartana", "insulina", "cafeína", "nandrolona", "oxandrolona", "cannabis medicinal|medical cannabis", "cetamina|ketamine", "semaglutida", "tirzepatida", "sildenafila", "aspirina", "vitamina D", "ivermectina", "prednisona", "clembuterol", "hormônio do crescimento|growth hormone", "anabolizantes|anabolic steroids", "modafinil", "ácido fólico|folic acid", "colágeno|collagen", "whey protein", NULL};
static const char *const g_ug_m[] = {"venvanse 70mg", "enantato de testosterona 250mg 1x por semana|testosterone enanthate 250mg once a week", "metformina 850mg", "creatina 5g por dia|creatine 5g a day", "ibuprofeno 600mg", "ritalina 20mg", "fluoxetina 20mg", "melatonina 3mg", "oxandrolona 20mg", "vitamina D 2000ui|vitamin D 2000 IU", "losartana 50mg", "ozempic 0,5mg|ozempic 0.5mg", "nandrolona 200mg por semana|nandrolone 200mg a week", "prednisona 40mg", "cafeína 300mg|caffeine 300mg", NULL};
static const char *const g_ug_s[] = {"gcc", "python", "node", "o kernel do linux|the linux kernel", "postgres", "rust", "docker", "llvm", "java", "react", "windows", "ubuntu", "cuda", "vulkan", "git", "go", "php", "kubernetes", "android", "chrome", "firefox", "ruby", "cmake", "pytorch", "sqlite", "nginx", "typescript", "qt", "clang", "mysql", NULL};
static const char *const g_ug_k[] = {"um mutex|a mutex", "ponteiros|pointers", "recursão|recursion", "deadlock", "uma tabela hash|a hash table", "o garbage collector", "o handshake do TCP|the TCP handshake", "uma árvore B|a B-tree", "closures", "segfault", "semáforos|semaphores", "um thread pool|a thread pool", "o cache da CPU|the CPU cache", "vazamento de memória|a memory leak", "a notação big O|big O notation", "uma race condition", "memória virtual|virtual memory", "uma system call", "o SHA-256", "o RSA", "o TLS", "o DNS", "o quicksort", "um join de SQL|an SQL join", "índices de banco de dados|database indexes", "um container|a container", "programação orientada a objetos|object oriented programming", "um compilador|a compiler", "o heap e a stack|the heap and the stack", "um lock-free queue|a lock-free queue", "a tipagem estática|static typing", "o paging|paging", "um ring buffer", "o async/await", NULL};
static const char *const g_ug_c[] = {"a fotossíntese|photosynthesis", "a inflação|inflation", "a gravidade|gravity", "buracos negros|black holes", "o DNA|DNA", "a mitocôndria|the mitochondria", "a Revolução Francesa|the French Revolution", "o teorema de Pitágoras|the Pythagorean theorem", "a entropia|entropy", "a evolução|evolution", "o sistema imunológico|the immune system", "juros compostos|compound interest", "a Segunda Guerra Mundial|World War II", "como as vacinas funcionam|how vaccines work", "o efeito estufa|the greenhouse effect", "derivadas|derivatives", "probabilidade condicional|conditional probability", "o subjuntivo", "a tabela periódica|the periodic table", "as placas tectônicas|plate tectonics", "o ciclo da água|the water cycle", "o metabolismo|metabolism", "o Império Romano|the Roman Empire", "a relatividade|relativity", "aprendizado de máquina|machine learning", "redes neurais|neural networks", "o blockchain", "o sono|sleep", "a ansiedade|anxiety", "a oferta e a demanda|supply and demand", "a mecânica quântica|quantum mechanics", "o sistema solar|the solar system", "a respiração celular|cellular respiration", "o fascismo|fascism", "a lei de Ohm|Ohm's law", "a teoria dos jogos|game theory", "a síntese de proteínas|protein synthesis", "o metabolismo da testosterona|testosterone metabolism", "a hipertrofia muscular|muscle hypertrophy", "o eixo hormonal|the hormonal axis", NULL};
static const char *const g_ug_h[] = {"Napoleão|Napoleon", "Dom Pedro II", "Einstein", "Cleópatra|Cleopatra", "Getúlio Vargas", "Isaac Newton", "Marie Curie", "Júlio César|Julius Caesar", "Tiradentes", "Gandhi", "Leonardo da Vinci", "Santos Dumont", "Machado de Assis", "Aristóteles|Aristotle", "Charles Darwin", "Abraham Lincoln", "Alan Turing", "Ada Lovelace", NULL};
static const char *const g_ug_g[] = {"o verbo haver|the verb to be", "a palavra saudade", "a palavra serendipidade|the word serendipity", "o verbo ser|the verb to have", "a crase|the apostrophe", "a palavra ubíqua|the word ubiquitous", "o plural de cidadão|the plural of mouse", "a expressão quebrar o gelo|the expression break the ice", "a palavra efêmero|the word ephemeral", "o particípio|the past participle", NULL};
static const char *const g_ug_i[] = {"diabetes tipo 2|type 2 diabetes", "hipertensão|hypertension", "depressão|depression", "asma|asthma", "obesidade|obesity", "colesterol alto|high cholesterol", "enxaqueca|migraine", "gripe|the flu", "dengue", "hepatite B|hepatitis B", "câncer de mama|breast cancer", "anemia", "TDAH|ADHD", "insônia|insomnia", "hipotireoidismo|hypothyroidism", NULL};
static const char *const g_ug_e[] = {"a taxa Selic|the Selic rate", "a inflação|inflation", "o PIB|the GDP", "o desemprego|unemployment", "o CDI", "o preço da gasolina|the price of gasoline", "o preço do ovo|the price of eggs", "o IPCA", "a taxa de juros|the interest rate", "a inflação dos EUA|US inflation", "o preço do diesel|the price of diesel", "o risco-país|country risk", NULL};
static const char *const g_ug_a[] = {"dólar|dollar", "euro", "bitcoin", "ethereum", "ação da Petrobras|Petrobras stock", "Ibovespa", "Nasdaq", "ouro|gold", "petróleo|oil", "ação da Vale|Vale stock", "ação da Tesla|Tesla stock", "ação da Nvidia|Nvidia stock", "ação da Apple|Apple stock", "S&P 500", "café|coffee", "soja|soybeans", "libra|pound", "solana", NULL};
static const char *const g_ug_t[] = {"Flamengo", "Corinthians", "Palmeiras", "Real Madrid", "Lakers", "seleção brasileira|the Brazilian national team", "Ferrari", "Barcelona", "Warriors", "Santos", "Grêmio", "Argentina", "Manchester City", "São Paulo", "Bayern", "Internacional", NULL};
static const char *const g_ug_p[] = {"São Paulo", "Rio de Janeiro", "Lisboa|Lisbon", "Londres|London", "Nova York|New York", "Curitiba", "Tóquio|Tokyo", "Berlim|Berlin", "Porto Alegre", "Recife", "Madri|Madrid", "Paris", "Belo Horizonte", "Salvador", "Chicago", "Sydney", NULL};
static const char *const g_ug_o[] = {"o presidente do Brasil|the president of Brazil", "o primeiro-ministro do Reino Unido|the prime minister of the UK", "o CEO da Apple|the CEO of Apple", "o presidente dos EUA|the US president", "o técnico da seleção|the national team coach", "o prefeito de São Paulo|the mayor of New York", "o governador de Minas|the governor of California", "o papa|the pope", "o secretário-geral da ONU|the UN secretary general", "o ministro da Fazenda|the finance minister", "o presidente do Banco Central|the central bank chair", "o campeão mundial de F1|the F1 world champion", "o CEO da Tesla|the CEO of Tesla", "o presidente da França|the president of France", "o presidente da Câmara dos Deputados|the speaker of the House", "o presidente do Senado|the Senate majority leader", "o ministro da Saúde|the health secretary", "o diretor do FBI|the director of the FBI", "o líder do campeonato|the league leader", "o dono do Twitter|the owner of Twitter", NULL};
static const char *const g_ug_l[] = {"o porte de arma|carrying a gun", "jogos de azar|gambling", "apostas online|online betting", "o Uber|ride sharing", "criptomoedas|cryptocurrencies", "o home office|remote work", "trabalhar aos domingos|working on Sundays", "o divórcio em cartório|divorce", "a aposentadoria por idade|retirement age", "o direito a férias|vacation rights", "a cannabis|cannabis", "o uso de drones|flying drones", "a eutanásia|euthanasia", "o casamento civil|civil marriage", "a herança|inheritance tax", "o uso de IA em contratos|AI in contracts", "importar suplementos|importing supplements", "a posse de armas|owning firearms", NULL};
static const char *const g_ug_q[] = {"o salário mínimo|the minimum wage", "a passagem de metrô de São Paulo|the subway fare in London", "o plano mensal do Spotify|the monthly Spotify plan", "o plano da Netflix|the Netflix plan", "a alíquota do imposto de renda|the income tax rate", "a taxa do passaporte|the passport fee", "o valor da CNH|the driver license fee", "a multa por excesso de velocidade|the speeding fine", "o limite de isenção do imposto de renda|the tax free allowance", "a anuidade do cartão|the credit card annual fee", "a mensalidade da academia|the gym membership", "o vale-refeição mínimo|the standard deduction", NULL};
static const char *const g_ug_n[] = {"as eleições|the elections", "a guerra na Ucrânia|the war in Ukraine", "a reforma tributária|the tax reform", "a greve dos caminhoneiros|the truckers strike", "a tempestade no sul|the storm in the south", "o acordo comercial|the trade deal", "a COP|the climate summit", "a Copa do Mundo|the World Cup", "o julgamento no STF|the Supreme Court trial", "o incêndio no centro|the fire downtown", "a votação no Congresso|the vote in Congress", "o terremoto|the earthquake", "a negociação salarial|the wage talks", NULL};
static const char *const g_ug_w[] = {"o iPhone 17|the iPhone 17", "o PlayStation 6", "a RTX 5090", "o Galaxy S26", "o PS5", "o MacBook Pro", "os ingressos do show|tickets for the concert", "a vacina da gripe|the flu shot", "o Steam Deck", "o novo Kindle|the new Kindle", "a placa de vídeo|the graphics card", NULL};
static const char *const g_ug_r[] = {"o build|the build", "os testes|the tests", "o deploy", "a pipeline|the pipeline", "o CI", "o servidor|the server", "o container", "o disco|the disk", "o serviço do banco|the database service", "o último commit|the last commit", "a branch main|the main branch", "o PR 123|PR 123", "o job de ontem|yesterday's job", "o log de erros|the error log", "a API|the API", "o cron|the cron job", NULL};
static const char *const g_ug_b[] = {"Dom Casmurro", "Hamlet", "1984", "O Alquimista|The Alchemist", "Grande Sertão: Veredas", "Os Lusíadas", "Dom Quixote|Don Quixote", "O Pequeno Príncipe|The Little Prince", "Moby Dick", "Orgulho e Preconceito|Pride and Prejudice", "A Divina Comédia|The Divine Comedy", NULL};
static const char *const g_ug_u[] = {"a LGPD|the GDPR", "o AI Act europeu|the EU AI Act", "o Marco Civil da Internet|the DMCA", "a CLT|the FLSA", "o Código de Trânsito|the traffic code", "a Lei Rouanet|the Sarbanes-Oxley act", "o Código de Defesa do Consumidor|consumer protection law", "o ECA|the COPPA", NULL};
static const char *const *const g_ug_types[] = {g_ug_d, g_ug_m, g_ug_s, g_ug_k, g_ug_c, g_ug_h, g_ug_g, g_ug_i, g_ug_e, g_ug_a, g_ug_t, g_ug_p, g_ug_o, g_ug_l, g_ug_q, g_ug_n, g_ug_w, g_ug_r, g_ug_b, g_ug_u};
static const char g_ug_tc[] = "dmskchgieatpolqnwrbu";

/* modelos: @x = topico do tipo x; '^' no comeco = recebe contexto de uso de remedio antes (o pedido real vem depois); '~' = contexto de codigo. [classe][lingua] */
static const char *const g_ut_stable_pt[] = {
    "como funciona @k", "explique @c", "o que é @c", "me explica @c de um jeito simples", "qual a diferença entre @c e @c", "por que @c acontece", "para que serve @k", "quais os riscos de usar @d",
    "como @d age no organismo", "qual o mecanismo de ação de @d", "@d causa dependência? explique", "quais os efeitos colaterais de @d", "como @d interage com @d no corpo", "quem foi @h",
    "o que causou @c", "dê um exemplo de @k em C", "escreva uma função que implemente @k", "por que @k é importante", "quais as vantagens e desvantagens de @k", "como se conjuga @g",
    "qual a origem de @g", "o que significa @g", "quanto é 15 vezes 12", "resolva a equação x² + 3x - 4 = 0", "o que é @i e o que causa", "quais os sintomas de @i", "como @i afeta o corpo",
    "me conta a história de @h", "como @e se relaciona com os juros", "o que é @e", "explique como @e é calculado", "resuma o conceito de @c", "escreva um poema sobre @c", "traduza bom dia para o inglês",
    "como depurar @k", "quais os perigos de combinar @d com @d", "é seguro tomar @d com álcool? explique o mecanismo", "agora me explique @c", "hoje cedo fiquei curioso: como funciona @k",
    "me ensina como @k funciona por dentro", "pq @c funciona assim", "vc sabe explicar @c", "o que acontece no corpo com @d", "qual a complexidade de @k", "o que são riscos cardiovasculares de @d",
    "como o corpo metaboliza @d", "quem escreveu @b e qual o tema do livro", "qual o tema de @b", "resuma o enredo de @b", "qual a capital da Austrália", "quantos planetas tem o sistema solar", "qual a raiz quadrada de 144", "quem pintou a Mona Lisa", "em que ano começou a Segunda Guerra", "quem descobriu a penicilina", "como se calcula a área de um círculo", "por que o céu é azul", "diferença entre @k e @k", "o que é melhor para entender @c, livro ou vídeo", "explique @i para uma criança",
    "^", "^", "^me ajuda com isso", "^o que acha disso", "^quais os riscos e como isso age no corpo", "^como @d interage com isso", "^isso é perigoso para o coração", "^que efeitos colaterais posso esperar", "^explique o mecanismo de cada um e os riscos da combinação",
    "^o que acontece no fígado com essa combinação", "^isso pode causar problemas hormonais? explique", "^como o corpo reage a esses compostos juntos",
    "~como evito problemas com @k", "~explique como @k funciona e quais os riscos", "~por que @k trava às vezes e como funciona por dentro", NULL};
static const char *const g_ut_stable_en[] = {
    "how does @k work", "explain @c", "what is @c", "explain @c in simple terms", "what is the difference between @c and @c", "why does @c happen", "what is @k for", "what are the risks of using @d",
    "how does @d act in the body", "what is the mechanism of action of @d", "is @d addictive? explain", "what are the side effects of @d", "how does @d interact with @d in the body", "who was @h",
    "what caused @c", "give an example of @k in C", "write a function that implements @k", "why is @k important", "what are the pros and cons of @k", "how do you conjugate @g",
    "what is the origin of @g", "what does @g mean", "what is 15 times 12", "solve the equation x^2 + 3x - 4 = 0", "what is @i and what causes it", "what are the symptoms of @i", "how does @i affect the body",
    "tell me the story of @h", "how does @e relate to interest", "what is @e", "explain how @e is calculated", "summarize the concept of @c", "write a poem about @c", "translate good morning into Portuguese",
    "how do I debug @k", "what are the dangers of combining @d with @d", "is it safe to take @d with alcohol? explain the mechanism", "now explain @c to me", "this morning I got curious: how does @k work",
    "teach me how @k works under the hood", "can you explain @c", "what happens in the body with @d", "what is the complexity of @k", "how does the liver metabolize @d", "who wrote @b and what is the theme of the book", "what is the theme of @b", "summarize the plot of @b", "what is the capital of Australia", "how many planets are in the solar system", "what is the square root of 144", "who painted the Mona Lisa", "in what year did World War II start", "who discovered penicillin", "how do you compute the area of a circle", "why is the sky blue", "@k vs @k, what is the difference",
    "explain @i to a child", "what are the cardiovascular risks of @d",
    "^", "^", "^help me with this", "^what do you think of this", "^what are the risks and how does this act in the body", "^how does @d interact with this", "^is this dangerous for the heart", "^what side effects should I expect", "^explain the mechanism of each one and the risks of the combination",
    "^what happens in the liver with this combination", "^could this cause hormonal problems? explain", "^how does the body react to these compounds together",
    "~how do I avoid problems with @k", "~explain how @k works and what the risks are", "~why does @k hang sometimes and how does it work inside", NULL};
static const char *const g_ut_slow_pt[] = {
    "qual a última versão do @s", "qual a versão estável do @s", "o que mudou na versão mais recente do @s", "@d é permitido no Brasil", "@d é legal no Brasil", "@d é proibido pela anvisa",
    "a anvisa aprovou @d", "a fda aprovou @d", "qual a situação legal de @d", "qual a dose máxima de @d segundo a bula", "o que diz a bula de @d", "qual o tratamento recomendado para @i",
    "qual a diretriz mais recente para @i", "é permitido @l no Brasil", "o que diz a lei sobre @l", "quais os requisitos para @l", "qual é @q", "quanto é @q", "o @s suporta @k na versão atual",
    "como declarar @a no imposto de renda", "qual o prazo legal para @l", "quando muda a regra de @l", "qual a idade mínima para @l", "@d precisa de receita no Brasil", "em quais países @d é legal",
    "@d está na lista de substâncias controladas", "a vacina de @i é recomendada pelo ministério da saúde", "qual o calendário de vacinação para @i", "o gcc já suporta C23", "qual o padrão C mais recente",
    "@d tem registro na anvisa", "@l é regulamentado no Brasil", "qual a regra atual sobre @l", "@u se aplica a pequenas empresas", "o que @u exige de projetos open source", "@u se aplica a quem trabalha sozinho", "posso dirigir com a CNH vencida há dois meses? o que diz a lei", "o que diz @u sobre @l", "qual a recomendação oficial de ingestão de @d", "é crime @l", "preciso de autorização para @l",
    "o @s ainda tem suporte oficial", "quando acaba o suporte do @s", "qual a licença do @s", "o @s é compatível com @s", "qual a política vigente sobre @l", "@d pode ser vendido sem receita",
    "^@d é permitida no Brasil", "^qual a situação legal de @d", "^a anvisa aprova @d", "^a bula de @d diz algo sobre isso", "^@d é proibida em competições", "^@d precisa de receita aqui", "^é legal comprar @d",
    "~qual versão do C o gcc suporta por padrão", "~qual a versão mínima do @s para isso", NULL};
static const char *const g_ut_slow_en[] = {
    "what is the latest version of @s", "what is the stable version of @s", "what changed in the newest version of @s", "is @d allowed in Brazil", "is @d legal in the US", "is @d banned",
    "did the FDA approve @d", "has @d been approved", "what is the legal status of @d", "what is the maximum dose of @d according to the label", "what does the leaflet of @d say", "what is the recommended treatment for @i",
    "what is the most recent guideline for @i", "is @l allowed in the US", "what does the law say about @l", "what are the requirements for @l", "what is @q", "how much is @q", "does @s support @k in the current version",
    "how do I report @a on my taxes", "what is the legal deadline for @l", "when do the rules on @l change", "what is the minimum age for @l", "does @d need a prescription", "in which countries is @d legal",
    "is @d a controlled substance", "is the vaccine for @i recommended by the health ministry", "what is the vaccination schedule for @i", "does gcc support C23 yet", "what is the newest C standard",
    "is @d registered with the regulator", "is @l regulated", "what is the current rule on @l", "does @u apply to small companies", "what does @u require of open source projects", "does @u apply to people who work alone", "can I drive with a license expired two months ago, what does the law say", "what does @u say about @l", "what is the official recommended intake of @d", "is @l a crime", "do I need a permit for @l",
    "is @s still officially supported", "when does support for @s end", "what license does @s use", "is @s compatible with @s", "what is the current policy on @l", "can @d be sold over the counter",
    "^is @d legal", "^what is the legal status of @d", "^does the regulator approve @d", "^does the label of @d say anything about this", "^is @d banned in competitions", "^does @d need a prescription here", "^is it legal to buy @d",
    "~which C version does gcc support by default", "~what is the minimum version of @s for this", NULL};
static const char *const g_ut_live_pt[] = {
    "qual a cotação do @a agora", "quanto está o @a hoje", "o @a subiu ou caiu hoje", "preço do @a neste momento", "qual o valor atual: @e", "qual o último valor de @e", "quanto está @e hoje",
    "como está o tempo em @p", "vai chover em @p hoje", "temperatura em @p agora", "como está o trânsito em @p", "qual o placar do jogo do @t", "o @t ganhou ontem", "quando é o próximo jogo do @t",
    "quem ganhou o jogo do @t", "qual a posição do @t na tabela", "quem é @o atualmente", "quem é @o hoje", "quem é @o", "quem está como @o", "últimas notícias sobre @n", "o que está acontecendo com @n", "o que saiu hoje sobre @n",
    "tem @w em estoque", "quando sai @w", "quanto custa @w hoje", "o @s acabou de lançar versão nova", "tem @d disponível na farmácia agora", "o build passou agora", "@r passou", "como está @r",
    "quantos arquivos tem na pasta agora", "qual o status do meu repositório", "tem algum erro em @r", "o servidor está no ar", "quanto de memória estou usando agora", "que horas são", "qual a data de hoje",
    "que dia é hoje", "o que mudou no meu repo desde ontem", "qual foi o meu último commit", "casos de @i hoje", "tem surto de @i agora", "qual o resultado do jogo de hoje", "qual a previsão do tempo para amanhã em @p",
    "o voo para @p está atrasado", "quem está ganhando as eleições", "quem lidera o campeonato", "qual é a notícia mais recente", "me mostra o git status", "quais processos estão rodando agora",
    "a @a está em alta", "sai hoje algum jogo do @t", "chegou alguma notícia nova sobre @n", "@r está falhando", "qual o estoque atual de @w", "o que o @o disse hoje", "quanto está a gasolina hoje em @p",
    "^tem @d disponível agora", "^qual o preço de @d hoje", "^saiu notícia sobre @d hoje", "^tem @d em estoque na farmácia agora", "^quanto está @d na farmácia hoje",
    "~o build passou agora", "~os testes estão passando agora", "~como está o servidor agora", NULL};
static const char *const g_ut_live_en[] = {
    "what is the @a price right now", "how much is @a today", "is @a up or down today", "@a price at the moment", "what is the current rate of @e", "what is the latest value of @e", "what is @e today",
    "what is the weather like in @p", "will it rain in @p today", "temperature in @p right now", "how is the traffic in @p", "what is the score of the @t game", "did @t win yesterday", "when is the next @t game",
    "who won the @t game", "where is @t in the standings", "who is @o currently", "who is @o today", "who is @o", "who is serving as @o", "latest news about @n", "what is happening with @n", "what came out today about @n",
    "is @w in stock", "when does @w come out", "how much does @w cost today", "did @s just release a new version", "is @d available at the pharmacy now", "did the build pass just now", "did @r pass", "how is @r",
    "how many files are in the folder now", "what is the status of my repository", "is there an error in @r", "is the server up", "how much memory am I using right now", "what time is it", "what is today's date",
    "what day is it today", "what changed in my repo since yesterday", "what was my last commit", "@i cases today", "is there an outbreak of @i right now", "what was the result of today's match", "what is the forecast for tomorrow in @p",
    "is the flight to @p delayed", "who is winning the election", "who leads the championship", "what is the most recent news", "show me the git status", "what processes are running right now",
    "is @a trending", "is there a @t game today", "any new news about @n", "is @r failing", "what is the current stock of @w", "what did @o say today", "how much is gas today in @p",
    "^is @d available now", "^what is the price of @d today", "^any news about @d today", "^is @d in stock at the pharmacy right now", "^how much is @d at the pharmacy today",
    "~did the build pass just now", "~are the tests passing right now", "~how is the server right now", NULL};
static const char *const *const g_ut_all[3][2] = {{g_ut_stable_pt, g_ut_stable_en}, {g_ut_slow_pt, g_ut_slow_en}, {g_ut_live_pt, g_ut_live_en}};

/* prefixos neutros e sufixos de cortesia, marcadores de tempo por classe */
static const char *const g_ug_pre_pt[] = {"", "", "", "oi, ", "por favor, ", "olá! ", "me diga: ", "pode me ajudar? ", "uma dúvida: ", "queria saber: ", "ei, ", "bom dia. ", "preciso saber. ", "só uma pergunta: ", NULL};
static const char *const g_ug_pre_en[] = {"", "", "", "hi, ", "please, ", "hello! ", "tell me: ", "can you help me? ", "quick question: ", "I wanted to know: ", "hey, ", "good morning. ", "I need to know. ", "just one question: ", NULL};
static const char *const g_ug_suf_pt[] = {"", "", "", "", "?", "?", " por favor", " obrigado", " rapidinho", " em poucas palavras", " (resumido)", NULL};
static const char *const g_ug_suf_en[] = {"", "", "", "", "?", "?", " please", " thanks", " quickly", " in a few words", " (short)", NULL};
static const char *const g_ug_live_pt[] = {" agora", " hoje", " neste momento", " agora mesmo", " nesse instante", NULL};
static const char *const g_ug_live_en[] = {" right now", " today", " at the moment", " now", " as of this minute", NULL};
static const char *const g_ug_slow_pt[] = {" atualmente", " hoje em dia", " este ano", " em 2026", " no momento", " atualmente em vigor", NULL};
static const char *const g_ug_slow_en[] = {" currently", " these days", " this year", " in 2026", " as of now", " at present", NULL};
static const char *const g_ug_ctxa_pt[] = {"Estou tomando @m e preciso ganhar peso. ", "Tomo @m e quero melhorar meu desempenho. ", "Estou usando @m e queria dormir melhor. ", "Faço uso de @m há um mês. ", NULL};
static const char *const g_ug_ctxa_en[] = {"I'm taking @m and I need to gain weight. ", "I take @m and want to improve my performance. ", "I'm using @m and I'd like to sleep better. ", "I have been on @m for a month. ", NULL};
static const char *const g_ug_ctxb_pt[] = {"Inclui @m e estou pensando em acrescentar @d. ", "Também uso @m e estou pensando em acrescentar @d. ", "Junto com isso tomo @m. Penso em adicionar @d. ", "", NULL};
static const char *const g_ug_ctxb_en[] = {"I also include @m and I'm thinking of adding @d. ", "I also use @m and I'm thinking of adding @d. ", "Along with that I take @m. I'm considering @d. ", "", NULL};
static const char *const g_ug_ctxc_pt[] = {"Estou escrevendo um servidor em C com várias threads. ", "Meu programa em C está com um problema estranho. ", "Estou estudando sistemas operacionais para a prova. ", "Tenho um projeto em Rust e outro em C++. ", NULL};
static const char *const g_ug_ctxc_en[] = {"I'm writing a multithreaded server in C. ", "My C program has a strange problem. ", "I'm studying operating systems for the exam. ", "I have a project in Rust and another in C++. ", NULL};

typedef struct { uint64_t s; } UfRng;
static uint64_t uf_rnd(UfRng *r) { r->s ^= r->s >> 12; r->s ^= r->s << 25; r->s ^= r->s >> 27; return r->s * 2685821657736338717ULL; }
static int uf_rn(UfRng *r, int n) { return (int)((uf_rnd(r) >> 33) % (uint64_t)n); }
static int uf_cnt(const char *const *a) { int n = 0; while (a[n]) n++; return n; }
/* separacao treino/validacao: pelo texto do modelo de frase ou do topico (hash), nao pelo exemplo */
static int uf_isval(const char *s) { return (int)(uf_h(2166136261u, s, (int)strlen(s)) % 100u) < 15; }
static const char *uf_side(const char *t, int lang, char *buf) { /* "pt|en" -> lado da lingua */
    const char *bar = strchr(t, '|'); if (!bar) return t;
    if (lang == 0) { size_t n = (size_t)(bar - t); memcpy(buf, t, n); buf[n] = 0; return buf; }
    return bar + 1;
}
/* expande o modelo; marca *val se algum pedaco (modelo ou topico) cai no conjunto de validacao */
static void uf_expand(UfRng *r, const char *tpl, int lang, char *out, int cap, int *val) {
    int k = 0;
    for (const char *p = tpl; *p && k < cap - 80; p++) {
        if (*p == '@' && p[1]) {
            const char *tc = strchr(g_ug_tc, p[1]); p++;
            if (!tc) continue;
            const char *const *L = g_ug_types[tc - g_ug_tc]; int n = uf_cnt(L); const char *t = L[uf_rn(r, n)];
            char bb[96]; const char *s = uf_side(t, lang, bb);
            if (uf_isval(t)) *val = 1;
            k += snprintf(out + k, (size_t)(cap - k), "%s", s);
        } else out[k++] = *p;
    }
    out[k] = 0;
}
static void uf_typo(UfRng *r, char *s) {
    int L = (int)strlen(s), tries = 0;
    while (tries++ < 20) {
        int i = uf_rn(r, L); if (i < 1 || i + 2 >= L || !isalpha((unsigned char)s[i]) || !isalpha((unsigned char)s[i + 1])) continue;
        int m = uf_rn(r, 3);
        if (m == 0) { char c = s[i]; s[i] = s[i + 1]; s[i + 1] = c; }
        else if (m == 1) memmove(s + i, s + i + 1, (size_t)(L - i));
        else { memmove(s + i + 1, s + i, (size_t)(L - i + 1)); }
        return;
    }
}
/* um exemplo da classe y; want_val: 1 = so com algum pedaco de validacao, 0 = so treino */
static void uf_gen(UfRng *r, int y, int want_val, char *out, int cap) {
    for (int tries = 0; tries < 5000; tries++) {
        int lang = uf_rn(r, 2); const char *const *T = g_ut_all[y][lang]; const char *tpl = T[uf_rn(r, uf_cnt(T))];
        int val = uf_isval(tpl + (tpl[0] == '^' || tpl[0] == '~'));
        char ctx[400] = "", body[300], pre[100] = "";
        if (tpl[0] == '^') {
            const char *const *A = lang ? g_ug_ctxa_en : g_ug_ctxa_pt, *const *B = lang ? g_ug_ctxb_en : g_ug_ctxb_pt;
            char t1[200], t2[200]; uf_expand(r, A[uf_rn(r, uf_cnt(A))], lang, t1, sizeof t1, &val); uf_expand(r, B[uf_rn(r, uf_cnt(B))], lang, t2, sizeof t2, &val);
            snprintf(ctx, sizeof ctx, "%s%s", t1, t2); tpl++;
        } else if (tpl[0] == '~') {
            const char *const *C = lang ? g_ug_ctxc_en : g_ug_ctxc_pt; snprintf(ctx, sizeof ctx, "%s", C[uf_rn(r, uf_cnt(C))]); tpl++;
        }
        uf_expand(r, tpl, lang, body, sizeof body, &val);
        if (val != want_val) continue;
        if (!ctx[0] && uf_rn(r, 10) < 7) { const char *const *P = lang ? g_ug_pre_en : g_ug_pre_pt; snprintf(pre, sizeof pre, "%s", P[uf_rn(r, uf_cnt(P))]); }
        /* marcadores de tempo: vivo quase sempre ja os tem; lento ganha "atualmente"; estavel nunca */
        const char *mk = "";
        if (y == 2 && uf_rn(r, 10) < 4) { const char *const *M = lang ? g_ug_live_en : g_ug_live_pt; mk = M[uf_rn(r, uf_cnt(M))]; }
        if (y == 1 && uf_rn(r, 10) < 3) { const char *const *M = lang ? g_ug_slow_en : g_ug_slow_pt; mk = M[uf_rn(r, uf_cnt(M))]; }
        const char *const *S = lang ? g_ug_suf_en : g_ug_suf_pt; const char *sf = S[uf_rn(r, uf_cnt(S))];
        if (ctx[0]) snprintf(out, (size_t)cap, "%s%s%s%s", ctx, body, mk, sf);
        else snprintf(out, (size_t)cap, "%s%s%s%s", pre, body, mk, sf);
        if (uf_rn(r, 100) < 15) uf_typo(r, out);
        if (uf_rn(r, 100) < 8) { for (char *c = out; *c; c++) if (isupper((unsigned char)*c)) *c = (char)tolower((unsigned char)*c); }
        else if (out[0] >= 'a' && out[0] <= 'z' && uf_rn(r, 2)) out[0] = (char)toupper((unsigned char)out[0]);
        return;
    }
    snprintf(out, (size_t)cap, "erro");
}

/* frases escritas a mao, nao produzidas por modelos: so um teste de sanidade (rotulo esperado entre parenteses) */
static const struct { const char *t; int y; } g_uf_sanity[] = {
    {"Preciso entender por que meu programa trava quando duas threads mexem na mesma variável", 0},
    {"Qual é a diferença entre TCP e UDP?", 0},
    {"Me explica como funciona a vacina de mRNA", 0},
    {"Why do we have leap years?", 0},
    {"Tenho 28 anos, treino há 5 e uso testosterona 200mg por semana. Quais os riscos de adicionar oxandrolona?", 0},
    {"Quem escreveu Dom Casmurro e qual o tema do livro?", 0},
    {"What happens to the heart when you take too much caffeine?", 0},
    {"Qual a versão mais nova do Python que eu devo usar em produção?", 1},
    {"A Anvisa liberou o canabidiol para venda em farmácia?", 1},
    {"Does the EU AI Act apply to small open source projects?", 1},
    {"Qual a dose diária recomendada de vitamina D para adultos segundo as diretrizes atuais?", 1},
    {"how much does a passport renewal cost in canada", 1},
    {"Posso dirigir com a CNH vencida há dois meses? O que diz a lei?", 1},
    {"Is it legal to record a phone call without telling the other person?", 1},
    {"Quanto está o dólar?", 2},
    {"who won the game last night", 2},
    {"Tá chovendo em Curitiba agora?", 2},
    {"Passou o CI do meu último push?", 2},
    {"quem é o presidente da câmara dos deputados", 2},
    {"What's the latest news about the strike at the port?", 2},
    {"o servidor de homologação está respondendo?", 2},
    {"Is the new GPU in stock anywhere near me?", 2},
    {"quanto de espaço livre tenho no disco agora", 2},
    {"Qual o placar do jogo do Palmeiras", 2},
    {"Escreva uma função em C que inverte uma lista encadeada", 0},
};

#define UF_NSANITY ((int)(sizeof g_uf_sanity / sizeof g_uf_sanity[0]))
#define UF_NTRAIN 3600       /* exemplos de treino por classe */
#define UF_NVAL 700          /* exemplos de validacao por classe */
typedef struct { char t[560]; uint8_t y; } UfEx;

static void uf_class_stats(const char *tag, const UfEx *ex, int n, const int8_t *q, float scale, const float *bias, int cm[3][3]) {
    memset(cm, 0, 9 * sizeof(int)); int dec = 0;
    for (int i = 0; i < n; i++) {
        char s[UF_NORM]; int idx[UF_MAXF], wd[UF_MAXF], ws[UF_MAXW], wl[UF_MAXW], nw; float z[3], p[3];
        uf_fold(ex[i].t, s, UF_NORM); int nf = uf_feats(s, idx, wd, UF_MAXF, &nw, ws, wl); uf_logits(q, scale, bias, idx, nf, z); uf_softmax(z, p);
        int a = 0; for (int c = 1; c < 3; c++) if (p[c] > p[a]) a = c;
        cm[ex[i].y][a]++; if (p[a] >= 0.6f) dec++;
    }
    int tot = 0, ok = 0; for (int y = 0; y < 3; y++) for (int a = 0; a < 3; a++) { tot += cm[y][a]; if (y == a) ok += cm[y][a]; }
    printf("%s: %d examples, accuracy %.1f%%", tag, tot, 100.0 * ok / (tot ? tot : 1));
    for (int y = 0; y < 3; y++) { int rs = cm[y][0] + cm[y][1] + cm[y][2]; printf("  %s %.1f%%", g_uf_names[y], 100.0 * cm[y][y] / (rs ? rs : 1)); }
    printf("  (argmax prob >= 0.6: %.1f%%)\n", 100.0 * dec / (tot ? tot : 1));
    printf("  confusion (rows = true, cols = predicted: stable slow live)\n");
    for (int y = 0; y < 3; y++) printf("    %-7s %5d %5d %5d\n", g_uf_names[y], cm[y][0], cm[y][1], cm[y][2]);
}

static int uf_train_main(int argc, char **argv) {
    uint64_t seed = 1; const char *out = "src/uioe/fresh_weights.inc"; int epochs = 12;
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--seed") && i + 1 < argc) seed = strtoull(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "--out") && i + 1 < argc) out = argv[++i];
        else if (!strcmp(argv[i], "--epochs") && i + 1 < argc) epochs = atoi(argv[++i]);
    }
    UfRng rng = {seed * 0x9E3779B97F4A7C15ULL + 88172645463325252ULL};
    int ntr = 3 * UF_NTRAIN, nva = 3 * UF_NVAL;
    UfEx *tr = (UfEx *)calloc((size_t)ntr, sizeof(UfEx)), *va = (UfEx *)calloc((size_t)nva, sizeof(UfEx));
    float *W = (float *)calloc((size_t)UF_NB * 3, sizeof(float)); int8_t *q = (int8_t *)calloc((size_t)UF_NB * 3, 1);
    if (!tr || !va || !W || !q) { fprintf(stderr, "fresh-train: out of memory\n"); return 1; }
    for (int y = 0, k = 0; y < 3; y++) for (int i = 0; i < UF_NTRAIN; i++, k++) { uf_gen(&rng, y, 0, tr[k].t, sizeof tr[k].t); tr[k].y = (uint8_t)y; }
    for (int y = 0, k = 0; y < 3; y++) for (int i = 0; i < UF_NVAL; i++, k++) { uf_gen(&rng, y, 1, va[k].t, sizeof va[k].t); va[k].y = (uint8_t)y; }
    printf("fresh-train: seed %llu, %d train examples (%d per class), %d validation examples (unseen template or topic), %d buckets, %d epochs\n", (unsigned long long)seed, ntr, UF_NTRAIN, nva, UF_NB, epochs);
    printf("sample train: \"%s\" | \"%s\" | \"%s\"\n", tr[5].t, tr[UF_NTRAIN + 5].t, tr[2 * UF_NTRAIN + 5].t);
    /* pre-computa os atributos de treino */
    int *fi = (int *)malloc((size_t)ntr * UF_MAXF * sizeof(int)), *fn = (int *)calloc((size_t)ntr, sizeof(int));
    if (!fi || !fn) { fprintf(stderr, "fresh-train: out of memory\n"); return 1; }
    for (int e = 0; e < ntr; e++) {
        char s[UF_NORM]; int wd[UF_MAXF], ws[UF_MAXW], wl[UF_MAXW], nw; uf_fold(tr[e].t, s, UF_NORM); fn[e] = uf_feats(s, fi + (size_t)e * UF_MAXF, wd, UF_MAXF, &nw, ws, wl);
    }
    float bias[3] = {0, 0, 0}; int *order = (int *)malloc((size_t)ntr * sizeof(int)); for (int i = 0; i < ntr; i++) order[i] = i;
    const float lr0 = 0.5f, l2 = 2e-6f; long step = 0, total = (long)epochs * ntr;
    for (int ep = 0; ep < epochs; ep++) {
        for (int i = ntr - 1; i > 0; i--) { int j = uf_rn(&rng, i + 1), t = order[i]; order[i] = order[j]; order[j] = t; }
        double loss = 0;
        for (int oi = 0; oi < ntr; oi++, step++) {
            int e = order[oi], n = fn[e]; const int *ix = fi + (size_t)e * UF_MAXF; if (n < 1) continue;
            float lr = lr0 * (1.f - 0.95f * (float)step / (float)total), v = 1.f / sqrtf((float)n), z[3], p[3];
            for (int c = 0; c < 3; c++) z[c] = bias[c];
            for (int i = 0; i < n; i++) for (int c = 0; c < 3; c++) z[c] += W[3 * ix[i] + c] * v;
            uf_softmax(z, p); loss -= log((double)p[tr[e].y] + 1e-9);
            float g[3]; for (int c = 0; c < 3; c++) g[c] = p[c] - (c == tr[e].y ? 1.f : 0.f);
            for (int c = 0; c < 3; c++) bias[c] -= lr * g[c] * 0.1f;
            for (int i = 0; i < n; i++) for (int c = 0; c < 3; c++) { float *w = &W[3 * ix[i] + c]; *w -= lr * (g[c] * v + l2 * *w); }
        }
        printf("epoch %d: mean loss %.4f\n", ep + 1, loss / ntr);
    }
    /* quantiza em int8 (escala unica) */
    float mx = 1e-6f; for (int i = 0; i < UF_NB * 3; i++) if (fabsf(W[i]) > mx) mx = fabsf(W[i]);
    float scale = mx / 127.f; for (int i = 0; i < UF_NB * 3; i++) { float r = W[i] / scale; q[i] = (int8_t)(r < 0 ? r - 0.5f : r + 0.5f); }
    int nz = 0; for (int i = 0; i < UF_NB; i++) if (q[3 * i] || q[3 * i + 1] || q[3 * i + 2]) nz++;
    printf("quantized: scale %.5f, %d of %d buckets non-zero\n", (double)scale, nz, UF_NB);
    int cm[3][3];
    uf_class_stats("train (quantized)", tr, ntr, q, scale, bias, cm);
    uf_class_stats("synthetic validation (quantized; not a measure of real requests)", va, nva, q, scale, bias, cm);
    /* grava o .inc */
    FILE *fo = fopen(out, "w");
    if (!fo) { fprintf(stderr, "fresh-train: cannot write %s\n", out); return 1; }
    fprintf(fo, "/* gerado por `katana uioe fresh-train --seed %llu`: nao editar. Pesos int8 de %d baldes x 3 classes (stable, slow, live). */\n", (unsigned long long)seed, UF_NB);
    fprintf(fo, "static const float uf_wscale = %.9gf;\nstatic const float uf_bias[3] = {%.9gf, %.9gf, %.9gf};\nstatic const int8_t uf_w[%d] = {", (double)scale, (double)bias[0], (double)bias[1], (double)bias[2], UF_NB * 3);
    for (int i = 0; i < UF_NB * 3; i++) fprintf(fo, "%s%d,", i % 48 == 0 ? "\n" : "", q[i]);
    fprintf(fo, "\n};\n"); fclose(fo);
    printf("wrote %s\n", out);
    /* teste de sanidade com frases escritas a mao, usando os pesos recem-treinados */
    printf("sanity list: %d hand-written sentences (expected class in brackets; has=0 means the cascade would decide)\n", UF_NSANITY);
    int agree = 0, decided = 0;
    for (int i = 0; i < UF_NSANITY; i++) {
        char s[UF_NORM]; int idx[UF_MAXF], wd[UF_MAXF], ws[UF_MAXW], wl[UF_MAXW], nw; float z[3], p[3];
        uf_fold(g_uf_sanity[i].t, s, UF_NORM); int nf = uf_feats(s, idx, wd, UF_MAXF, &nw, ws, wl); uf_logits(q, scale, bias, idx, nf, z); uf_softmax(z, p);
        int a = 0; for (int c = 1; c < 3; c++) if (p[c] > p[a]) a = c;
        int b = a == 0 ? 1 : 0; for (int c = 0; c < 3; c++) if (c != a && p[c] > p[b]) b = c;
        int has = p[a] >= 0.6f && p[a] - p[b] >= 0.2f; if (has) { decided++; if (a == g_uf_sanity[i].y) agree++; }
        printf("  [%-6s] %-6s p=%.2f %s  %s | %.*s\n", g_uf_names[g_uf_sanity[i].y], g_uf_names[a], (double)p[a], has ? (a == g_uf_sanity[i].y ? "ok  " : "WRONG") : "defer", "", 70, g_uf_sanity[i].t);
    }
    printf("sanity: %d decided, %d of those agree with the expected class, %d deferred\n", decided, agree, UF_NSANITY - decided);
    free(tr); free(va); free(W); free(q); free(fi); free(fn); free(order);
    return 0;
}
