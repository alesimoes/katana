/* ---------- audit/all.c: analisador defensivo de codigo (ferramenta Audit, docs/audit.md), na ordem em que as partes dependem ----------
 * Usa de fora o analisador do indice (coder/parse.c: coder_parse, coder_lang_of) e coder/ignore.c (ign_secret_name), que sao do nucleo.
 * Incluido por src/modules/audit.c e pelo teste isolado tools/audittest/main.c. Nada do codigo analisado e executado. */
#include "core.c"       /* texto, arena, nomes unicos, regras, dados e achados */
#include "lex.c"        /* tokens iguais em todas as linguagens */
#include "rules.c"      /* origens, destinos e limpezas */
#include "flow.c"       /* fluxo de dados */
#include "mem.c"        /* memoria em C e C++ */
#include "conc.c"       /* concorrencia */
#include "secrets.c"    /* segredos no codigo e no indice do git */
#include "config.c"     /* bibliotecas mal usadas, configuracao, shell e pipelines */
#include "deps.c"       /* dependencias com falha conhecida */
#include "driver.c"     /* arquivos, funcoes, passadas e relatorio */
#undef TT
#undef REP
#undef L_C
#undef L_JS
#undef L_PY
#undef L_PHP
#undef L_JAVA
#undef L_GO
#undef L_CS
#undef O1
#undef O2
#undef O3
#undef sx_inl
