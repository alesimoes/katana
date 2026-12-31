/* ---------- tools/holdtest: so texto: o que "elmo debaixo do braco" vira, e quais palavras do pedido ninguem entende (src/body/hold_words.c) ----------
 * gcc -Isrc tools/holdtest/main.c -o holdtest && ./holdtest            as frases daqui; ./holdtest "frase"  mostra uma */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdarg.h>
#include "body/human_words.c"
#include "body/hold_words.c"
static void show(const char *s, char *o, size_t cap) {      /* "elmo@arm:L" separados por espaco, e depois de | as palavras que sobram */
    char t[2000]; hw_plain(s, t, sizeof t); for (char *c = t; *c; c++) *c = (char)tolower((unsigned char)*c); HkItem v[HK_MAX]; const int n = hk_read(t, v, HK_MAX, 1); size_t k = 0; o[0] = 0; for (int i = 0; i < n; i++) k += (size_t)snprintf(o + k, cap - k, "%s%s@%s%s:%c", i ? "; " : "", v[i].what, v[i].place[0] ? v[i].place : "?", v[i].two ? "2" : "", v[i].side ? v[i].side : '-'); char w[400]; char u[1500] = ""; hw_undone(t, u, sizeof u); hw_left(t, w, sizeof w); k += (size_t)snprintf(o + k, cap - k, " |"); for (char *l = strtok(u, "\n"); l; l = strtok(NULL, "\n")) k += (size_t)snprintf(o + k, cap - k, " %s /", l + 26);
}
static const char *const T[][2] = {
    {"cavaleiro com o elmo debaixo do bra\303\247o", "elmo@arm:L"}, {"um cavaleiro medieval de armadura, elmo debaixo do bra\303\247o direito", "elmo@arm:R"}, {"cavaleiro segurando o capacete embaixo do bra\303\247o esquerdo e a espada na m\303\243o direita", "capacete@arm:L; espada@hand:R"},
    {"knight with his helmet under his left arm", "helmet@arm:L"}, {"a knight holding a helmet under one arm and a sword in the other hand", "helmet@arm:L; sword@hand:R"}, {"guerreira com espada e escudo", "espada@?:R; escudo@?:L"}, {"guerreiro com espada na cintura e arco nas costas", "espada@waist:-; arco@back:-"},
    {"mulher segurando um livro", "livro@?:R"}, {"homem com uma x\303\255cara na m\303\243o esquerda", "xicara@hand:L"}, {"homem segurando na m\303\243o esquerda uma tocha", "tocha@hand:L"}, {"professora com um livro debaixo do bra\303\247o e uma ma\303\247\303\243 na outra m\303\243o", "livro@arm:L; maca@hand:R"},
    {"homem carregando uma caixa com as duas m\303\243os", "caixa@hand2:R"}, {"pirata com um papagaio no ombro", "papagaio@shoulder:-"}, {"mulher segura e confiante de vestido", ""}, {"mulher com as m\303\243os na cintura", ""}, {"homem com tatuagem nas costas", ""}, {"cavaleiro sem espada", ""}, {"homem forte de 40 anos, cabelo preto curto, camiseta branca e jeans", ""}, {"woman holding a bow in her left hand", "bow@hand:L"},
    {"file0 na mao direita", "file0@hand:R"}, {"elmo na cabe\303\247a", "elmo@head:-"}, {"soldado empunhando um fuzil", "fuzil@?:R"}, {"rei com coroa e cetro na m\303\243o", "cetro@hand:R"},
};
int main(int argc, char **argv) {
    char o[3000]; int bad = 0; if (argc > 1) { for (int i = 1; i < argc; i++) { show(argv[i], o, sizeof o); printf("%s\n   %s\n", argv[i], o); } return 0; }
    for (size_t i = 0; i < sizeof T / sizeof *T; i++) { show(T[i][0], o, sizeof o); char *e = strstr(o, " |"); if (e) *e = 0; const int ok = !strcmp(o, T[i][1]); bad += !ok; if (!ok) printf("FAIL %s\n   got  %s\n   want %s\n", T[i][0], o, T[i][1]); }
    printf("%d of %d phrases\n", (int)(sizeof T / sizeof *T) - bad, (int)(sizeof T / sizeof *T)); return bad != 0;
}
