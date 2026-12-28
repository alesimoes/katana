/* ---------- defense/module.c: ponto de entrada unico do modulo de defesa contra pragas (docs/malware.md) ----------
 * Quem inclui este arquivo e src/modules/malware.c, que declara a ferramenta, o comando e o fechamento para o registro (docs/modules.md).
 * Precisa antes: compute/hash.c (SHA), vision/png.c (inflate), compute/deflate.c e os auxiliares das ferramentas do agente. */
#include "av_text.c"        /* saida com teto, limpeza de texto */
#include "av_kb.c"          /* tecnicas do ATT&CK e detalhe por familia */
#include "av_ref.c"         /* familias, guias e busca: em qualquer sistema */
#ifndef _WIN32
#include "av_all.c"         /* varredura, analise, persistencia, comportamento, ransomware, quarentena, prevencao */
#else
static void av_rules_of(AvOut *o, const char *family, const char *id) { (void)o; (void)family; (void)id; }
#endif
#include "av_tool.c"        /* ferramenta e linha de comando */
