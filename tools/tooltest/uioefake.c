/* Servidor MCP falso (stdio) para tools/tooltest/uioe_ext.sh: um "banco de vendas" somente leitura que responde de um arquivo de texto.
 * Uso: uioefake DADOS [LOG]   DADOS: linhas cliente|AAAA-MM|total|moeda|atualizado_em. Cada chamada recebida vai para LOG (uma linha por chamada).
 * Ferramentas: run_named (revenue_by_customer, orders_by_period, customers), describe (linhas do esquema), write_row (NAO e somente leitura). Sem rede. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static char line[1 << 16];
static int field(const char *js, const char *key, char *dst, size_t cap) {
    char k[100]; snprintf(k, sizeof k, "\"%s\":", key); const char *p = strstr(js, k); if (!p) { dst[0] = 0; return 0; }
    p += strlen(k); while (*p == ' ') p++;
    size_t n = 0;
    if (*p == '"') { p++; while (*p && *p != '"' && n + 1 < cap) { if (*p == '\\' && p[1]) p++; dst[n++] = *p++; } } else while (*p && *p != ',' && *p != '}' && n + 1 < cap) dst[n++] = *p++;
    dst[n] = 0; return 1;
}
static void reply(const char *id, const char *res) { printf("{\"jsonrpc\":\"2.0\",\"id\":%s,\"result\":%s}\n", id, res); fflush(stdout); }
static void text(const char *id, const char *t) {
    static char e[9000], b[9200]; size_t n = 0; for (; *t && n + 3 < sizeof e; t++) { if (*t == '"' || *t == '\\') e[n++] = '\\'; if (*t == '\n') { e[n++] = '\\'; e[n++] = 'n'; } else e[n++] = *t; } e[n] = 0;
    snprintf(b, sizeof b, "{\"content\":[{\"type\":\"text\",\"text\":\"%s\"}]}", e); reply(id, b);
}
int main(int argc, char **argv) {
    const char *data = argc > 1 ? argv[1] : "", *log = argc > 2 ? argv[2] : NULL;
    while (fgets(line, sizeof line, stdin)) {
        char id[40], m[100], out[8000] = ""; size_t o = 0; if (!field(line, "method", m, sizeof m) || !field(line, "id", id, sizeof id)) continue;
        if (!strcmp(m, "initialize")) { reply(id, "{\"protocolVersion\":\"2025-11-25\",\"capabilities\":{\"tools\":{}},\"serverInfo\":{\"name\":\"sales\",\"version\":\"1\"}}"); continue; }
        if (!strcmp(m, "tools/list")) { reply(id, "{\"tools\":[{\"name\":\"run_named\",\"description\":\"run a named query\",\"inputSchema\":{\"type\":\"object\"},\"annotations\":{\"readOnlyHint\":true}},"
            "{\"name\":\"describe\",\"description\":\"schema lines\",\"inputSchema\":{\"type\":\"object\"},\"annotations\":{\"readOnlyHint\":true}},{\"name\":\"write_row\",\"description\":\"insert a row\",\"inputSchema\":{\"type\":\"object\"}}]}"); continue; }
        if (strcmp(m, "tools/call")) { reply(id, "{}"); continue; }
        if (log) { FILE *f = fopen(log, "ab"); if (f) { fputs(line, f); fclose(f); } }
        const char *a = strstr(line, "\"arguments\""); if (!a) a = "";
        char q[100], c[100], from[20], to[20]; field(a, "name", q, sizeof q); field(a, "customer", c, sizeof c); field(a, "from", from, sizeof from); field(a, "to", to, sizeof to); from[7] = to[7] = 0;
        if (strstr(line, "\"name\":\"describe\"")) { text(id, "table orders(customer, month, total, currency, updated_at)\ntable customers(name, city)"); continue; }
        if (!strcmp(q, "slow")) { sleep(5); text(id, "[]"); continue; }
        FILE *f = fopen(data, "rb"); char l[400]; double sum = 0; int nrow = 0; char cur[10] = "", upd[40] = "";
        if (!strcmp(q, "customers")) o += (size_t)snprintf(out + o, sizeof out - o, "[");
        while (f && fgets(l, sizeof l, f)) {
            char *p[5]; int n = 0; l[strcspn(l, "\n")] = 0; for (char *t = strtok(l, "|"); t && n < 5; t = strtok(NULL, "|")) p[n++] = t;
            if (n < 5) continue;
            if (!strcmp(q, "customers")) { char pr[120]; snprintf(pr, sizeof pr, "\"%s\"", p[0]); if (!strstr(out, pr)) o += (size_t)snprintf(out + o, sizeof out - o, "%s%s", o > 1 ? "," : "", pr); continue; }
            if (strcmp(p[1], from) < 0 || strcmp(p[1], to) > 0 || (!strcmp(q, "revenue_by_customer") && strcmp(p[0], c))) continue;
            sum += atof(p[2]); nrow++; snprintf(cur, sizeof cur, "%s", p[3]); if (strcmp(p[4], upd) > 0) snprintf(upd, sizeof upd, "%s", p[4]); }
        if (f) fclose(f);
        if (!strcmp(q, "customers")) snprintf(out + o, sizeof out - o, "]");
        else if (!nrow) snprintf(out, sizeof out, "[]");
        else if (!strcmp(q, "revenue_by_customer")) snprintf(out, sizeof out, "[{\"customer\":\"%s\",\"total\":%.2f,\"currency\":\"%s\",\"api_token\":\"tok-000111222333\",\"updated_at\":\"%s\"}]", c, sum, cur, upd);
        else snprintf(out, sizeof out, "{\"rows\":[{\"orders\":%d,\"total\":%.2f}]}", nrow, sum);
        text(id, out);
    }
    return 0;
}
