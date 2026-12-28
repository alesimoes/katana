/* ---------- perf/all.c: medir e entender o desempenho de um programa (ferramenta Perf, docs/perf.md), na ordem em que as partes dependem ----------
 * Regra da casa: medida (profile, compare) e estimativa (estimate, custos citados em check) nunca se misturam no texto; toda estimativa
 * sai com a palavra ESTIMATE e com a fonte da tabela. Nao ha desmontador aqui: o assembly e o texto que o compilador gera (-S) e, para
 * binario pronto, a saida do objdump (pf_asm_cmd em asm.c e o unico ponto que o chama; a parte de src/forensic pode tomar o lugar dele).
 * Fora daqui: PF_SH (executa um comando e devolve a saida), PF_KID (filho novo, para morrer junto com o katana), PF_HOST (nome do
 * processador desta maquina nas tabelas). Incluido por src/modules/perf.c, com src/tools/perf.c, e pelo teste tools/perftest/main.c. */
#ifndef _WIN32
#include "base.c"       /* saida com limite, pedido, processadores conhecidos */
#include "cost.c"       /* tabelas de latencia, vazao e portas (x86tab.inc, armtab.inc) */
#include "asm.c"        /* assembly do compilador ou do objdump: funcoes, linhas, lacos, operandos */
#include "est.c"        /* estimativa por laco: frente, portas, divisor, dependencias */
#include "src.c"        /* leitura do fonte C e C++: comentarios fora, lacos, indices */
#include "vec.c"        /* relatorio de vetorizacao do compilador, com o motivo e o que fazer */
#include "smell.c"      /* padroes ruins no fonte e no codigo gerado, com sugestao por processador */
#include "prof.c"       /* perfil: perf do sistema ou amostrador proprio; amostras por funcao e por linha */
#include "cmp.c"        /* antes e depois com medidas alternadas */
#include "run.c"        /* escolha da acao */
#endif
