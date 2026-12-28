/* ---------- modulo audit: analisador defensivo de codigo (docs/audit.md) ---------- */
#include "audit/all.c"                 /* analise estatica: usa coder/parse.c e coder/ignore.c do nucleo; prefixos sx_ e Sx */
#include "tools/audit.c"             /* Audit: a ferramenta e `katana audit` */

static const CtTool MOD_AUDIT_TOOLS[] = {
    {"Audit", ct_audit, 1, CT_AUDIT_DESC, CT_AUDIT_PROPS, CT_AUDIT_REQ, CTF_STEP},
};
static const ModCmd MOD_AUDIT_CMDS[] = {
    {"audit", audit_main, "  katana audit [pasta]        falhas de seguranca no codigo\n"},
};
static const Module MOD_audit = {
    .name = "audit",
    .desc = "finds security and reliability defects in source code (read-only)",
    MOD_LIST(tools, MOD_AUDIT_TOOLS),
    MOD_LIST(cmds, MOD_AUDIT_CMDS),
};
