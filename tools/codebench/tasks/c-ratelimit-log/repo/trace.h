#ifndef TRACE_H
#define TRACE_H
#include <stdint.h>
#include <stdio.h>

typedef struct { uint32_t tick; char client[32]; } TraceRec;

int trace_next(FILE *f, TraceRec *r);    /* 1 = leu, 0 = fim, -1 = linha invalida */
int trace_line(void);                    /* numero da ultima linha lida */
#endif
