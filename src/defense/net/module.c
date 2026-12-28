/* ---------- defense/net/module.c: modulo NetDefense (docs/network-defense.md), unico ponto de entrada da pasta ----------
 * O katana.c inclui so este arquivo. A ferramenta, as operacoes e o interruptor (KATANA_NETDEF=0) moram aqui dentro; os dados em data/defense/net.
 * Enquanto nao ha registro de modulos, o nucleo ainda cita a ferramenta por nome (lista em docs/network-defense.md). */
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
