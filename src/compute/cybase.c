/* ---------- compute: base das codificacoes e da criptografia (docs/compute/crypto-classic.md) ----------
 * Tudo aqui e escrito do zero, so com a libc. AVISO: nao foi auditado. Onde o codigo tenta tempo constante o comentario diz; em nenhum
 * lugar isso e garantido (o compilador pode desfazer). Prefixo cy_ em tudo; as funcoes devolvem 1 (certo) ou 0 (erro).
 * Entra cedo em katana.c (com hash.c e kdf.c), porque o motor, o agente e auth/ usam os mesmos resumos. */
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
unsigned char __stdcall SystemFunction036(void *, unsigned long);      /* RtlGenRandom, advapi32; devolve BOOLEAN, de 1 byte */
#else
#include <unistd.h>
#include <sys/random.h>
#endif
typedef unsigned __int128 CyU128;

/* apaga segredos da memoria; a barreira impede o compilador de tirar o memset */
static void cy_wipe(void *p, size_t n) { if (p && n) { memset(p, 0, n); __asm__ __volatile__("" : : "r"(p) : "memory"); } }
/* compara sem parar na primeira diferenca */
static int cy_eq(const void *a, const void *b, size_t n) {
    const volatile uint8_t *x = a, *y = b; unsigned d = 0;
    for (size_t i = 0; i < n; i++) d |= (unsigned)(x[i] ^ y[i]);
    return d == 0;
}
/* aleatoriedade: so a do sistema; sem ela, erro (nunca um substituto) */
static int cy_random(void *buf, size_t n) {
    uint8_t *p = buf;
#ifdef _WIN32
    while (n) { const unsigned long k = n > (1u << 20) ? (1u << 20) : (unsigned long)n; if (!SystemFunction036(p, k)) return 0; p += k; n -= k; }
    return 1;
#elif defined(__APPLE__)
    while (n) { const size_t k = n > 256 ? 256 : n; if (getentropy(p, k) != 0) return 0; p += k; n -= k; }
    return 1;
#else
    while (n) {
        const ssize_t k = getrandom(p, n > (1u << 20) ? (1u << 20) : n, 0);
        if (k < 0) { if (errno == EINTR) continue; return 0; }
        p += k; n -= (size_t)k;
    }
    return 1;
#endif
}
/* bytes que crescem; ao crescer e ao soltar a memoria antiga e apagada, porque pode guardar segredo */
typedef struct { uint8_t *p; size_t n, cap; } CyBuf;
static void cy_free(CyBuf *b) { if (b->p) { cy_wipe(b->p, b->cap); free(b->p); } b->p = NULL; b->n = b->cap = 0; }
static uint8_t *cy_room(CyBuf *b, size_t k) {      /* espaco para mais k bytes (e um zero no fim) */
    if (b->n + k + 1 > b->cap) {
        size_t c = b->cap ? b->cap : 64; while (c < b->n + k + 1) c *= 2;
        uint8_t *q = malloc(c); if (!q) die("sem memoria");
        if (b->n) memcpy(q, b->p, b->n);
        if (b->p) { cy_wipe(b->p, b->cap); free(b->p); }
        b->p = q; b->cap = c;
    }
    return b->p + b->n;
}
static void cy_add(CyBuf *b, const void *p, size_t n) { uint8_t *d = cy_room(b, n); if (n) memcpy(d, p, n); b->n += n; b->p[b->n] = 0; }
static void cy_put(CyBuf *b, unsigned c) { uint8_t *d = cy_room(b, 1); *d = (uint8_t)c; b->n++; b->p[b->n] = 0; }
static void cy_str(CyBuf *b, const char *s) { cy_add(b, s, strlen(s)); }

static uint32_t cy_r32le(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t cy_r32be(const uint8_t *p) { return (uint32_t)p[3] | (uint32_t)p[2] << 8 | (uint32_t)p[1] << 16 | (uint32_t)p[0] << 24; }
static uint64_t cy_r64le(const uint8_t *p) { return (uint64_t)cy_r32le(p) | (uint64_t)cy_r32le(p + 4) << 32; }
static uint64_t cy_r64be(const uint8_t *p) { return (uint64_t)cy_r32be(p) << 32 | cy_r32be(p + 4); }
static void cy_w32le(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }
static void cy_w32be(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (24 - 8 * i)); }
static void cy_w64le(uint8_t *p, uint64_t v) { for (int i = 0; i < 8; i++) p[i] = (uint8_t)(v >> (8 * i)); }
static void cy_w64be(uint8_t *p, uint64_t v) { for (int i = 0; i < 8; i++) p[i] = (uint8_t)(v >> (56 - 8 * i)); }
static uint32_t cy_rol32(uint32_t v, int n) { return v << n | v >> (32 - n); }
static uint32_t cy_ror32(uint32_t v, int n) { return v >> n | v << (32 - n); }
static uint64_t cy_ror64(uint64_t v, int n) { return v >> n | v << (64 - n); }
#include "compute/cytables.inc"
