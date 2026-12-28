/* ---------- games/poker_test.c: resultados conhecidos (katana poker selftest; tools/pokertest) ----------
 * Equidades e frequencias publicadas em qualquer tabela de poker, contas feitas a mao e jogos com solucao fechada. */
static const XmTest g_pk_tests[] = {
    {"{}", "[after the session]"},
    /* contagens exatas de todas as maos */
    {"{\"op\":\"frequencies\",\"cards\":5}", "high card           1302540"},
    {"{\"op\":\"frequencies\",\"cards\":5}", "full house             3744"},
    {"{\"op\":\"frequencies\",\"cards\":7}", "straight            6180020"},
    /* avaliador */
    {"{\"op\":\"evaluate\",\"hand\":\"Ah Kh\",\"board\":\"Qh Jh Th 2c 2d\"}", "royal flush"},
    {"{\"op\":\"evaluate\",\"hand\":\"Ah 2h\",\"board\":\"3h 4h 5h Kd Kc\"}", "straight flush, five high"},
    {"{\"op\":\"evaluate\",\"hand\":\"7h 7d\",\"board\":\"7c Kh Kd Ks 2c\"}", "full house, kings full of sevens"},
    {"{\"op\":\"evaluate\",\"hands\":[\"Ah 3d\",\"Ac 4d\"],\"board\":\"Kh Kd Qs Qc Js\"}", "Ac 4d: two pair, kings and queens  <- splits"},
    {"{\"op\":\"evaluate\",\"hands\":[\"6h 6d\",\"Ac 4d\"],\"board\":\"Kh Kd 5s 5c 9s\"}", "6h 6d: two pair, kings and sixes  <- wins"},
    {"{\"op\":\"evaluate\",\"hand\":\"Ah Ah\",\"board\":\"Qh Jh Th\"}", "error: the card Ah appears twice"},
    /* equidades conhecidas */
    {"{\"op\":\"equity\",\"hands\":[\"AA\",\"KK\"]}", "AA                       equity 81.95%"},
    {"{\"op\":\"equity\",\"hands\":[\"AA\",\"random\"]}", "AA                       equity 85.20%"},
    {"{\"op\":\"equity\",\"hands\":[\"32o\",\"random\"]}", "32o                      equity 32.30%"},
    {"{\"op\":\"equity\",\"hands\":[\"AKo\",\"QQ\"]}", "AKo                      equity 43.24%"},
    {"{\"op\":\"equity\",\"hands\":[\"AhKh\",\"QsQd\"]}", "equity 46.21%"},
    {"{\"op\":\"equity\",\"hands\":[\"AsAh\",\"KsKh\",\"QsQh\"],\"board\":\"2c 7d 9s\"}", "Exact"},
    {"{\"op\":\"equity\",\"hands\":[\"random\",\"random\"],\"board\":\"2c 7d Kh\"}", "equity 50.00%  (win 48.80%, tie 2.40%)"},
    {"{\"op\":\"equity\",\"hands\":[\"AhKh\",\"QsQd\"],\"board\":\"2c 7d 9s 3h\"}", "equity 13.64%"},
    {"{\"op\":\"equity\",\"hands\":[\"AhKd\",\"AhQc\"]}", "error: the hands or ranges cannot be dealt together"},
    {"{\"op\":\"equity\",\"hands\":[\"AhKd\",\"ZZ\"]}", "error: cannot read \"ZZ\""},
    /* probabilidades e outs */
    {"{\"op\":\"odds\",\"hand\":\"7c 7d\"}", "three of a kind   10.7755%"},
    {"{\"op\":\"odds\",\"hand\":\"Ah Kh\",\"board\":\"2h 7h Kd\"}", "flush             19.1489%  34.9676%"},
    {"{\"op\":\"outs\",\"hand\":\"Ah 5h\",\"board\":\"2h 7h Kd\",\"villain\":\"KcKs\"}", "outs that put you ahead: 8"},
    {"{\"op\":\"outs\",\"hand\":\"8c 7d\",\"board\":\"9h 6s 2c\"}", "8 to straight"},
    /* contas */
    {"{\"op\":\"pot_odds\",\"pot\":150,\"call\":50}", "calling needs 25.00% equity"},
    {"{\"op\":\"pot_odds\",\"pot\":150,\"call\":50,\"equity\":0.3}", "EV(call) = 10 "},
    {"{\"op\":\"ev\",\"pot\":100,\"bet\":50,\"equity\":0.3,\"fold\":0.4}", "= 46 "},
    {"{\"op\":\"bet_size\",\"street\":\"flop\",\"pot\":10,\"stack\":130}", "over 3 streets with equal fractions: bet 100.0%"},
    {"{\"op\":\"bet_size\",\"street\":\"river\",\"pot\":10,\"stack\":30}", "100%    10        50.0%                50.0%           0.50"},
    /* ICM: 50/30/20 com 5000, 3000 e 2000 fichas */
    {"{\"op\":\"icm\",\"stacks\":[5000,3000,2000],\"payouts\":[50,30,20]}", "-> 38.3929"},
    {"{\"op\":\"icm\",\"stacks\":[1,1,1,1],\"payouts\":[50,30,20],\"hero\":1,\"villain\":2}", "-> 25.0000"},
    {"{\"op\":\"icm\",\"stacks\":[700,300],\"payouts\":[100],\"hero\":1,\"villain\":2}", "equity needed: 50.00%"},
    /* push/fold a 10 bb: 58,3% e 37,4%, como nas tabelas publicadas do equilibrio */
    {"{\"op\":\"push_fold\",\"stack\":10}", "push 58.3%: 22+, A2s+, K2s+"},
    {"{\"op\":\"push_fold\",\"stack\":10}", "calls 37.4%"},
    /* solver: o jogador de tras tem a melhor mao ou nada e a aposta e do tamanho do pote: um blefe para cada duas maos fortes,
     * o outro paga metade das vezes, e o valor e pote * 4,5/7 */
    {"{\"op\":\"solve\",\"board\":\"2c 2d 7h 7s Kd\",\"oop\":\"QcQd\",\"ip\":\"KhKs,KcKs,KhKc,4c3c,4h3h,4s3s,4d3d\",\"pot\":100,\"stack\":100,\"bets\":[1],\"accuracy\":0.02}", "value: oop 35.71"},
    {"{\"op\":\"solve\",\"board\":\"2c 2d 7h 7s Kd\",\"oop\":\"QcQd\",\"ip\":\"KhKs,KcKs,KhKc,4c3c,4h3h,4s3s,4d3d\",\"pot\":100,\"stack\":100,\"bets\":[1],\"accuracy\":0.02,\"path\":\"check, all-in\"}", "fold 50.0%, call 50.0%"},
    {"{\"op\":\"solve\",\"board\":\"2c 2d 7h\",\"oop\":\"AA\",\"ip\":\"KK\",\"pot\":1,\"stack\":1}", "error: solve covers the turn and the river"},
    /* limites da ferramenta */
    {"{\"op\":\"train\",\"action\":\"start\",\"hand\":\"AhKh\"}", "error: train takes no hand"},
    {"{\"op\":\"review\",\"file\":\"/nonexistent/x.txt\"}", "error: cannot open"},
    {"{\"op\":\"review\",\"file\":\"/\"}", "error: / is not a file"},
};
/* mesa de treino: joga maos ao acaso e confere que nenhuma ficha aparece ou some e que a mao refeita e identica */
static int pk_train_fuzz(int hands) {
    int bad = 0; uint64_t s = 42; pk_init(); g_xm.deadline = 0; g_xm.cap = 0;
    for (int h = 1; h <= hands; h++) {
        PkT *t = (PkT *)xm_alloc(sizeof *t); t->n = 2 + pk_rndn(&s, 5); t->btn = pk_rndn(&s, t->n); t->hand = h; t->seed = 9; long sum = 0; for (int i = 0; i < t->n; i++) { t->bot[i] = pk_rndn(&s, PK_NBOTS); sum += t->start[i] = 100 + pk_rndn(&s, h % 3 ? 10000 : 1500); }
        for (int step = 0; step < 60; step++) {
            PkT *q = (PkT *)xm_alloc(sizeof *q); *q = *t; memset(&q->log, 0, sizeof q->log); pkt_play(q); long now = q->over ? 0 : q->pot; for (int i = 0; i < q->n; i++) { now += q->st[i]; if (q->st[i] < 0) bad++; }
            if (now != sum) { bad++; printf("FAIL hand %d: %ld chips became %ld\n%s", h, sum, now, xs_str(&q->log)); }
            if (t->log.n && strncmp(xs_str(&q->log), xs_str(&t->log), t->log.n)) { bad++; printf("FAIL hand %d is not reproducible\n", h); }
            t->log = q->log; if (q->over) break;
            const int u = pk_rndn(&s, 10); if (u < 1) strcpy(t->act[t->nact++], "f"); else if (u < 7) strcpy(t->act[t->nact++], "c"); else snprintf(t->act[t->nact++], 16, "r%d", pk_rndn(&s, 12000));
            if (step == 59) { bad++; printf("FAIL hand %d does not end\n", h); }
        }
        xm_free_all();
    }
    static const uint8_t sf[7] = {8 * 4 + 2, 9 * 4 + 2, 10 * 4 + 2, 11 * 4 + 2, 12 * 4 + 2, 0, 5}; if (pk_category(pk_eval_cards(sf, 7)) != PK_SF) { bad++; printf("FAIL pk_eval_cards\n"); }
    printf("training table: %d hands, %d failures\n", hands, bad); return bad;
}
static int pk_selftest(int verbose) {
    const int a = xm_selftest_tool(&g_pk_tool, g_pk_tests, (int)(sizeof g_pk_tests / sizeof g_pk_tests[0]), "pokertest", verbose);
    return a | (pk_train_fuzz(200) != 0);
}
