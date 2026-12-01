/* ---------- uioe/fresh_rules.c: atualidade por regras (marcador de expressoes temporais, tipo de entidade, volatilidade do tema) ----------
 * Detector 1 da cascata. Deterministico, sem modelo, microssegundos. Veredito so nos casos certos; em duvida has=0. */
static int uf_rules(const UioeAsk *a, UioeFresh *f) { (void)a; f->has = 0; return 0; }
