/* ---------- defense/av_all.c: defesa contra pragas (ferramenta MalwareDefense, docs/malware.md), na ordem em que as partes dependem ----------
 * Incluido por src/katana.c (depois de compute/hash.c e vision/png.c, de onde vem SHA e inflate) e por tools/malwaretest/main.c. */
#include "av_base.c"        /* saida, leitura segura, entropia, percurso de pastas, achados */
#include "av_rules.c"       /* linguagem de regras, casamento, regras embutidas, resumos conhecidos */
#include "av_bin.c"         /* ELF, PE, Mach-O */
#include "av_doc.c"         /* scripts, macros, PDF, zip, tar, gzip; tipo do arquivo */
#include "av_scan.c"        /* varredura */
#include "av_quar.c"        /* quarentena */
#include "av_persist.c"     /* o que inicia sozinho */
#include "av_ransom.c"      /* iscas, retrato, conferencia e vigia */
#include "av_ref.c"         /* catalogo e orientacao */
#include "av_test.c"        /* autoteste, so com arquivos inofensivos feitos na hora */
#include "av_run.c"         /* operacoes e linha de comando */
