/* ---------- studio/gen: gerar pronto, com a qualidade no codigo (docs/studio/generate.md) ----------
 * Usa a malha e o GLB de studio/import e as classes de studio/parts.c. Prefixos sn_ (encadeamento), sd_ (subdivisao), sr_ (relevo). */
#include "studio/gen/profile.c"      /* numeros por tipo e papel; palavras da descricao */
#include "studio/gen/subdiv.c"       /* Loop e Catmull-Clark */
#include "studio/gen/relief.c"       /* microrrelevo */
#include "studio/gen/chain.c"        /* katana studio generate */
