#ifndef TABLE_H
#define TABLE_H

#include <stdio.h>
#include "tsv.h"

/* imprime a tabela alinhada: colunas separadas por " | ", cada coluna com a largura da maior celula,
 * limitada a maxw; celula maior que maxw vira os primeiros maxw-1 caracteres + "~" */
void table_print(FILE *out, const Table *t, int maxw);

#endif
