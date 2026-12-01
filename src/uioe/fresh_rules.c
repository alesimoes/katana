/* ---------- uioe/fresh_rules.c: atualidade por regras (marcador de expressoes temporais, tipo de entidade, volatilidade do tema) ----------
 * Detector 1 da cascata. Deterministico, sem modelo, microssegundos. Veredito so nos casos certos; em duvida has=0 e devolve 0
 * (o classificador seguinte decide). Um LIVE errado manda o usuario a web por uma pergunta atemporal; um STABLE errado esconde
 * que algo mudou: por isso so se afirma com conf >= 70.
 *
 * Sinais (o texto ja chega sem acentos em a->text; as palavras casam pelo mesmo mecanismo das pistas de classify.c, uw_any):
 *   1. expressoes temporais: relativas (hoje, agora, ontem, esta semana, mes passado, today, right now, this week...), de
 *      referencia (ultimo/atual/mais recente/latest/current + um substantivo volatil perto), anos e datas (compara com o ano
 *      corrente de time(): ano atual = LIVE, ano muito antigo com pista historica ou de explicacao = STABLE);
 *   2. tipo de entidade: UK_DATE perto de hoje, numero de versao ('python 3.14', 'v2.3'), URL nao conta;
 *   3. volatilidade do tema: cotacao/preco, cargo, placar, clima, noticia, disponibilidade = LIVE; lei, aprovacao, bula, diretriz,
 *      recorde = SLOW; mecanismo, matematica, historia, linguagem, conceitos de programacao = STABLE;
 *   4. pedido sobre o proprio projeto/maquina: LIVE com why "local" (a rota decide a fonte, nao este arquivo). */

/* ---- listas de pistas (sem acentos; "*" prefixo; "..." a antes de b) ---- */
/* tempo relativo a agora, valido sozinho */
static const char *const g_uf_rel[] = {"hoje", "ontem", "amanha", "anteontem", "esta semana", "essa semana", "nesta semana", "nessa semana", "este mes", "esse mes", "neste mes", "nesse mes",
    "mes passado", "semana passada", "ano passado", "este ano", "esse ano", "neste ano", "esta noite", "essa noite", "hoje a noite", "neste momento", "nesse momento", "no momento", "agora mesmo", "atualmente",
    "today", "tonight", "yesterday", "tomorrow", "this week", "this month", "this year", "last week", "last month", "last year", "last night", "right now", "at the moment", "currently", NULL};
/* "agora"/"now": so valem com apoio de um tema ou de um estado (senao e so marcador de conversa: "agora faca...") */
static const char *const g_uf_now[] = {"agora", "now", "nowadays", "hoje em dia", NULL};
/* gatilhos de referencia ao presente; valem perto de um substantivo volatil */
static const char *const g_uf_trig[] = {"ultim*", "recente*", "mais recente*", "atual", "atuais", "current", "latest", "newest", "last", "recent*", "proxim*", "next", "upcoming", NULL};
/* "novo/new" so valem perto de um substantivo bem especifico (senao: "crie uma nova versao do arquivo") */
static const char *const g_uf_trig_new[] = {"novo", "nova", "novos", "novas", "new", NULL};
static const char *const g_uf_noun_new[] = {"lancamento*", "release*", "iphone", "presidente", "president", "ceo", "lei", "leis", "law", "regra*", "diretriz*", "guideline*", "surto*", "variante*", "vacina*", "campeao", "champion", NULL};
static const char *const g_uf_noun[] = {"versao", "versoes", "version", "versions", "release*", "lancamento*", "noticia*", "news", "jogo*", "partida*", "game", "games", "resultado*", "placar",
    "rodada*", "episodio*", "episode*", "temporada*", "season", "edicao", "atualizacao", "atualizacoes", "update", "updates", "preco*", "price*", "cotacao", "presidente", "president", "ceo", "ministro*", "minister", "governador*",
    "prefeito*", "papa", "pope", "lider", "leader", "campeao", "champion", "tecnico", "coach", "lei", "leis", "law", "regra*", "rule", "rules", "diretriz*", "guideline*", "iphone", "campeonato*", "eleicao", "eleicoes", "election",
    "feriado", "holiday", "eclipse", "tendencia*", "trend*", "vacina*", "variante*", "surto*", "outbreak", NULL};
/* o mesmo, mas do projeto/maquina do usuario */
static const char *const g_uf_lnoun[] = {"commit*", "build", "branch*", "estado", "status", "state", "situacao", "erro*", "error*", "teste*", "test", "tests", "log", "logs", "diff", "mudanca*", "alteracao", "alteracoes", "change*", "tag", "merge", NULL};
static const char *const g_uf_local[] = {"commit*", "branch*", "git", "repo", "repositorio", "repository", "build", "working tree", "diff", "pull request", "meu projeto", "meu codigo", "meu repo", "my project", "my code", "my repo",
    "minha maquina", "meu computador", "my machine", "my computer", "este projeto", "neste projeto", "nesse projeto", "this project", "esta pasta", "nesta pasta", "this folder", "this repo", "este repo", "no repo", "stash", "este arquivo", "this file", NULL};
static const char *const g_uf_state[] = {"passando", "quebrad*", "falhando", "failing", "broken", "passing", "funcionando", "working", "modificad*", "alterad*", "mudou", "changed", "pendente*", "pending", "sujo", "dirty", "limpo", "clean", NULL};
/* pistas de LIVE por tema (nao dependem de palavra de tempo) */
static const char *const g_uf_price[] = {"quanto custa", "quanto custam", "quanto vale", "quanto valem", "cotacao", "cotacoes", "exchange rate", "taxa de cambio", "how much does", "how much is", "how much are", "qual o preco", "qual e o preco",
    "preco de", "preco do", "preco da", "preco dos", "price of", "prices of", "stock price", "share price", "what is the price", "whats the price", "what s the price", "ibovespa", "nasdaq", "dow jones", NULL};
static const char *const g_uf_office[] = {"quem e o presidente", "quem e a presidente", "quem e o atual", "quem e a atual", "quem e o ceo", "quem e o primeiro ministro", "quem e o prefeito", "quem e o governador", "quem e o ministro",
    "quem e a ministra", "quem e o papa", "quem e o tecnico", "quem e o lider", "quem lidera", "quem governa", "quem comanda", "quem e o dono", "quem e o diretor", "who is the president", "who is the ceo", "who is the prime minister",
    "who is the mayor", "who is the governor", "who is the pope", "who is the coach", "who is the head", "who is the leader", "who leads", "who runs", "who s the", "whos the", "who is the current", "who is the new", "who is the chair*", NULL};
static const char *const g_uf_score[] = {"quem ganhou", "quem venceu", "quem vai ganhar", "quem esta ganhando", "quem foi campeao", "placar", "resultado do jogo", "resultado da partida", "resultado da rodada", "who won", "who is winning",
    "who wins", "final score", "score of", "classificacao do", "classificacao da", "tabela do campeonato", "league table", "standings", NULL};
static const char *const g_uf_weather[] = {"previsao do tempo", "previsao de tempo", "vai chover", "esta chovendo", "esta fazendo", "weather", "forecast", "temperatura em", "temperatura na", "temperatura no", "temperature in", "clima em",
    "clima de", "will it rain", "is it raining", "vai fazer frio", "vai fazer calor", NULL};
static const char *const g_uf_news[] = {"noticia*", "news", "manchete*", "headline*", "o que esta acontecendo", "what is happening", "what s happening", "whats happening", "ultimas noticias", "breaking", "ao vivo", "live score", "live stream",
    "trending", "viral", "esta em alta", "tendencias de hoje", NULL};
/* "o que aconteceu": so e noticia se o assunto nao for historia */
static const char *const g_uf_whathappened[] = {"o que aconteceu", "o que houve", "what happened", NULL};
static const char *const g_uf_avail[] = {"fora do ar", "is down", "outage", "em estoque", "in stock", "status page", "service status", "queda do servico", "esta offline", NULL};
static const char *const g_uf_availnow[] = {"disponivel", "available", "funcionando", "working", "online", "aberto", "open", "fora do ar", "down", "caro", "barato", "expensive", "cheap", "subiu", "caiu", "sobe", "cai", "chovendo", NULL};
/* temas financeiros/esportivos/clima so pesam quando o pedido pergunta um valor (e nao "o que e inflacao") */
static const char *const g_uf_topic_live[] = {"dolar", "euro", "bitcoin", "ethereum", "btc", "bolsa de valores", "selic", "cdi", "ipca", "inflacao", "stock", "stocks", "crypto", "criptomoeda*", "cambio", "petroleo",
    "campeonato*", "brasileirao", "libertadores", "champions league", "premier league", "nba", "nfl", "chuva", NULL};
static const char *const g_uf_valueask[] = {"qual", "quais", "quanto", "quantos", "how much", "what is the", "what s the", "whats the", "valor", "value", "rate", "taxa", "esta", NULL};
/* quadros de explicacao: o pedido quer entender, nao consultar um valor */
static const char *const g_uf_explain[] = {"o que e", "o que sao", "o que significa", "como funciona", "como funcionam", "por que", "porque", "por qual motivo", "explique", "explica", "explicar", "diferenca entre", "qual a diferenca", "para que serve",
    "como se calcula", "como calcular", "demonstre", "prove", "what is a", "what is an", "what are", "what does", "how does", "how do", "how is", "why", "explain", "difference between", "what s the difference", NULL};
/* LIVE por cue de explicacao nao vale: "o que e inflacao" continua STABLE */
/* assuntos estaveis: mecanismo, matematica, fisica, historia, linguagem, conceitos de programacao e de ciencia */
static const char *const g_uf_stable[] = {"mutex", "semaforo*", "semaphore*", "deadlock", "thread*", "algoritmo*", "algorithm*", "complexidade", "recursao", "recursion", "ponteiro*", "pointer*", "estrutura de dados", "data structure*",
    "ordenacao", "sorting", "hash*", "arvore binaria", "binary tree", "grafo*", "graph", "compilador*", "compiler*", "sistema operacional", "operating system", "paginacao", "virtual memory", "memoria virtual",
    "big o", "polimorfismo", "heranca", "inheritance", "closure*", "lambda", "orientacao a objetos", "tcp", "udp", "dns", "http", "criptografia", "cryptography", "rsa", 
    "teorema*", "theorem*", "derivada*", "derivative*", "integral*", "equacao*", "equation*", "matriz*", "matrix", "matrizes", "probabilidade", "probability", "algebra", "geometria", "geometry", "trigonometria", "calculo", "logaritmo*", "fatorial",
    "demonstr*", "proof", "vetor*", "vector*", "funcao quadratica", "primo*", "prime",
    "gravidade", "gravity", "termodinamica", "thermodynamics", "quantica", "quantum", "relatividade", "relativity", "newton", "einstein", "entropia", "entropy", "eletromagnetismo", "atomo*", "atom", "molecula*", "molecule*",
    "reacao quimica", "tabela periodica", "periodic table", "celula*", "dna", "rna", "mitose", "meiose", "fotossintese", "photosynthesis", "enzima*", "evolucao", "evolution", "sistema imunologico", "neuronio*", "neuron*",
    "mecanismo*", "mechanism*", "farmacocinetica", "farmacodinamica", "pharmacokinetic*", "pharmacodynamic*", "meia vida", "half life",
    "revolucao", "revolution", "guerra*", "war", "imperio*", "empire", "idade media", "medieval", "antiguidade", "ancient", "seculo*", "century", "historia", "history", "egito", "roma antiga", "napoleao", "renascimento", "iluminismo", "feudalismo",
    "gramatica", "grammar", "verbo*", "verb", "conjug*", "sinonimo*", "synonym*", "etimologia", "etymology", "traducao", "translat*", "como se diz", "como se escreve", "how do you say", "how to say", "pronuncia*", "pronunciation", "figura de linguagem",
    "metafora*", "metaphor*", "poema*", "poesia", "literatura", "philosophy", "filosofia", "silogismo", "falacia*", "fallacy", NULL};
/* historia: pista de que o pedido e sobre o passado (usada com ano antigo e para "o que aconteceu") */
static const char *const g_uf_hist[] = {"revolucao", "revolution", "guerra*", "war", "imperio*", "empire", "idade media", "medieval", "antiguidade", "ancient", "seculo*", "century", "historia", "history", "egito", "roma antiga", "napoleao",
    "renascimento", "independencia", "independence", "tratado*", "treaty", "batalha*", "battle*", NULL};
/* verbos no passado: com ano antigo confirmam que o pedido e historico */
static const char *const g_uf_histverb[] = {"foi", "aconteceu", "ocorreu", "happened", "occurred", "was", "were", "nasceu", "morreu", "born", "died", "fundad*", "founded", "invent*", "descobr*", "discovered", "inaugurad*", "venceu", "ganhou", "won", "assassinad*", "comecou", "terminou", "started", "ended", NULL};
/* a pergunta e sobre a historia do proprio usuario com o katana ("o que fizemos ontem"): nao e atualidade do mundo */
static const char *const g_uf_own[] = {"o que...combin*", "o que...decid*", "o que fizemos", "o que a gente fez", "o que eu fiz", "o que voce fez", "da ultima vez", "na ultima sessao", "sessao anterior", "lembra*", "voce disse", "vc disse",
    "o que voce falou", "what did we", "what did i", "you said", "remember", "last session", "last time", "we agreed", "we decided", "decidimos", "combinamos", "conversamos", "falamos", NULL};
/* assuntos de lei, aprovacao, bula e diretriz: mudam devagar */
static const char *const g_uf_slow[] = {"lei", "leis", "legislacao", "decreto*", "portaria*", "ilegal", "illegal", "proibid*", "proibicao", "permitid*", "e legal", "is it legal", "legalizad*", "legaliza*", "is legal", "is it allowed",
    "autorizad*", "aprovad*", "aprovacao", "approved", "approval", "banned", "prohibited", "legal in", "anvisa", "fda", "bula", "diretriz*", "guideline*", "leaflet", "regulament*", "regulacao", "regulation*",
    "legislation", "statute*", "lgpd", "gdpr", "cnh", "irpf", "imposto*", "tribut*", "aliquota*", "salario minimo", "minimum wage", "inss", "fgts", "visto de trabalho", "visto para", "passaporte", "visa requirements", "tax rate*", "taxes",
    "dose recomendada", "dosagem", "posologia", "dosage", "contraindicac*", "contraindication*", "venda livre", "sem receita", "over the counter", "prescription", "receita medica", "tratamento padrao", "first line", "primeira linha",
    "calendario vacinal", "vaccination schedule", "requisitos para", "requirements for", "rules for", "regras para", "prazo para", "deadline for", "norma tecnica", "abnt", "recorde", "world record",
    "maior...do mundo", "menor...do mundo", "largest", "tallest", "ranking", "e seguro tomar", NULL};
/* "ainda"/"still" so contam seguidos de verbo de estado */
static const char *const g_uf_still[] = {"ainda e", "ainda esta", "ainda existe", "ainda funciona", "ainda vale", "ainda suporta", "ainda tem", "ainda eh", "ainda se", "ainda sao", "ainda usam", "ainda usa", "still supported",
    "still available", "still work*", "still maintained", "still exist*", "still used", "still valid", "is still", "are still", "ainda e mantido", "ainda recebe", NULL};
/* pistas de versao/novidade de software */
static const char *const g_uf_vercue[] = {"suporta", "support*", "compativel", "compat*", "lancad*", "lancou", "released", "release", "disponivel", "available", "deprecated", "depreciad*", "removid*", "removed", "adicionou", "added",
    "novidade*", "changelog", "mudou", "changed", "what s new", "whats new", "release notes", NULL};
/* medicina: risco e mecanismo de uma substancia sao estaveis */
static const char *const g_uf_medrisk[] = {"efeito colateral", "efeitos colaterais", "efeito adverso", "efeitos adversos", "side effect*", "interacao", "interacoes", "interaction*", "risco*", "risk*", "toxicidade", "toxicity", "overdose",
    "faz mal", "e perigoso", "dangerous", "como age", "como atua", "como funciona", "how does", "mecanismo*", "mechanism*", "posso tomar", "can i take", "e seguro", "is it safe", "combinar", "misturar", "mix*", NULL};
static const char *const g_uf_med[] = {"venvanse", "lisdexanfetamina", "trembolona", "trenbolone", "testosterona", "testosterone", "anabolizante*", "esteroide*", "steroid*", "ritalina", "metilfenidato", "fluoxetina", "paracetamol",
    "ibuprofeno", "dipirona", "ozempic", "semaglutida", "creatina", "cafeina", "caffeine", "remedio*", "medicamento*", "medication*", "drug", "farmaco*", "mg", "dose", "doses", NULL};
/* meses (para o contexto de ano) */
static const char *const g_uf_yearctx[] = {"em", "de", "in", "ano", "year", "since", "desde", "ate", "until", "by", "durante", "during", "before", "after", "antes", "depois", "of", "do", "da", "no", "na", "janeiro", "fevereiro", "marco", "abril", "maio", "junho",
    "julho", "agosto", "setembro", "outubro", "novembro", "dezembro", "january", "february", "march", "april", "june", "july", "august", "september", "october", "november", "december", "copa", "olimpiadas", "olympics", "versao", "edicao", "season", NULL};

/* a palavra i bate com alguma pista simples (uma palavra, com "*") da lista? */
static int uf_wordin(const UioeWords *W, int i, const char *const *list) {
    for (int k = 0; list[k]; k++) if (uw_phrase_at(W, i, list[k]) >= 0) return 1;
    return 0;
}
/* ha gatilho (list) e, ate `gap` palavras de distancia (antes ou depois), um substantivo da lista noun? devolve a posicao do gatilho ou -1; tw e nw recebem o texto */
static int uf_near(const UioeWords *W, const char *const *trig, const char *const *noun, int gap, const char **tw, const char **nw) {
    for (int i = 0; i < W->n; i++) {
        const char *t = NULL;
        for (int k = 0; trig[k]; k++) if (uw_phrase_at(W, i, trig[k]) >= 0) { t = trig[k]; break; }
        if (!t) continue;
        const int lo = i - gap < 0 ? 0 : i - gap, hi = i + gap >= W->n ? W->n - 1 : i + gap;
        for (int j = lo; j <= hi; j++) {
            if (j == i) continue;
            for (int k = 0; noun[k]; k++) if (uw_phrase_at(W, j, noun[k]) >= 0) { if (tw) *tw = t; if (nw) *nw = noun[k]; return i; }
        }
    }
    return -1;
}
/* numero de versao no texto: "3.14" depois de uma palavra, ou "v2.3" / "v2" */
static int uf_has_version(const char *lf) {
    for (const char *p = lf; *p; p++) {
        const int start = (p == lf) || !isalnum((unsigned char)p[-1]);
        if (!start) continue;
        if (*p == 'v' && isdigit((unsigned char)p[1])) return 1;
        if (isalpha((unsigned char)*p)) {
            const char *q = p; while (isalpha((unsigned char)*q)) q++;
            if (*q == ' ' && isdigit((unsigned char)q[1])) { const char *r = q + 1; while (isdigit((unsigned char)*r)) r++; if (*r == '.' && isdigit((unsigned char)r[1])) return 1; }
        }
    }
    return 0;
}
static int uf_set(UioeFresh *f, int cls, int conf, const char *fmt, const char *a) {
    memset(f, 0, sizeof *f);
    f->cls = (uint8_t)cls; f->has = 1; f->conf = conf;
    snprintf(f->why, sizeof f->why, fmt, a ? a : "");
    return 1;
}
/* dias desde 1970 de uma data ISO AAAA-MM-DD (algoritmo civil); -1 em erro */
static long uf_days_iso(const char *s) {
    if (strlen(s) < 10 || s[4] != '-' || s[7] != '-') return -1;
    int y = atoi(s), m = atoi(s + 5), d = atoi(s + 8);
    if (y < 1000 || m < 1 || m > 12 || d < 1 || d > 31) return -1;
    y -= m <= 2; const int era = (y >= 0 ? y : y - 399) / 400; const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (unsigned)((153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1), doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (long)era * 146097 + (long)doe - 719468;
}


static int uf_decide(const UioeAsk *a, const UioeWords *W, const char *lf, UioeFresh *f) {
    const char *wd = NULL;
    /* ---- anos e datas ---- */
    const time_t now = time(NULL); struct tm tmv; const struct tm *lt = localtime(&now);
    if (lt) tmv = *lt; else memset(&tmv, 0, sizeof tmv);
    const int cur = tmv.tm_year + 1900;
    const long today = (long)(now / 86400);
    int yr_now = 0, yr_far = 0, date_near = 0;
    for (int i = 0; i < W->n; i++) {
        const char *w = W->w[i];
        if (strlen(w) != 4 || !isdigit((unsigned char)w[0]) || !isdigit((unsigned char)w[1]) || !isdigit((unsigned char)w[2]) || !isdigit((unsigned char)w[3])) continue;
        const int y = atoi(w); if (y < 1000 || y > 2199) continue;
        const int ctx = i > 0 && uf_wordin(W, i - 1, g_uf_yearctx);
        const int iso = i + 2 < W->n && strlen(W->w[i + 1]) == 2 && strlen(W->w[i + 2]) == 2;      /* AAAA-MM-DD */
        if (!ctx && !iso) continue;
        if (y == cur) yr_now = 1; else if (y <= cur - 2) yr_far = 1;
    }
    for (int i = 0; i < a->nent; i++) if (a->ent[i].kind == UK_DATE) {
        const long d = uf_days_iso(a->ent[i].text);
        if (d >= 0 && d - today >= -7 && d - today <= 7) date_near = 1;
    }
    /* ---- pistas ---- */
    const char *relw = NULL, *noww = NULL, *slw = NULL, *stw = NULL, *topw = NULL, *lmw = NULL;
    const int own = uw_any(W, g_uf_own, NULL) >= 0;
    const int rel = uw_any(W, g_uf_rel, &relw) >= 0;
    const int nowp = uw_any(W, g_uf_now, &noww);
    const int nowc = nowp > 0;                                  /* "agora" abrindo a frase e marcador de conversa ("agora faca...") */
    const int explain = uw_any(W, g_uf_explain, NULL) >= 0;
    const int stable_t = uw_any(W, g_uf_stable, &stw) >= 0;
    const int hist_t = uw_any(W, g_uf_hist, NULL) >= 0;
    const int histverb = uw_any(W, g_uf_histverb, NULL) >= 0;
    int slow = uw_any(W, g_uf_slow, &slw) >= 0;
    if (slow && stable_t && slw && (!strcmp(slw, "lei") || !strcmp(slw, "leis") || !strcmp(slw, "largest") || !strcmp(slw, "tallest") || !strcmp(slw, "ranking") || !strcmp(slw, "recorde"))) slow = 0;     /* "lei de Newton" */
    int local_ent = 0;
    for (int i = 0; i < a->nent; i++) { const int k = a->ent[i].kind; if (k == UK_PATH || k == UK_FOLDER || k == UK_ENV || (k == UK_SYMBOL && a->ent[i].conf >= 70)) local_ent = 1; }
    const int local_mk = uw_any(W, g_uf_local, &lmw) >= 0;
    if (local_ent) slow = 0;                                    /* "tipo permitido" num arquivo: nao e lei */
    const int past_ctx = !rel && !nowc && !date_near && (yr_far || hist_t);   /* o pedido olha para o passado distante: cues de placar/noticia nao valem */

    if (own) return 0;                                          /* historico do proprio usuario com o katana: nao e atualidade do mundo */

    /* ---- projeto e maquina do usuario: LIVE, fonte local (a rota decide) ---- */
    if (local_mk || local_ent) {
        const char *tw = NULL, *nw = NULL;
        const int tl = uf_near(W, g_uf_trig, g_uf_lnoun, 3, &tw, &nw) >= 0;
        const int tn = local_mk && uf_near(W, g_uf_trig, g_uf_noun, 3, &tw, &nw) >= 0;
        const int st = local_mk && uw_any(W, g_uf_state, &wd) >= 0;
        if (tl || tn) return uf_set(f, UF_LIVE, 88, "local: state of the user's own project/machine (\"%s\")", tw);
        if (rel) return uf_set(f, UF_LIVE, 84, "local: own project/machine with the time cue \"%s\"", relw);
        if (nowc) return uf_set(f, UF_LIVE, 84, "local: own project/machine with the time cue \"%s\"", noww);
        if (st) return uf_set(f, UF_LIVE, 80, "local: own project/machine state (\"%s\")", wd);
    }

    /* ---- temas de LIVE (nao precisam de palavra de tempo) ---- */
    int tstrong = 0, tweak = 0;
    if (!past_ctx) {
        if (uw_any(W, g_uf_price, &topw) >= 0) tstrong = 1;
        else if (uw_any(W, g_uf_office, &topw) >= 0) tstrong = 1;
        else if (uw_any(W, g_uf_score, &topw) >= 0) tstrong = 1;
        else if (uw_any(W, g_uf_weather, &topw) >= 0) tstrong = 1;
        else if (uw_any(W, g_uf_news, &topw) >= 0) tstrong = 1;
        else if (uw_any(W, g_uf_avail, &topw) >= 0) tstrong = 1;
        else if (uw_any(W, g_uf_whathappened, &topw) >= 0 && !stable_t) tweak = 1;
        else if (uw_any(W, g_uf_topic_live, &topw) >= 0 && uw_any(W, g_uf_valueask, NULL) >= 0 && !explain) tweak = 1;
    }
    const char *tw = NULL, *nw = NULL;
    const int trig_noun = !(stable_t && explain) && uf_near(W, g_uf_trig, g_uf_noun, 3, &tw, &nw) >= 0;
    const int trig_new = !trig_noun && !(stable_t && explain) && uf_near(W, g_uf_trig_new, g_uf_noun_new, 2, &tw, &nw) >= 0;

    if (tstrong && !slow) return uf_set(f, UF_LIVE, 86, "live topic cue \"%s\"", topw);
    if (trig_noun || trig_new) {
        if (slow) return uf_set(f, UF_SLOW, 80, "law/approval topic (\"%s\") asked as of now", slw);
        return uf_set(f, UF_LIVE, 88, "reference to the present: \"%s\" next to a volatile noun", tw);
    }
    if (slow) {
        const int conf = (rel || nowc || yr_now) ? 84 : (explain ? 74 : 80);
        return uf_set(f, UF_SLOW, conf, "slow-changing topic (law, approval, label, guideline or record): \"%s\"", slw);
    }
    if (tstrong) return uf_set(f, UF_LIVE, 86, "live topic cue \"%s\"", topw);
    if (tweak) return uf_set(f, UF_LIVE, 76, "volatile topic asked for a value or an event: \"%s\"", topw);

    /* ---- expressoes temporais ---- */
    if (date_near) return uf_set(f, UF_LIVE, 88, "date within a week of today%s", "");
    if (rel && !stable_t) return uf_set(f, UF_LIVE, 74, "relative time cue \"%s\"", relw);
    if (nowc && uw_any(W, g_uf_topic_live, &topw) >= 0) return uf_set(f, UF_LIVE, 80, "\"%s\" with a volatile topic", noww);
    if (nowc && uw_any(W, g_uf_availnow, &topw) >= 0 && !explain) return uf_set(f, UF_LIVE, 74, "\"%s\" asking about a current state", noww);
    if (yr_now && !stable_t) return uf_set(f, UF_LIVE, 78, "the current year is mentioned%s", "");

    /* ---- versoes e "ainda" ---- */
    if (uw_any(W, g_uf_still, &wd) >= 0 && !stable_t) return uf_set(f, UF_SLOW, 74, "status that can change (\"%s\")", wd);
    if (uf_has_version(lf) && uw_any(W, g_uf_vercue, &wd) >= 0 && !explain) return uf_set(f, UF_SLOW, 72, "version number with the cue \"%s\"", wd);

    /* ---- estavel: ano muito antigo, assunto atemporal, mecanismo de substancia, quadro de explicacao ---- */
    if (yr_far && (hist_t || histverb || explain)) return uf_set(f, UF_STABLE, 84, "a year far in the past with a historical cue%s", "");
    if (stable_t) return uf_set(f, UF_STABLE, explain ? 90 : 86, "timeless topic \"%s\"", stw);
    if (uw_any(W, g_uf_med, NULL) >= 0 && uw_any(W, g_uf_medrisk, &wd) >= 0) return uf_set(f, UF_STABLE, 76, "mechanism or risk of a substance (\"%s\"), not its legal status", wd);
    if (explain && !a->nent) return uf_set(f, UF_STABLE, 72, "explanatory request with no time cue and no named entity%s", "");
    return 0;
}

static int uf_rules(const UioeAsk *a, UioeFresh *f) {
    f->has = 0;
    const size_t tl = strlen(a->text);
    if (tl == 0) return 0;
    UioeWords *W = (UioeWords *)malloc(sizeof *W); char *lf = (char *)malloc(tl + 2);
    if (!W || !lf) { free(W); free(lf); return 0; }
    ui_lower(a->text, lf, tl); uw_build(W, lf);
    UioeFresh t; memset(&t, 0, sizeof t);
    const int r = uf_decide(a, W, lf, &t);
    free(lf); free(W);
    if (r && t.has && t.conf >= 70) { *f = t; return 1; }
    f->has = 0;
    return 0;
}

/* autoteste: devolve o numero de falhas (usado pelo `katana uioe` de depuracao; nao esta ligado em cli.c) */
static int uf_rules_selftest(void) {
    static const struct { const char *q; int cls; } T[] = {   /* cls: 0 STABLE, 1 SLOW, 2 LIVE, -2 STABLE ou sem veredito */
        {"qual a cotacao do dolar hoje", 2}, {"como funciona um mutex", -2}, {"qual a ultima versao do python", 2}, {"a trembolona e permitida no Brasil", 1},
        {"quem ganhou o jogo ontem", 2}, {"o que aconteceu na revolucao francesa", 0},
        {"Estou tomando venvanse 70mg e preciso ganhar peso, o que a trembolona faz no corpo e quais os riscos?", -2},
    };
    int bad = 0;
    for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) {
        UioeAsk *a = (UioeAsk *)calloc(1, sizeof *a); UioeFresh f; memset(&f, 0, sizeof f);
        if (!a) continue;
        snprintf(a->text, sizeof a->text, "%s", T[i].q);
        const int r = uf_rules(a, &f);
        const int ok = T[i].cls == -2 ? (!r || f.cls == UF_STABLE) : (r && f.cls == T[i].cls);
        if (!ok) { bad++; fprintf(stderr, "fresh-rules: \"%s\" -> %s %d\n", T[i].q, r ? "verdict" : "none", r ? (int)f.cls : -1); }
        free(a);
    }
    return bad;
}
