/* ---------- perf/cmp.c: antes e depois, com medidas alternadas ----------
 * Cada par roda A e B em ordem sorteada, para que a carga da maquina, a temperatura e a frequencia caiam igual nos dois. O resultado e a
 * mediana da razao B/A dos pares, com intervalo de 95% pelas estatisticas de ordem (nao supoe distribuicao normal). */
static int pf_dcmp(const void *a, const void *b) { const double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }
/* mediana e intervalo; devolve a confianca real do intervalo (menor que 0,95 so com menos de 6 pares) */
static double pf_median(const double *v, int n, double *md, double *lo, double *hi) {
    double *s = (double *)malloc((size_t)n * sizeof *s); if (!s) { *md = *lo = *hi = 1; return 0; }
    memcpy(s, v, (size_t)n * sizeof *s); qsort(s, (size_t)n, sizeof *s, pf_dcmp); *md = n & 1 ? s[n / 2] : (s[n / 2 - 1] + s[n / 2]) / 2;
    double p = pow(.5, n), cum = p; int k = 0; while (k + 1 < n / 2 && cum + p * (n - k) / (k + 1) <= .025) { p = p * (n - k) / (k + 1); cum += p; k++; }      /* k valores fora de cada lado */
    *lo = s[k]; *hi = s[n - 1 - k]; free(s); return 1 - 2 * cum;
}
static uint64_t pf_fhash(const char *path, long *size) { FILE *f = fopen(path, "rb"); uint64_t h = 1469598103934665603ull; *size = 0; if (!f) return 0; unsigned char b[65536]; size_t k; while ((k = fread(b, 1, sizeof b, f)) > 0) { *size += (long)k; for (size_t i = 0; i < k; i++) h = (h ^ b[i]) * 1099511628211ull; } fclose(f); return h; }
static int pf_compare(const PfReq *r, PfOut *o) {
    if (!r->command || !*r->command || !r->other || !*r->other) return pf_err("compare needs command (the version before) and other (the version after): two commands that do the same work");
    int want = r->runs > 0 ? (int)r->runs : 15; if (want > 200) want = 200; if (want < 6) want = 6;
    const double lim = r->seconds > 0 ? (double)(r->seconds > 1800 ? 1800 : r->seconds) : 120, t0 = pf_now(); const char *cmd[2] = {r->command, r->other}; char t[2][300]; if (!pf_tmp(t[0], sizeof t[0])) return 0; if (!pf_tmp(t[1], sizeof t[1])) { unlink(t[0]); return 0; }
    double *w[2], *u[2]; double *m = (double *)calloc((size_t)want * 6, sizeof *m); if (!m) { unlink(t[0]); unlink(t[1]); return pf_err("out of memory"); } w[0] = m; w[1] = m + want; u[0] = m + 2 * want; u[1] = m + 3 * want; double *q = m + 4 * want, *qu = m + 5 * want;
    uint64_t hs[2] = {0, 0}; long sz[2] = {0, 0}; int unst[2] = {0, 0}, n = 0, ok = 1, stop = 0; unsigned rng = (unsigned)getpid() * 2654435761u ^ (unsigned)time(NULL); struct rusage ru; double wm = 0; long rss[2] = {0, 0};
    for (int i = -1; i < want && ok && !stop; i++) {      /* a volta -1 aquece os caches e o disco: fora da conta */
        rng = rng * 1664525u + 1013904223u; const int f = (int)(rng >> 30 & 1); double W[2], U[2];
        for (int k = 0; k < 2 && ok; k++) {
            const int c = k ^ f; double sy; int rc; ok = pf_run1(cmd[c], t[c], lim, &W[c], &U[c], &sy, &rc, &ru); if (!ok) break;
            U[c] += sy; if (ru.ru_maxrss > rss[c]) rss[c] = ru.ru_maxrss;
            if (rc) { pf_p(o, "error: the command %s failed with exit code %d, so there is nothing to compare: %s\n", c ? "after (other)" : "before (command)", rc, cmd[c]); pf_tail(t[c], o, "End of its output:"); free(m); unlink(t[0]); unlink(t[1]); return 1; }
            long z; const uint64_t h = pf_fhash(t[c], &z); if (i < 0) { hs[c] = h; sz[c] = z; } else if (h != hs[c]) unst[c] = 1;
        }
        if (!ok) break;
        if (i >= 0) { w[0][n] = W[0]; w[1][n] = W[1]; u[0][n] = U[0]; u[1][n] = U[1]; q[n] = W[1] / W[0]; qu[n] = U[0] > 0 ? U[1] / U[0] : 1; n++; } else wm = W[0] + W[1];
        if (n >= 6 && pf_now() - t0 + wm > lim) stop = 1;
        if (n < 6 && pf_now() - t0 > lim) { ok = pf_err("the two commands take %.1f s per pair: 6 pairs do not fit in %.0f s. Use a smaller input or a larger seconds=", wm, lim); }
    }
    unlink(t[0]); unlink(t[1]); if (!ok) { free(m); return 0; }
    double md, lo, hi, mu, lu, hu, a, b, x, y; const double conf = pf_median(q, n, &md, &lo, &hi); pf_median(qu, n, &mu, &lu, &hu); pf_p(o, "COMPARISON (measured): %d pairs, order drawn at random in each pair, one warm-up pair discarded\n  before: %s\n  after:  %s\n", n, cmd[0], cmd[1]); if (stop && n < want) pf_p(o, "  (stopped at the time limit; %d pairs were asked for)\n", want); pf_loadnote(o);
    for (int k = 0; k < 2; k++) { pf_median(w[k], n, &a, &x, &y); double mn = w[k][0], c, d, e; for (int i = 1; i < n; i++) if (w[k][i] < mn) mn = w[k][i]; pf_median(u[k], n, &c, &d, &e); pf_p(o, "  %s  wall: median %.4f s, fastest %.4f s   CPU: median %.4f s   peak memory %ld KB\n", k ? "after " : "before", a, mn, c, rss[k]); }
    for (int i = 0; i + 1 < n; i++) q[i] = fabs(log(w[0][i + 1] / w[0][i])); pf_median(q, n - 1, &b, &x, &y);
    pf_p(o, "Wall time, after / before: %.3f (%.0f%% interval %.3f to %.3f)\nCPU time, after / before: %.3f (interval %.3f to %.3f)\nNoise: two runs of the same \"before\" differ by %.1f%% (median)\n", md, floor(100 * conf), lo, hi, mu, lu, hu, 100 * (exp(b) - 1));
    if (hi < 1) pf_p(o, "Result: the version after is faster: %.1f%% less wall time (between %.1f%% and %.1f%%).\n", 100 * (1 - md), 100 * (1 - hi), 100 * (1 - lo));
    else if (lo > 1) pf_p(o, "Result: the version after is SLOWER: %.1f%% more wall time (between %.1f%% and %.1f%%).\n", 100 * (md - 1), 100 * (lo - 1), 100 * (hi - 1));
    else pf_p(o, "Result: no difference shown. The interval includes 1, so these runs cannot tell the two apart%s. More pairs (runs=) or more work per run narrow it.\n", hu < 1 || lu > 1 ? " by wall time (the CPU time does differ, see above)" : "");
    if (hi < 1 && lu > 1) pf_p(o, "It uses more CPU time in total: the gain comes from more threads.\n");
    if (wm < .02) pf_p(o, "Each run takes less than 10 ms: starting the process is a large part of that. Repeat the work inside the program to measure the code itself.\n");
    if (unst[0] || unst[1]) pf_p(o, "The output of %s changes from run to run, so the outputs were not compared.\n", unst[0] && unst[1] ? "both versions" : unst[0] ? "the version before" : "the version after"); else if (hs[0] != hs[1] || sz[0] != sz[1]) pf_p(o, "WARNING: the two versions print DIFFERENT output (%ld and %ld bytes). Check that the change did not break the result before keeping it.\n", sz[0], sz[1]); else pf_p(o, "Both versions print the same output (%ld bytes).\n", sz[0]);
    free(m); return 1;
}
