/* ---------- modulo codegen: codigo a partir de uma especificacao (docs/codegen.md) ---------- */
#include "tools/codegen.c"               /* CodeGen: codigo a partir de uma especificacao, via coder/codegentool.c */
/* codegen (docs/codegen.md): gerador de codigo a partir da especificacao (code spec); quem chama e a ferramenta CodeGen (codegentool.c). O pragma cobre so
 * este bloco: parte da API so e usada por tools/codegen (otimizador, cache, dumps). A ordem e a de tools/codegen/codegencli.c. */
#define CGX_INC_KATANA 1             /* o escritor do AST incremental passa por ct_edit_symbol (symedit.c) */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "coder/codegen.c"                  /* codegen: nucleo: UIR-H, parser, tipos */
#include "coder/codegenreg.c"               /* codegen: registro de operacoes */
#include "coder/codegencheck.c"             /* codegen: validador */
#include "coder/codegentype.c"              /* codegen: tabela de tipos e unificacao */
#include "coder/codegeninfer.c"             /* codegen: inferencia de tipos */
#include "coder/codegendoc.c"               /* codegen: algebra de documentos e renderizador */
#include "coder/codegenpy.c"                /* codegen: backend Python e tabela de backends */
#include "coder/codegenjs.c"                /* codegen: backends JavaScript e TypeScript */
#include "coder/codegenc.c"                 /* codegen: backend C */
#include "coder/codegengo.c"                /* codegen: backend Go */
#include "coder/codegencfg.c"               /* codegen: CFG, dominadores, SSA */
#include "coder/codegenflow.c"              /* codegen: analises de fluxo de dados e relatorio */
#include "coder/codegenopt.c"               /* codegen: otimizador */
#include "coder/codegendep.c"               /* codegen: grafo de dependencia e cache de codigo */
#include "coder/codegeninc.c"               /* codegen: AST incremental */
#include "coder/codegenrun.c"               /* codegen: executor isolado (Landlock, seccomp, limites) */
#include "coder/codegentool.c"              /* codegen: a ferramenta CodeGen */
#pragma GCC diagnostic pop

static const CtTool MOD_CODEGEN_TOOLS[] = {
    {"CodeGen", ct_codegen, 0, CT_CODEGEN_DESC, CT_CODEGEN_PROPS, CT_CODEGEN_REQ, CTF_WRITE, "spec!"},
};
static const Module MOD_codegen = {
    .name = "codegen",
    .desc = "code from a short spec, checked and tested before it is written (Python, JavaScript, TypeScript, C, Go)",
    MOD_LIST(tools, MOD_CODEGEN_TOOLS),
};
