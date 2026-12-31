/* ---------- studio/asked.c: quais campos do pedido a parte leu ----------
 * Cada parte do estudio tem o seu leitor de JSON; todos avisam aqui o nome do campo que acharam. No fim, o campo do pedido que ninguem leu vira uma
 * linha NOT DONE: sem isso, {"kind":"house","chimney":"tall"} saia sem chamine e sem uma palavra (src/studio/part.c). */
#ifndef STUDIO_ASKED
#define STUDIO_ASKED
static uint8_t g_asked[512]; static int g_asked_on;
static uint32_t asked_at(const char *k) { uint32_t h = 2166136261u; for (; *k; k++) h = (h ^ (unsigned char)*k) * 16777619u; return (h ^ h >> 15) & 4095; }
static void asked_got(const char *k) { if (g_asked_on) { const uint32_t h = asked_at(k); g_asked[h >> 3] |= (uint8_t)(1 << (h & 7)); } }
static int asked_was(const char *k) { const uint32_t h = asked_at(k); return g_asked[h >> 3] >> (h & 7) & 1; }
#endif
