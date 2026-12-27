/* ---------- defense/net_all.c: defesa de rede, na ordem em que as partes dependem (docs/network-defense.md) ---------- */
#ifndef _WIN32
#include "net_base.c"          /* achados, enderecos, tabelas, arquivos, execucao sem shell */
#include "net_rules.c"         /* regras de intrusao proprias */
#include "net_log.c"           /* logs de login, web e firewall */
#include "net_pcap.c"          /* capturas pcap e pcapng */
#include "net_host.c"          /* auditoria desta maquina */
#include "net_site.c"          /* certificado, TLS e cabecalhos de site do proprio usuario */
#include "net_code.c"          /* revisao de codigo contra falhas web */
#include "net_model.c"         /* modelagem de ameacas e catalogo de ataques */
#endif
