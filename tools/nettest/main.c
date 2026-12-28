/* Teste isolado de src/defense/net/, sem o resto do katana: nettest <op> <argumentos...>. Compilado por tools/tooltest/netdefense.sh */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <stdint.h>
#include <unistd.h>
static void die(const char *m) { fprintf(stderr, "die: %s\n", m); exit(2); }
#include "tools/regex.c"
#include "json.inc"
#include "compute/cybase.c"
#include "compute/hash.c"
#include "compute/kdf.c"
#include "compute/cymp.c"
#include "auth/prim.c"
#include "auth/text.c"
#include "auth/jwt.c"
#include "auth/x509.c"
static void au_fold(char *o, size_t cap, const char *s) { size_t n = 0; o[n++] = ' '; for (; *s && n + 2 < cap; s++) { const int c = isalnum((unsigned char)*s) ? tolower((unsigned char)*s) : ' '; if (c != ' ' || o[n - 1] != ' ') o[n++] = (char)c; } if (o[n - 1] != ' ') o[n++] = ' '; o[n] = 0; }
/* sem tool.c (precisa do agente): os mesmos arquivos de defense/net/module.c, menos ele */
#include "defense/net/base.c"
#include "defense/net/rules.c"
#include "defense/net/log.c"
#include "defense/net/pcap.c"
#include "defense/net/host.c"
#include "defense/net/site.c"
#include "defense/net/code.c"
#include "defense/net/model.c"
static int nd_ask(const char *w, const char *d) { fprintf(stderr, "ASK %s: %s\n", w, d); return getenv("ND_YES") != NULL; }
int main(int c, char **v) {
    AuB o = {0}; const char *a = c > 2 && v[2][0] ? v[2] : NULL, *b = c > 3 && v[3][0] ? v[3] : NULL, *d = c > 4 && v[4][0] ? v[4] : NULL; if (c < 2) return 2;
    if (!strcmp(v[1], "log")) nd_op_log(a, b, d != NULL, &o); else if (!strcmp(v[1], "pcap")) nd_op_pcap(a, b, d != NULL, &o); else if (!strcmp(v[1], "host")) nd_op_host(a, b, d, &o);
    else if (!strcmp(v[1], "code")) nd_op_code(a, b, &o); else if (!strcmp(v[1], "site")) nd_op_site(a, b != NULL, &o); else if (!strcmp(v[1], "model")) nd_op_model(a, a ? a + strlen(a) : NULL, &o); else if (!strcmp(v[1], "attack")) nd_op_attack(a, &o);
    else if (!strcmp(v[1], "rules")) { NdRules R; if (nd_rules_open(&R, a, 1, &o)) au_fmt(&o, "%d rules ok\n", R.n); nd_rules_free(&R); }
    else return 2;
    fwrite(o.p, 1, o.n, stdout); const int bad = o.n > 6 && !memcmp(o.p, "error:", 6); au_free(&o); return bad;
}
