/* ---------- uioe/fresh_linear.c: atualidade por classificador linear sobre n-gramas (estilo fastText), treinado no proprio katana ----------
 * Detector 2 da cascata. */
static int uf_linear(const char *text, UioeFresh *f) { (void)text; f->has = 0; return 0; }
/* katana uioe fresh-train: gera os pesos a partir do conjunto rotulado (ligado em cli.c) */
static int uf_train_main(int argc, char **argv) { (void)argc; (void)argv; fprintf(stderr, "fresh-train: not implemented yet\n"); return 1; }
