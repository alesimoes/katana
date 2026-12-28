/* advcrypto/adv_ufdecoder.c: decodificador union-find (Delfosse e Nickerson, 2017/2021) para o codigo torico.
 *   Codigo torico L x L: 2 L^2 qubits nas arestas de uma grade periodica; os estabilizadores de vertice detectam erros Z
 *   (um defeito em cada ponta de uma cadeia de erros). O decodificador:
 *   1. crescimento: cada aglomerado com numero impar de defeitos cresce meia aresta em todas as direcoes, ao mesmo tempo
 *      que os outros impares; aresta crescida por inteiro junta os aglomerados das pontas (union-find com compressao de
 *      caminho e uniao por tamanho); para quando todos os aglomerados sao pares;
 *   2. descascamento (peeling, decodificador de apagamento em tempo linear): floresta geradora das arestas crescidas e,
 *      das folhas para a raiz, cada aresta cuja ponta folha tem defeito entra na correcao e leva o defeito para o pai.
 *   Quase linear (alfa inversa de Ackermann) contra O(n^3) do emparelhamento de peso minimo de phys_surface.c, com limiar
 *   um pouco menor (cerca de 9,9% contra 10,3% para ruido independente sem erro de medida).
 *   Falha logica: o residuo (erro + correcao) e um ciclo; se cruza um corte do toro um numero impar de vezes, da a volta.
 * AVISO: codigo de estudo; crescimento uniforme simples (sem a ordem por tamanho do artigo), so ruido de codigo (medidas
 * perfeitas). */

#define ADUF_LMAX 32
typedef struct {
    int L, nv, ne;
    int par[ADUF_LMAX * ADUF_LMAX], sz[ADUF_LMAX * ADUF_LMAX], odd[ADUF_LMAX * ADUF_LMAX];
    uint8_t grow[2 * ADUF_LMAX * ADUF_LMAX], touched[ADUF_LMAX * ADUF_LMAX], defect[ADUF_LMAX * ADUF_LMAX];
} AdUf;
/* arestas: horizontal (x,y)-(x+1,y) = y L + x ; vertical (x,y)-(x,y+1) = L^2 + y L + x */
static void aduf_ends(int L, int e, int *u, int *v) {
    if (e < L * L) { int y = e / L, x = e % L; *u = y * L + x; *v = y * L + (x + 1) % L; }
    else { e -= L * L; int y = e / L, x = e % L; *u = y * L + x; *v = ((y + 1) % L) * L + x; }
}
static void aduf_inc(int L, int v, int out[4]) {                       /* as 4 arestas de um vertice */
    int y = v / L, x = v % L;
    out[0] = y * L + x; out[1] = y * L + (x + L - 1) % L; out[2] = L * L + y * L + x; out[3] = L * L + ((y + L - 1) % L) * L + x;
}
static int aduf_find(AdUf *u, int a) { while (u->par[a] != a) { u->par[a] = u->par[u->par[a]]; a = u->par[a]; } return a; }
static void aduf_union(AdUf *u, int a, int b) {
    a = aduf_find(u, a); b = aduf_find(u, b);
    if (a == b) return;
    if (u->sz[a] < u->sz[b]) { int t = a; a = b; b = t; }
    u->par[b] = a; u->sz[a] += u->sz[b]; u->odd[a] ^= u->odd[b];
}
/* sindrome a partir do erro (um bit por aresta) */
static void aduf_syndrome(int L, const uint8_t *err, uint8_t *syn) {
    memset(syn, 0, (size_t)L * L);
    for (int e = 0; e < 2 * L * L; e++) if (err[e]) { int a, b; aduf_ends(L, e, &a, &b); syn[a] ^= 1; syn[b] ^= 1; }
}
/* decodifica: corr recebe a correcao (um bit por aresta) */
static void aduf_decode(int L, const uint8_t *syn, uint8_t *corr) {
    static AdUf u; int nv = L * L, ne = 2 * L * L, inc[4];
    u.L = L; u.nv = nv; u.ne = ne;
    for (int v = 0; v < nv; v++) { u.par[v] = v; u.sz[v] = 1; u.odd[v] = syn[v]; u.touched[v] = syn[v]; u.defect[v] = syn[v]; }
    memset(u.grow, 0, (size_t)ne);
    /* 1. crescimento */
    static int oddsnap[ADUF_LMAX * ADUF_LMAX], fused[2 * ADUF_LMAX * ADUF_LMAX];
    for (int round = 0; round < 4 * L; round++) {
        int any = 0, nf = 0;
        for (int v = 0; v < nv; v++) { oddsnap[v] = u.touched[v] && u.odd[aduf_find(&u, v)]; any |= oddsnap[v]; }
        if (!any) break;
        for (int v = 0; v < nv; v++) if (oddsnap[v]) {
            aduf_inc(L, v, inc);
            for (int k = 0; k < 4; k++) if (u.grow[inc[k]] < 2) { u.grow[inc[k]]++; if (u.grow[inc[k]] == 2) fused[nf++] = inc[k]; }
        }
        for (int i = 0; i < nf; i++) { int a, b; aduf_ends(L, fused[i], &a, &b); u.touched[a] = u.touched[b] = 1; aduf_union(&u, a, b); }
    }
    /* 2. descascamento: floresta geradora (busca em largura) e folhas primeiro */
    static int order[ADUF_LMAX * ADUF_LMAX], pedge[ADUF_LMAX * ADUF_LMAX], parent[ADUF_LMAX * ADUF_LMAX]; static uint8_t seen[ADUF_LMAX * ADUF_LMAX];
    int no = 0;
    memset(seen, 0, (size_t)nv); memset(corr, 0, (size_t)ne);
    for (int s = 0; s < nv; s++) if (u.touched[s] && !seen[s]) {
        int head = no; seen[s] = 1; parent[s] = -1; pedge[s] = -1; order[no++] = s;
        while (head < no) {
            int v = order[head++]; aduf_inc(L, v, inc);
            for (int k = 0; k < 4; k++) if (u.grow[inc[k]] == 2) {
                int a, b, w; aduf_ends(L, inc[k], &a, &b); w = a == v ? b : a;
                if (!seen[w]) { seen[w] = 1; parent[w] = v; pedge[w] = inc[k]; order[no++] = w; }
            }
        }
    }
    for (int i = no - 1; i >= 0; i--) {
        int v = order[i];
        if (pedge[v] >= 0 && u.defect[v]) { corr[pedge[v]] ^= 1; u.defect[v] = 0; u.defect[parent[v]] ^= 1; }
    }
}
/* 1 se o residuo da a volta no toro (falha logica) */
static int aduf_logical(int L, const uint8_t *err, const uint8_t *corr) {
    int wx = 0, wy = 0;
    for (int y = 0; y < L; y++) wx ^= err[y * L + L - 1] ^ corr[y * L + L - 1];                 /* horizontais que cruzam x = L-1 -> 0 */
    for (int x = 0; x < L; x++) wy ^= err[L * L + (L - 1) * L + x] ^ corr[L * L + (L - 1) * L + x];
    return wx || wy;
}
/* residuo sem defeitos (a correcao zera a sindrome)? */
static int aduf_clean(int L, const uint8_t *err, const uint8_t *corr) {
    uint8_t r[2 * ADUF_LMAX * ADUF_LMAX], s[ADUF_LMAX * ADUF_LMAX];
    for (int e = 0; e < 2 * L * L; e++) r[e] = err[e] ^ corr[e];
    aduf_syndrome(L, r, s);
    for (int v = 0; v < L * L; v++) if (s[v]) return 0;
    return 1;
}
static double aduf_rate(int L, double p, int shots) {
    uint8_t err[2 * ADUF_LMAX * ADUF_LMAX], syn[ADUF_LMAX * ADUF_LMAX], corr[2 * ADUF_LMAX * ADUF_LMAX]; int fail = 0;
    uint64_t thr = (uint64_t)(p * 18446744073709551616.0);
    for (int s = 0; s < shots; s++) {
        for (int e = 0; e < 2 * L * L; e++) err[e] = adv_rand64() < thr;
        aduf_syndrome(L, err, syn); aduf_decode(L, syn, corr);
        if (!aduf_clean(L, err, corr) || aduf_logical(L, err, corr)) fail++;
    }
    return (double)fail / shots;
}

static void adv_ufdecoder_test(void) {
    adv_t_group = "uf-decoder";
    uint8_t err[2 * ADUF_LMAX * ADUF_LMAX], syn[ADUF_LMAX * ADUF_LMAX], corr[2 * ADUF_LMAX * ADUF_LMAX];
    /* garantia: corrige todo erro de peso <= (d - 1)/2; d = L no codigo torico. Exaustivo em L = 5 (peso <= 2) e L = 7 (peso <= 3) */
    for (int L = 5; L <= 7; L += 2) {
        int ne = 2 * L * L, t = (L - 1) / 2, ok = 1; long n = 0;
        int idx[4];
        for (int w = 1; w <= t && ok; w++) {
            for (int i = 0; i < w; i++) idx[i] = i;
            for (;;) {
                memset(err, 0, (size_t)ne); for (int i = 0; i < w; i++) err[idx[i]] = 1;
                aduf_syndrome(L, err, syn); aduf_decode(L, syn, corr); n++;
                if (!aduf_clean(L, err, corr) || aduf_logical(L, err, corr)) { ok = 0; break; }
                int i = w - 1; while (i >= 0 && idx[i] == ne - w + i) i--;
                if (i < 0) break;
                idx[i]++; for (int j = i + 1; j < w; j++) idx[j] = idx[j - 1] + 1;
            }
        }
        char nm[128]; snprintf(nm, sizeof nm, "L = %d: every one of the %ld errors of weight <= %d is corrected (the (d-1)/2 guarantee)", L, n, t);
        adv_check(ok, nm);
    }
    /* um erro de peso L em linha reta da a volta: a sindrome e vazia e o decodificador nao pode ver (distancia = L) */
    { int L = 5; memset(err, 0, sizeof err); for (int x = 0; x < L; x++) err[x] = 1; aduf_syndrome(L, err, syn); aduf_decode(L, syn, corr);
      adv_check(aduf_logical(L, err, corr), "a straight chain of L errors is an undetectable logical operator (distance L)"); }
    /* limiar: abaixo dele, L maior falha menos; acima, falha mais */
    double lo5 = aduf_rate(5, 0.03, 4000), lo13 = aduf_rate(13, 0.03, 4000), hi5 = aduf_rate(5, 0.16, 4000), hi13 = aduf_rate(13, 0.16, 4000);
    if (adv_t_verbose) printf("       logical failure: p=3%%: L5 %.4f L13 %.4f; p=16%%: L5 %.4f L13 %.4f\n", lo5, lo13, hi5, hi13);
    adv_check(lo13 < lo5 && hi13 > hi5, "threshold behaviour: at p = 3% L = 13 fails less than L = 5; at p = 16% it fails more");
    double a5 = aduf_rate(5, 0.08, 6000), a13 = aduf_rate(13, 0.08, 6000), b5 = aduf_rate(5, 0.12, 6000), b13 = aduf_rate(13, 0.12, 6000);
    if (adv_t_verbose) printf("       logical failure: p=8%%: L5 %.4f L13 %.4f; p=12%%: L5 %.4f L13 %.4f\n", a5, a13, b5, b13);
    adv_check(a13 < a5 && b13 > b5, "the curves cross between p = 8% and p = 12% (published union-find threshold: about 9.9%)");
}
