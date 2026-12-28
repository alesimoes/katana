/* ---------- modulo netdefense: defesa de rede e de aplicacoes web (docs/network-defense.md) ---------- */
#include "defense/net/module.c"         /* auditoria da maquina, logs, capturas, regras, revisao de codigo, site proprio, NetDefense */

static const CtTool MOD_NETDEFENSE_TOOLS[] = {
    {"NetDefense", ct_netdefense, 1, CT_NETDEFENSE_DESC, CT_NETDEFENSE_PROPS, CT_NETDEFENSE_REQ, 0, "input", "parts,flows,name"},
};
static const Module MOD_netdefense = {
    .name = "netdefense",
    .desc = "network and web defense: machine audit, log and capture analysis, code review (the NetDefense tool)",
    .needs = "auth",      /* certificados (x509) e o texto de auth/ */
    MOD_LIST(tools, MOD_NETDEFENSE_TOOLS),
    .data = "data/defense/net (built-in rules, code checks, attack catalog)",
};
