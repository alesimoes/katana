/* ---------- defense/module.c: ponto de entrada unico do modulo de defesa contra pragas (docs/malware.md) ----------
 * O nucleo so inclui este arquivo. O que o modulo oferece, para o registro de modulos (docs/modules.md) ligar e desligar:
 *   ferramenta MalwareDefense: ct_malware, CT_MALWARE_DESC, CT_MALWARE_PROPS, CT_MALWARE_REQ
 *   comando katana malware:    malware_main
 *   desligado:                 md_off (KATANA_MALWARE=0)
 * Precisa antes: compute/hash.c (SHA), vision/png.c (inflate) e os auxiliares das ferramentas do agente. */
#ifndef _WIN32
#include "av_all.c"         /* varredura, persistencia, ransomware, quarentena, catalogo */
#endif
#include "av_tool.c"        /* ferramenta e linha de comando */
