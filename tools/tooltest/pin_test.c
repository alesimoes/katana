/* A rota fixada (src/uioe/pin.c) e uma regra pequena: aqui a de verdade roda sobre tipos minimos.
 * Chamado por trust.sh. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
enum { UCF_LEAVES_MACHINE = 2, UCF_UNTRUSTED = 16 };
typedef struct { char conn[24]; uint8_t status; } UioeStep;
typedef struct { UioeStep step[24]; int nstep; } UioeRoute;
typedef struct { char pin[24][24]; int npin; uint8_t pinned, outside; } UioeRecall;
typedef struct { char arg[420]; int depth; } UioeCall;
typedef struct { int nnode; char sent[200]; } UioeResult;
typedef struct { const char *id; uint32_t flags; } UioeConnector;
typedef struct { struct { char text[2000]; } ask; } UioeRequest;
typedef struct { UioeRequest *cur; UioeConnector reg[8]; int nreg; } UioeSession;
typedef struct { UioeSession *s; } UioeCtx;
static int uioe_find_conn(UioeSession *s, const char *id) { for (int i = 0; i < s->nreg; i++) if (!strcmp(s->reg[i].id, id)) return i; return -1; }
static int tainted;
static void grd_uioe(const char *id, const char *sent) { (void)id; (void)sent; tainted = 1; }
#include "uioe/pin.c"
static void t(const char *n, int c) { printf("%s rota: %s\n", c ? "ok  " : "FAIL", n); }
int main(void) {
    static UioeRequest rq = {{"read https://a.example/p please"}};
    UioeSession s = {&rq, {{"web.search", 18}, {"web.fetch", 18}, {"docs.search", 0}, {"memory.recall", 0}}, 4}; UioeCtx cx = {&s};
    UioeRoute rt = {{{"web.fetch", 0}, {"web.search", 2}, {"memory.recall", 0}}, 3}; UioeRecall rc = {0}; char w[220];
    UioeCall typed = {"https://a.example/p", 1}, other = {"https://evil.example/p", 1}, q = {"x", 0}; UioeResult r = {1, "x"};
    uioe_pin(&rc, &rt);
    t("endereco do pedido e lido", uioe_pin_ok(&cx, &rc, "web.fetch", &typed, w, sizeof w));
    t("endereco que nao esta no pedido e recusado", !uioe_pin_ok(&cx, &rc, "web.fetch", &other, w, sizeof w));
    t("passo fora da politica nao roda", !uioe_pin_ok(&cx, &rc, "web.search", &q, w, sizeof w));
    t("conector local antes de ler de fora", uioe_pin_ok(&cx, &rc, "docs.search", &q, w, sizeof w));
    uioe_pin_read(&cx, &rc, "web.fetch", &r);
    t("a leitura marca a sessao", rc.outside && tainted);
    t("depois de ler, fonte nova e recusada", !uioe_pin_ok(&cx, &rc, "docs.search", &q, w, sizeof w));
    t("depois de ler, a fonte da rota continua", uioe_pin_ok(&cx, &rc, "memory.recall", &q, w, sizeof w));
    snprintf(rt.step[1].conn, 24, "docs.search"); rt.step[1].status = 0;
    t("mudar a rota depois nao abre a fonte", !uioe_pin_ok(&cx, &rc, "docs.search", &q, w, sizeof w));
    return 0;
}
