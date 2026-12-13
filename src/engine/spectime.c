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

/* katana coldprobe <modelo>: GB/s do kernel dos especialistas frios na CPU (moe_cpu_multi, um token, n especialistas
   distintos da camada) contra uma leitura simples dos mesmos blocos com as mesmas threads. Mostra quanto do tempo dos
   frios e decodificacao/conta e quanto e leitura da RAM. E medida de velocidade: rodar com a maquina calma. */
typedef struct { const uint8_t *p[3 * 64]; size_t n[3 * 64]; int k; size_t chunk; volatile uint64_t sink[256]; } ColdRd;
static void cold_rd_job(void *ctx, int i0, int i1) {
    ColdRd *r = ctx;
    uint64_t acc = 0;
    for (int i = i0; i < i1; i++) {         /* pedaco i do total, na ordem dos blocos */
        size_t off = (size_t)i * r->chunk, left = r->chunk;
        int b = 0;
        while (b < r->k && off >= r->n[b]) off -= r->n[b++];
        while (b < r->k && left) {
            const size_t t = r->n[b] - off < left ? r->n[b] - off : left;
#ifdef __AVX2__
            const __m256i *q = (const __m256i *)(r->p[b] + off);
            __m256i a = _mm256_setzero_si256();
            for (size_t j = 0; j < t / 32; j++) a = _mm256_xor_si256(a, _mm256_loadu_si256(q + j));
            acc += (uint64_t)_mm256_extract_epi64(a, 0) + (uint64_t)_mm256_extract_epi64(a, 3);
#else
            const uint8_t *q = r->p[b] + off;
            uint64_t a = 0, w;
            for (size_t j = 0; j + 8 <= t; j += 8) { memcpy(&w, q + j, 8); a ^= w; }
            acc += a;
#endif
            left -= t; off = 0; b++;
        }
    }
    r->sink[(i0 / 7) & 255] += acc;
}
static int cold_probe(Model *m) {
    const Config *c = &m->cfg;
    const int d = c->dim, E = c->n_expert, NL = c->n_layers;
    if (E < 16) { fprintf(stderr, "coldprobe: modelo sem MoE\n"); return 1; }
    static const int zero[64];
    float *x = xalloc(d, sizeof(float)), *out = xalloc((size_t)64 * d, sizeof(float));
    uint32_t sd = 12345;
    for (int i = 0; i < d; i++) { sd = sd * 1664525u + 1013904223u; x[i] = ((float)(sd >> 8) / 16777216.0f - 0.5f) * 0.2f; }
    int ls[64], nl = 0;
    for (int l = 0; l < NL && nl < 64; l++) if (m->layers[l].eg && m->layers[l].eg[0].q) ls[nl++] = l;
    if (!nl) { fprintf(stderr, "coldprobe: especialistas nao quantizados\n"); return 1; }
    printf("coldprobe: %d threads, %d camadas com MoE, tipos do especialista (gate/up/down): %u/%u/%u\n", pool.n, nl,
           m->layers[ls[0]].eg[0].type, m->layers[ls[0]].eu[0].type, m->layers[ls[0]].ed[0].type);
    static const int ns[] = { 1, 4, 6, 8, 16 };
    for (int a = 0; a < 5; a++) {
        const int n = ns[a], R = 40;
        int ex[16];
        double tk = 0, tr = 0, bytes = 0;
        for (int pass = 0; pass < 2; pass++)        /* 0: aquece (pagina na memoria), 1: mede */
            for (int r = 0; r < R; r++) {
                const Layer *L = &m->layers[ls[r % nl]];
                for (int j = 0; j < n; j++) ex[j] = (r * 37 + j * 11 + a * 5) % E;
                ColdRd rd; memset(&rd, 0, sizeof rd);
                size_t tot = 0;
                for (int j = 0; j < n; j++) {
                    const Mat *w[3] = { &L->eg[ex[j]], &L->eu[ex[j]], &L->ed[ex[j]] };
                    const size_t rows[3] = { (size_t)c->hidden, (size_t)c->hidden, (size_t)d };
                    for (int k = 0; k < 3; k++) { rd.p[rd.k] = w[k]->q; rd.n[rd.k] = rows[k] * w[k]->stride; tot += rd.n[rd.k]; rd.k++; }
                }
                rd.chunk = 65536;
                const int nch = (int)((tot + rd.chunk - 1) / rd.chunk);
                double t0 = now_sec();
                if (r & 1) { moe_cpu_multi(m, L, ex, zero, n, 1, x, out); tk += pass ? now_sec() - t0 : 0; t0 = now_sec(); pool_for(cold_rd_job, &rd, nch, 1); tr += pass ? now_sec() - t0 : 0; }
                else { pool_for(cold_rd_job, &rd, nch, 1); tr += pass ? now_sec() - t0 : 0; t0 = now_sec(); moe_cpu_multi(m, L, ex, zero, n, 1, x, out); tk += pass ? now_sec() - t0 : 0; }
                if (pass) bytes += (double)tot;
            }
        printf("coldprobe: n=%2d especialistas  kernel %.1f us/especialista %.1f GB/s | leitura simples %.1f us/especialista %.1f GB/s | kernel/leitura %.2fx\n",
               n, 1e6 * tk / (R * n), bytes / tk / 1e9, 1e6 * tr / (R * n), bytes / tr / 1e9, tk / tr);
    }
    return 0;
}
