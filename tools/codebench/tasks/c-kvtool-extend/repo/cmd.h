#ifndef CMD_H
#define CMD_H
#include "store.h"

typedef struct {
    const char *name;
    int min_args, max_args;          /* argumentos depois do nome do comando */
    const char *usage;
    int (*run)(Store *s, int argc, char **argv);
} Command;

const Command *cmd_find(const char *name);
void cmd_usage_all(void);
#endif
