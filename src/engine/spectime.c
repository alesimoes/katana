/* katana spectime <modelo> <arquivo.txt> [rodadas]: custo de uma passada de B posicoes em relacao a de uma.
 * Processa o texto do arquivo (prefixo), depois, em rodadas alternadas, mede forward (B=1) e forward_seq de
 * B = 2, 3, 5, 9 tokens que continuam o texto (copia de trecho do proprio contexto, roteamento realista).
 * Mostra a mediana em ms e a razao ao custo de um token. E medida de velocidade: rodar com a maquina calma. */
static int cmp_dbl_(const void *a, const void *b) { const double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }
static int spec_time(Model *m, const char *file, int R) {
    FILE *f = fopen(file, "rb");
    if (!f) { fprintf(stderr, "spectime: sem arquivo\n"); return 1; }
    char *txt = xalloc(1 << 20, 1);
    const size_t n = fread(txt, 1, (1 << 20) - 1, f);
    fclose(f); txt[n] = 0;
    Ids ids = {0};
    if (m->cfg.add_bos && m->cfg.bos >= 0) ids_push(&ids, m->cfg.bos);
    encode(&m->tk, txt, &ids);
    int Bs[] = { 1, 2, 3, 5, 9 }, NB = 5;
    if (getenv("KATANA_DRAFT_B")) { Bs[0] = atoi(getenv("KATANA_DRAFT_B")); NB = 1; }      /* so este B (para o perf) */
    const int base = ids.n / 2;                 /* prefixo; os tokens medidos vem de depois dele */
    const int ab = getenv("KATANA_DRAFT_AB") != NULL;
    double *t = xalloc((size_t)NB * 2 * R, sizeof(double));
    forward_seq(m, ids.ids, base, 0, 0);
    qn_prof_on = getenv("KATANA_DRAFT_PROF") != NULL;
    for (int r = -1; r < R; r++)
        for (int bi = 0; bi < NB; bi++) {
            const int B = Bs[(bi + (r < 0 ? 0 : r)) % NB], idx = (bi + (r < 0 ? 0 : r)) % NB;
            const int p0 = base + (r < 0 ? 0 : (r * 13) % 64);
            for (int g = 0; g < 2; g++) {       /* alternado: especialistas agrupados (g = 1) e por par (g = 0) na mesma carga */
                if (ab) moe_grouped = g ^ (r & 1);
                const double t0 = now_sec();
                if (B == 1) forward(m, ids.ids[p0], p0, 1);
                else forward_seq(m, ids.ids + p0, B, p0, 1);
                if (r >= 0) t[((size_t)idx * 2 + (ab ? moe_grouped : 0)) * R + r] = now_sec() - t0;
                if (!ab) break;
            }
        }
    double one = 0;
    if (qn_prof_on) printf("spectime: fases por passada (ms, soma das rodadas / (R+1) passadas): atencao+DeltaNet %.0f (entrada: projecoes+conv+recorrencia %.0f, dos quais conv+recorrencia+portao %.0f) | norma+roteador %.0f | especialistas %.0f | soma+compartilhado %.0f\n",
        1e3 * qn_prof[0] / (R + 1), 1e3 * qn_prof[4] / (R + 1), 1e3 * qn_prof[5] / (R + 1), 1e3 * qn_prof[1] / (R + 1), 1e3 * qn_prof[2] / (R + 1), 1e3 * qn_prof[3] / (R + 1));
    for (int g = (ab ? 0 : 0); g < (ab ? 2 : 1); g++) {
        for (int bi = 0; bi < NB; bi++) {
            double *v = t + ((size_t)bi * 2 + g) * R;
            qsort(v, R, sizeof(double), cmp_dbl_);
        }
        one = t[((size_t)0 * 2 + g) * R + R / 2];
        for (int bi = 0; bi < NB; bi++) {
            const double *v = t + ((size_t)bi * 2 + g) * R, med = v[R / 2];
            printf("spectime: %sB=%d  mediana %.1f ms  (%.2fx de um token, %.1f ms por posicao)  min %.1f\n", ab ? (g ? "agrupado    " : "por par     ") : "", Bs[bi], 1e3 * med, med / (one > 0 ? one : med), 1e3 * med / Bs[bi], 1e3 * v[0]);
        }
    }
    return 0;
}
