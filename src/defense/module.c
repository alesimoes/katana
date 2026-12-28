/* ---------- defense/module.c: ponto de entrada unico do modulo de defesa contra pragas (docs/malware.md) ----------
 * Quem inclui este arquivo e src/modules/malware.c, que declara a ferramenta, o comando e o fechamento para o registro (docs/modules.md).
 * Precisa antes: compute/hash.c (SHA), vision/png.c (inflate), compute/deflate.c e os auxiliares das ferramentas do agente. */
#ifndef _WIN32
#include "av_all.c"         /* varredura, persistencia, ransomware, quarentena, catalogo */
#endif
#include "av_tool.c"        /* ferramenta e linha de comando */
