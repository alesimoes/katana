/* ---------- uioe/fresh_embed.c: atualidade por protipos de embedding (so com o embedder ligado) ----------
 * Detector 3 da cascata. Compara o pedido com frases-modelo rotuladas (STABLE / SLOW / LIVE) pelo cosseno dos vetores do embedder
 * local (embsvc.c: es_vec, cache em disco por conteudo). So age se o embedder JA esta carregado: nunca carrega modelo aqui, e o
 * trabalho de calcular os vetores dos protipos e fatiado (UF_BUILD_MS por chamada); enquanto faltar protipo devolve has=0.
 * Por classe: media dos 3 maiores cossenos; decide so com piso de similaridade e folga sobre a segunda classe. */

#define UF_PER_CLASS   24        /* frases por classe na tabela */
#define UF_TOPK        3         /* quantos protipos mais proximos entram na media da classe */
#define UF_MIN_SIM     0.45f     /* piso: media top-3 da melhor classe abaixo disso = pedido longe de todos os protipos */
#define UF_MIN_MARGIN  0.04f     /* folga minima entre a melhor e a segunda classe para has=1 */
#define UF_CONF_FULL   0.15f     /* folga que vale conf 100 (linear de 0 ate aqui) */
#define UF_BUILD_MS    120.0     /* tempo maximo por chamada gastando em calcular vetores de protipos ainda sem cache */
#define UF_MAXTEXT     600       /* o pedido e cortado aqui antes de virar vetor */
#define UF_TITLE       "freshness"

static const char *const UF_PROTO[3][UF_PER_CLASS] = {
    { /* UF_STABLE: o modelo sozinho responde */
        "Como funciona a fotossintese?",
        "Explique o mecanismo de acao da metformina.",
        "Quais sao os riscos de misturar alcool com benzodiazepinicos?",
        "Qual a diferenca entre um processo e uma thread?",
        "Prove que a raiz quadrada de 2 e irracional.",
        "Por que o ceu e azul?",
        "Quem foi o imperador Napoleao e o que ele fez?",
        "O que e recursao e quando devo usar?",
        "Como o ibuprofeno reduz a inflamacao e quais efeitos adversos ele pode causar?",
        "Explique o que e uma hash table e a complexidade de busca.",
        "Resuma as causas da Primeira Guerra Mundial.",
        "Qual a diferenca entre mitose e meiose?",
        "Como funciona o protocolo TCP e o handshake de tres vias?",
        "Calcule a derivada de x ao cubo vezes seno de x.",
        "What is the difference between a mutex and a semaphore?",
        "Explain how a transformer neural network works.",
        "How does the immune system recognize a virus?",
        "What are the risks of taking too much acetaminophen?",
        "Why did the Roman Empire fall?",
        "Explain the concept of entropy in thermodynamics.",
        "What does the garbage collector do in a managed language?",
        "How do antibiotics kill bacteria but not human cells?",
        "Write a function that reverses a linked list and explain it.",
        "What is the Pythagorean theorem and how is it proved?",
    },
    { /* UF_SLOW: muda devagar (diretrizes, leis, status de aprovacao, versoes, bulas) */
        "Qual a dose recomendada pela diretriz atual para hipertensao?",
        "Esse medicamento e aprovado pela Anvisa para uso em criancas?",
        "O que diz a bula atual do paracetamol sobre a dose maxima diaria?",
        "Qual a aliquota atual do imposto de renda para pessoa fisica?",
        "A lei permite que eu grave uma conversa sem avisar a outra pessoa?",
        "Qual o salario minimo vigente no Brasil?",
        "Quais sao as recomendacoes atuais de vacinacao para adultos?",
        "A vacina contra a dengue ja foi aprovada no pais?",
        "Qual a versao estavel do Python recomendada para producao?",
        "Quais os requisitos atuais para tirar visto de turista para Portugal?",
        "O que a legislacao atual diz sobre trabalho remoto?",
        "Essa substancia e considerada legal ou controlada hoje?",
        "What do the current guidelines recommend for cholesterol screening?",
        "Is this drug approved by the FDA for pregnant women?",
        "What does the current prescribing information say about the maximum dose?",
        "What are the current tax brackets for a single filer?",
        "Is it legal to record a phone call without consent?",
        "Which version of Node.js is the current long term support release?",
        "What is the current minimum wage law in my country?",
        "Which vaccines are currently recommended for travelers to Africa?",
        "Does the latest edition of the standard still require this safety check?",
        "Is cannabis still illegal there or was it legalized?",
        "What are the current visa requirements for a US citizen visiting Japan?",
        "Qual o padrao atual recomendado para armazenar senhas com seguranca?",
    },
    { /* UF_LIVE: precisa de fonte ao vivo */
        "Qual a cotacao do dolar agora?",
        "Quais sao as noticias de hoje?",
        "Quanto ficou o jogo do Flamengo ontem a noite?",
        "Vai chover amanha em Sao Paulo?",
        "Qual e a previsao do tempo para hoje?",
        "O build passou agora?",
        "Quem e o presidente do Brasil neste momento?",
        "Qual a ultima versao do Node que acabou de sair?",
        "Quanto esta o bitcoin neste instante?",
        "Tem ingresso disponivel para o show de sabado?",
        "O que mudou no meu repositorio desde o ultimo commit?",
        "Quanto espaco livre ainda tem no meu disco?",
        "What is the weather like right now in London?",
        "What is the latest news about the election?",
        "What is the current price of Tesla stock?",
        "Who won the match last night and what was the score?",
        "What is the newest release of the Linux kernel today?",
        "Is the website down right now?",
        "Is the product in stock at the store near me?",
        "Who is the current prime minister of the United Kingdom?",
        "Did the tests pass on my branch after the last push?",
        "What processes are running on my machine at this moment?",
        "Qual o resultado da loteria de ontem?",
        "Me diga o que esta acontecendo agora no mercado de acoes.",
    },
};
static const char *const UF_CLASS_NAME[3] = { "STABLE", "SLOW", "LIVE" };

/* fonte de vetores (troca-se em teste): devolve 0 e preenche ES_DIM floats normalizados, ou -1.
 * build=0: so o que ja esta em cache/memoria; build=1: pode calcular. A real nunca carrega o modelo e nunca espera o mutex. */
typedef int (*UfVecFn)(const char *text, float *out, int build);
static int uf_vec_real(const char *text, float *out, int build) {
    if (g_es_state != 1) return -1;                              /* embedder nao esta carregado e pronto: nao mexe */
    if (pthread_mutex_trylock(&g_es_mu) != 0) return -1;         /* ocupado (pre-carga, outra busca): sem espera */
    int r = es_vec_locked(text, EMB_DOCUMENT, UF_TITLE, out, build ? 0 : 1);
    pthread_mutex_unlock(&g_es_mu);
    return r;
}
static UfVecFn g_uf_vec = uf_vec_real;
static int uf_src_ready(void) { return g_uf_vec != uf_vec_real || g_es_state == 1; }

static float g_uf_pv[3][UF_PER_CLASS][ES_DIM];                  /* vetores dos protipos (calculados sob demanda, uma vez por processo) */
static uint8_t g_uf_have[3][UF_PER_CLASS];
static int g_uf_missing = 3 * UF_PER_CLASS;                     /* protipos ainda sem vetor; 0 = tabela pronta */

/* completa os vetores que faltam; para ao estourar UF_BUILD_MS. 1 = tabela pronta */
static int uf_build(void) {
    if (g_uf_missing == 0) return 1;
    const double t0 = now_sec();
    for (int pass = 0; pass < 2 && g_uf_missing; pass++)         /* passo 0: so cache (de graca); passo 1: calcula ate o limite */
        for (int c = 0; c < 3; c++)
            for (int i = 0; i < UF_PER_CLASS; i++) {
                if (g_uf_have[c][i]) continue;
                if (pass && (now_sec() - t0) * 1000.0 > UF_BUILD_MS) return 0;
                if (g_uf_vec(UF_PROTO[c][i], g_uf_pv[c][i], pass) == 0) { g_uf_have[c][i] = 1; g_uf_missing--; }
                else if (pass && !uf_src_ready()) return 0;
            }
    return g_uf_missing == 0;
}

static float uf_dot(const float *a, const float *b) { float s = 0.0f; for (int i = 0; i < ES_DIM; i++) s += a[i] * b[i]; return s; }

/* Decisao a partir dos cossenos de todos os protipos (sim[classe][i]). Pura: testavel sem modelo. 1 = decidiu (f preenchido) */
static int ufe_decide(float sim[3][UF_PER_CLASS], UioeFresh *f) {
    float score[3]; int near[3];
    for (int c = 0; c < 3; c++) {
        float top[UF_TOPK]; int ti[UF_TOPK];
        for (int k = 0; k < UF_TOPK; k++) { top[k] = -2.0f; ti[k] = 0; }
        for (int i = 0; i < UF_PER_CLASS; i++)                   /* insercao nos UF_TOPK maiores */
            for (int k = 0; k < UF_TOPK; k++)
                if (sim[c][i] > top[k]) {
                    for (int j = UF_TOPK - 1; j > k; j--) { top[j] = top[j - 1]; ti[j] = ti[j - 1]; }
                    top[k] = sim[c][i]; ti[k] = i; break;
                }
        float s = 0.0f; for (int k = 0; k < UF_TOPK; k++) s += top[k];
        score[c] = s / UF_TOPK; near[c] = ti[0];
    }
    int b = 0; for (int c = 1; c < 3; c++) if (score[c] > score[b]) b = c;
    float second = -2.0f; for (int c = 0; c < 3; c++) if (c != b && score[c] > second) second = score[c];
    const float margin = score[b] - second;
    if (score[b] < UF_MIN_SIM || margin < UF_MIN_MARGIN) return 0;
    int conf = (int)(margin / UF_CONF_FULL * 100.0f + 0.5f);
    f->cls = (uint8_t)(b == 0 ? UF_STABLE : b == 1 ? UF_SLOW : UF_LIVE);
    f->has = 1; f->conf = conf > 100 ? 100 : conf < 1 ? 1 : conf;
    snprintf(f->why, sizeof f->why, "embed: %s sim=%.2f nearest: \"%.100s\"", UF_CLASS_NAME[b], score[b], UF_PROTO[b][near[b]]);
    return 1;
}

static int uf_embed(const char *text, UioeFresh *f) {
    f->has = 0;
    if (!text || !text[0] || !uf_src_ready()) return 0;          /* embedder desligado ou ainda nao carregado: sai na hora */
    if (!uf_build()) return 0;                                   /* tabela de protipos ainda incompleta (completa nas proximas chamadas) */
    char q[UF_MAXTEXT + 1];
    size_t n = strlen(text); if (n > UF_MAXTEXT) { n = UF_MAXTEXT; while (n > 0 && ((uint8_t)text[n] & 0xC0) == 0x80) n--; }
    memcpy(q, text, n); q[n] = 0;
    float qv[ES_DIM];
    if (g_uf_vec(q, qv, 1) != 0) return 0;
    float sim[3][UF_PER_CLASS];
    for (int c = 0; c < 3; c++) for (int i = 0; i < UF_PER_CLASS; i++) sim[c][i] = uf_dot(qv, g_uf_pv[c][i]);
    ufe_decide(sim, f);
    return 0;
}

/* Verificacao do desenvolvedor (nao e chamada em lugar nenhum): 30 frases fora da tabela, esperado x obtido, em stderr. Devolve acertos. */
__attribute__((unused)) static int uf_embed_selfcheck(void) {
    static const struct { const char *t; int want; } H[30] = {
        { "Como a insulina regula a glicose no sangue?", UF_STABLE }, { "Quais os riscos de usar omeprazol por muito tempo?", UF_STABLE },
        { "Explique o teorema de Bayes com um exemplo.", UF_STABLE }, { "What is polymorphism in object oriented programming?", UF_STABLE },
        { "How does a lithium battery store energy?", UF_STABLE }, { "Quem foi Cleopatra?", UF_STABLE },
        { "Qual a diferenca entre TCP e UDP?", UF_STABLE }, { "Why do vaccines need booster doses?", UF_STABLE },
        { "Como funciona o mecanismo de acao dos anticoagulantes?", UF_STABLE }, { "Explain big O notation.", UF_STABLE },
        { "Qual a dose maxima diaria de dipirona segundo a bula?", UF_SLOW }, { "O remedio X foi aprovado pela Anvisa?", UF_SLOW },
        { "What is the legal drinking age under current law?", UF_SLOW }, { "Which version of Java is the current LTS?", UF_SLOW },
        { "Quais as regras atuais do FGTS para saque?", UF_SLOW }, { "Is this medication approved for children in the EU?", UF_SLOW },
        { "Qual a faixa de isencao atual do imposto de renda?", UF_SLOW }, { "What do current guidelines say about blood pressure targets?", UF_SLOW },
        { "Qual o preco do euro hoje?", UF_LIVE }, { "Who won the game tonight?", UF_LIVE },
        { "Vai fazer frio hoje no Rio?", UF_LIVE }, { "Os testes da minha branch passaram?", UF_LIVE },
        { "What is the latest version of React released this week?", UF_LIVE }, { "Quem e o atual presidente da Argentina?", UF_LIVE },
        { "Is the server up right now?", UF_LIVE }, { "Quais as manchetes de agora?", UF_LIVE },
        { "What is Bitcoin trading at right now?", UF_LIVE }, { "Tem passagem disponivel para amanha?", UF_LIVE },
        { "Quantos arquivos modificados tem no meu git status?", UF_LIVE }, { "What is the score of the Lakers game?", UF_LIVE },
    };
    int ok = 0, dec = 0;
    for (int i = 0; i < 30; i++) {
        UioeFresh f; memset(&f, 0, sizeof f);
        uf_embed(H[i].t, &f);
        if (f.has) { dec++; ok += f.cls == H[i].want; }
        fprintf(stderr, "[uf] %-10s want=%-6s got=%-6s conf=%3d  %s  | %s\n", f.has ? (f.cls == H[i].want ? "ok" : "WRONG") : "no-verdict",
                UF_CLASS_NAME[H[i].want], f.has ? UF_CLASS_NAME[f.cls] : "-", f.has ? f.conf : 0, H[i].t, f.has ? f.why : "");
    }
    fprintf(stderr, "[uf] selfcheck: %d/30 with verdict, %d correct among them\n", dec, ok);
    return ok;
}
