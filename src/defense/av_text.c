/* ---------- defense/av_text.c: saida com teto e limpeza de texto ----------
 * So C comum, sem chamada do sistema: e o que o catalogo (av_ref.c, av_kb.c) usa, e por isso ele funciona tambem no Windows. */
#include <stdarg.h>
#define AV_TAIL 900                 /* bytes da saida reservados para o aviso final */
#define AV_NOTE "This does not replace an antivirus with an updated database. No alert does not prove the machine is clean: katana has no feed of new threats, reads only what its rules describe, and a rootkit can hide from any program running on the infected system."

/* ---- saida com teto: o corpo para antes do aviso final, que sempre cabe ---- */
typedef struct { char *p; size_t cap, n; int cut; } AvOut;
static void av_vput(AvOut *o, size_t keep, const char *fmt, va_list a) {
    if (o->cut && keep) return;
    if (o->cap <= o->n + keep + 1) { o->cut = 1; return; }
    const size_t room = o->cap - o->n - keep;
    const int k = vsnprintf(o->p + o->n, room, fmt, a);
    if (k < 0) return;
    if ((size_t)k >= room) { o->p[o->n] = 0; if (keep) { o->cut = 1; return; } o->n = strlen(o->p); return; }      /* linha que nao cabe inteira nao entra */
    o->n += (size_t)k;
}
__attribute__((format(printf, 2, 3))) static void av_p(AvOut *o, const char *fmt, ...) { va_list a; va_start(a, fmt); av_vput(o, AV_TAIL, fmt, a); va_end(a); }
__attribute__((format(printf, 2, 3))) static void av_last(AvOut *o, const char *fmt, ...) { va_list a; va_start(a, fmt); av_vput(o, 0, fmt, a); va_end(a); }
static void av_end(AvOut *o, int limits) {
    if (o->cut) av_last(o, "[output cut: narrow the path to see the rest]\n");
    if (limits) av_last(o, "\n%s\n", AV_NOTE);
}
__attribute__((format(printf, 2, 3))) static int av_err(AvOut *o, const char *fmt, ...) {
    va_list a; o->n = 0; o->cut = 0; av_last(o, "error: "); va_start(a, fmt); av_vput(o, 0, fmt, a); va_end(a); return 1;
}

/* ---- texto: nome e trecho de arquivo hostil nunca saem crus. Controle vira '?'; UTF-8 passa, menos as marcas de direcao (U+202A-E, U+2066-9),
 * que servem para mostrar "exe.pdf" no lugar de "fdp.exe" ---- */
static int av_bidi(const unsigned char *s) { return s[0] == 0xE2 && ((s[1] == 0x80 && s[2] >= 0xAA && s[2] <= 0xAE) || (s[1] == 0x81 && s[2] >= 0xA6 && s[2] <= 0xA9)); }
static const char *av_clean(char *dst, size_t cap, const char *src, size_t n) {
    size_t o = 0;
    for (size_t i = 0; i < n && src[i] && o + 5 < cap; i++) {
        const unsigned char c = (unsigned char)src[i];
        if (c >= 0x80 && i + 2 < n && av_bidi((const unsigned char *)src + i)) { memcpy(dst + o, "[?]", 3); o += 3; i += 2; continue; }
        dst[o++] = c < 32 || c == 127 ? '?' : (char)c;
    }
    dst[o] = 0;
    return dst;
}
#define AV_CLEAN(s) av_clean((char[700]){0}, 700, (s), strlen(s))
/* tira o '~' que quebra no fonte os textos procurados em arquivos alheios: sem isso o proprio katana casaria com as regras */
static const char *av_un(const char *s) { static char b[8][120]; static int k; char *o = b[k = (k + 1) & 7]; size_t n = 0; for (; *s && n < 119; s++) if (*s != '~') o[n++] = *s; o[n] = 0; return o; }
static int av_lo(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
/* procura sem diferenciar maiusculas em bytes quaisquer; -1 se nao ha */
static long av_ifind(const void *hay, size_t n, const char *needle) {
    const uint8_t *h = hay; const size_t k = strlen(needle); if (!k || n < k) return -1;
    const int a = av_lo((unsigned char)needle[0]);
    for (size_t i = 0; i + k <= n; i++) {
        if (av_lo(h[i]) != a) continue;
        size_t j = 1; while (j < k && av_lo(h[i + j]) == av_lo((unsigned char)needle[j])) j++;
        if (j == k) return (long)i;
    }
    return -1;
}
static int av_iends(const char *s, const char *suf) { const size_t a = strlen(s), b = strlen(suf); return a >= b && !strcasecmp(s + a - b, suf); }
static const char *av_basename(const char *p) { const char *b = strrchr(p, '/'); return b ? b + 1 : p; }
static const char *av_ext(const char *name) { const char *b = av_basename(name), *d = strrchr(b, '.'); return d && d != b ? d : ""; }
