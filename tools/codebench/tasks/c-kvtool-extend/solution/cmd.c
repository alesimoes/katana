#include "cmd.h"
#include "util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int need_key(const char *k) {
    if (!key_valid(k)) { fprintf(stderr, "kvtool: chave invalida: %s\n", k); return 0; }
    return 1;
}

static int c_get(Store *s, int argc, char **argv) {
    (void)argc;
    if (!need_key(argv[0])) return KV_USAGE;
    Entry *e = store_find(s, argv[0]);
    if (!e) { fprintf(stderr, "kvtool: nao encontrada: %s\n", argv[0]); return KV_NOTFOUND; }
    printf("%s\n", e->value);
    return KV_OK;
}

static int c_set(Store *s, int argc, char **argv) {
    (void)argc;
    if (!need_key(argv[0])) return KV_USAGE;
    store_set(s, argv[0], argv[1]);
    return KV_OK;
}

static int c_add(Store *s, int argc, char **argv) {
    (void)argc;
    if (!need_key(argv[0])) return KV_USAGE;
    if (store_find(s, argv[0])) { fprintf(stderr, "kvtool: ja existe: %s\n", argv[0]); return KV_EXISTS; }
    store_set(s, argv[0], argv[1]);
    return KV_OK;
}

static int c_del(Store *s, int argc, char **argv) {
    int rc = KV_OK;
    for (int i = 0; i < argc; i++) {
        if (!need_key(argv[i])) return KV_USAGE;
        if (!store_del(s, argv[i])) { fprintf(stderr, "kvtool: nao encontrada: %s\n", argv[i]); rc = KV_NOTFOUND; }
    }
    return rc;
}

static int c_list(Store *s, int argc, char **argv) {
    const char *prefix = argc > 0 ? argv[0] : "";
    const size_t pl = strlen(prefix);
    for (size_t i = 0; i < s->n; i++) {
        if (strncmp(s->e[i].key, prefix, pl)) continue;
        char *v = escape_field(s->e[i].value);
        printf("%s=%s\n", s->e[i].key, v);
        free(v);
    }
    return KV_OK;
}

static int c_count(Store *s, int argc, char **argv) {
    (void)argc; (void)argv;
    printf("%zu\n", s->n);
    return KV_OK;
}

static int c_incr(Store *s, int argc, char **argv) {
    if (!need_key(argv[0])) return KV_USAGE;
    long by = 1;
    if (argc > 1) {
        char *end;
        by = strtol(argv[1], &end, 10);
        if (*end || end == argv[1]) { fprintf(stderr, "kvtool: incremento invalido: %s\n", argv[1]); return KV_USAGE; }
    }
    Entry *e = store_find(s, argv[0]);
    long cur = 0;
    if (e) {
        char *end;
        cur = strtol(e->value, &end, 10);
        if (*end || end == e->value) { fprintf(stderr, "kvtool: valor nao numerico em %s\n", argv[0]); return KV_USAGE; }
    }
    char buf[32];
    snprintf(buf, sizeof buf, "%ld", cur + by);
    store_set(s, argv[0], buf);
    printf("%s\n", buf);
    return KV_OK;
}

static int c_rename(Store *s, int argc, char **argv) {
    (void)argc;
    if (!need_key(argv[0]) || !need_key(argv[1])) return KV_USAGE;
    Entry *e = store_find(s, argv[0]);
    if (!e) { fprintf(stderr, "kvtool: nao encontrada: %s\n", argv[0]); return KV_NOTFOUND; }
    if (!strcmp(argv[0], argv[1])) return KV_OK;
    if (store_find(s, argv[1])) { fprintf(stderr, "kvtool: ja existe: %s\n", argv[1]); return KV_EXISTS; }
    char *v = xstrdup(e->value);
    store_del(s, argv[0]);
    store_set(s, argv[1], v);
    free(v);
    return KV_OK;
}

static void json_str(const char *p) {
    putchar('"');
    for (; *p; p++) {
        const unsigned char c = (unsigned char)*p;
        if (c == '"' || c == '\\') { putchar('\\'); putchar(c); }
        else if (c == '\n') fputs("\\n", stdout);
        else if (c == '\t') fputs("\\t", stdout);
        else if (c == '\r') fputs("\\r", stdout);
        else if (c < 0x20) printf("\\u%04x", c);
        else putchar(c);
    }
    putchar('"');
}

static int c_list_any(Store *s, int argc, char **argv) {
    int json = 0;
    const char *prefix = "";
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--json")) json = 1;
        else prefix = argv[i];
    }
    if (!json) { char *a[1] = { (char *)prefix }; return c_list(s, 1, a); }
    const size_t pl = strlen(prefix);
    int first = 1;
    putchar('{');
    for (size_t i = 0; i < s->n; i++) {
        if (strncmp(s->e[i].key, prefix, pl)) continue;
        if (!first) putchar(',');
        first = 0;
        json_str(s->e[i].key); putchar(':'); json_str(s->e[i].value);
    }
    fputs("}\n", stdout);
    return KV_OK;
}

static const Command CMDS[] = {
    { "get", 1, 1, "get KEY", c_get },
    { "set", 2, 2, "set KEY VALUE", c_set },
    { "add", 2, 2, "add KEY VALUE        (falha com 2 se KEY ja existe)", c_add },
    { "del", 1, 64, "del KEY...", c_del },
    { "list", 0, 2, "list [--json] [PREFIX]", c_list_any },
    { "rename", 2, 2, "rename OLD NEW       (falha com 2 se NEW ja existe)", c_rename },
    { "count", 0, 0, "count", c_count },
    { "incr", 1, 2, "incr KEY [N]", c_incr },
};

const Command *cmd_find(const char *name) {
    for (size_t i = 0; i < sizeof CMDS / sizeof CMDS[0]; i++)
        if (!strcmp(CMDS[i].name, name)) return &CMDS[i];
    return NULL;
}

void cmd_usage_all(void) {
    fprintf(stderr, "uso: kvtool [-f ARQUIVO] COMANDO ...\n");
    for (size_t i = 0; i < sizeof CMDS / sizeof CMDS[0]; i++) fprintf(stderr, "  %s\n", CMDS[i].usage);
}
