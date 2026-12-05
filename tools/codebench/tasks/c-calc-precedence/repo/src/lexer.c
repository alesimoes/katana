#include <ctype.h>
#include <stdlib.h>
#include "lexer.h"

void lexer_init(Lexer *lx, const char *src) {
    lx->src = src;
    lx->pos = 0;
    lexer_next(lx);
}

static void single(Lexer *lx, TokKind k) {
    lx->cur.kind = k;
    lx->cur.pos = lx->pos;
    lx->pos++;
}

void lexer_next(Lexer *lx) {
    const char *s = lx->src;
    while (s[lx->pos] == ' ' || s[lx->pos] == '\t') lx->pos++;
    char c = s[lx->pos];
    lx->cur.value = 0;
    if (c == '\0') { lx->cur.kind = T_END; lx->cur.pos = lx->pos; return; }
    if (isdigit((unsigned char)c) || c == '.') {
        char *end;
        lx->cur.kind = T_NUM;
        lx->cur.pos = lx->pos;
        lx->cur.value = strtod(s + lx->pos, &end);
        lx->pos = (int)(end - s);
        return;
    }
    switch (c) {
    case '+': single(lx, T_PLUS); return;
    case '-': single(lx, T_MINUS); return;
    case '*': single(lx, T_STAR); return;
    case '/': single(lx, T_SLASH); return;
    case '^': single(lx, T_CARET); return;
    case '(': single(lx, T_LPAREN); return;
    case ')': single(lx, T_RPAREN); return;
    default: single(lx, T_ERR); return;
    }
}

const char *tok_name(TokKind k) {
    static const char *names[] = { "number", "'+'", "'-'", "'*'", "'/'", "'^'", "'('", "')'", "end of input", "invalid character" };
    return names[k];
}
