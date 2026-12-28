/* ---------- modulo forensic: analise de arquivos bit a bit (docs/forensic.md) ---------- */
#include "forensic/all.c"                /* leitores, desmontadores e a analise: modulo isolado, prefixos bx_ */
#include "tools/dissect.c"             /* Dissect: a analise de arquivos como ferramenta */

static const CtTool MOD_FORENSIC_TOOLS[] = {
    {"Dissect", ct_dissect, 1, CT_DISSECT_DESC, CT_DISSECT_PROPS, CT_DISSECT_REQ, CTF_STEP},
};
static const Module MOD_forensic = {
    .name = "forensic",
    .desc = "analyses any file bit by bit: formats, fields, disassembly (read-only)",
    MOD_LIST(tools, MOD_FORENSIC_TOOLS),
};
