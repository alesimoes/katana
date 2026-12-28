/* Produto de matrizes C += A*B em blocos: cada bloco cabe na cache, e o laco interno (ordem i-k-j) anda por linhas,
 * o que o compilador vetoriza. Mesma conta O(n^3) da versao ingenua, muito menos faltas de cache. */
#include <stddef.h>

#define MM_B 64                       /* 3 blocos de 64x64 floats = 48 KiB: ajuste para L1/L2 */
static size_t mm_min(size_t a, size_t b) { return a < b ? a : b; }
/* A [n][m], B [m][p], C [n][p], por linhas, sem sobreposicao; zere C antes para ter C = A*B */
void matmul(const float *restrict a, const float *restrict b, float *restrict c, size_t n, size_t m, size_t p) {
    for (size_t ii = 0; ii < n; ii += MM_B) for (size_t kk = 0; kk < m; kk += MM_B) for (size_t jj = 0; jj < p; jj += MM_B)
        for (size_t i = ii; i < mm_min(ii + MM_B, n); i++) for (size_t k = kk; k < mm_min(kk + MM_B, m); k++) {
            const float x = a[i * m + k]; const float *r = b + k * p; float *o = c + i * p;
            for (size_t j = jj, e = mm_min(jj + MM_B, p); j < e; j++) o[j] += x * r[j];
        }
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    static float a[150 * 150], b[150 * 150], c[150 * 150]; const int d[][3] = {{1, 1, 1}, {3, 70, 5}, {64, 64, 64}, {65, 130, 129}, {150, 1, 150}, {0, 5, 5}};
    for (int i = 0; i < 150 * 150; i++) { a[i] = (float)(i * 7 % 13 - 6); b[i] = (float)(i * 11 % 17 - 8); }
    for (int t = 0; t < 6; t++) {
        int n = d[t][0], m = d[t][1], p = d[t][2]; memset(c, 0, sizeof c); matmul(a, b, c, (size_t)n, (size_t)m, (size_t)p);
        for (int i = 0; i < n; i++) for (int j = 0; j < p; j++) { float s = 0; for (int k = 0; k < m; k++) s += a[i * m + k] * b[k * p + j]; assert(c[i * p + j] == s); }     /* inteiros pequenos: exato */
    }
    puts("ok"); return 0;
}
