/* ---------- defense/net/module.c: modulo NetDefense (docs/network-defense.md), unico ponto de entrada da pasta ----------
 * Quem inclui este arquivo e src/modules/netdefense.c, que declara a ferramenta para o registro (docs/modules.md); os dados em data/defense/net. */
#ifndef _WIN32
#include "base.c"              /* achados, enderecos, tabelas, arquivos, execucao sem shell */
#include "rules.c"             /* regras de intrusao proprias */
#include "log.c"               /* logs de login, web e firewall */
#include "pcap.c"              /* capturas pcap e pcapng */
#include "host.c"              /* auditoria desta maquina */
#include "site.c"              /* certificado, TLS e cabecalhos de site do proprio usuario */
#include "code.c"              /* revisao de codigo contra falhas web */
#include "model.c"             /* modelagem de ameacas e catalogo de ataques */
#endif
#include "tool.c"              /* NetDefense: interruptor, declaracao e despacho */
