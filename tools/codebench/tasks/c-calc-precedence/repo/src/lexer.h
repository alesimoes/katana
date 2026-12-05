#ifndef LEXER_H
#define LEXER_H

typedef enum { T_NUM, T_PLUS, T_MINUS, T_STAR, T_SLASH, T_CARET, T_LPAREN, T_RPAREN, T_END, T_ERR } TokKind;

typedef struct {
    TokKind kind;
    double value;
    int pos;
} Token;

typedef struct {
    const char *src;
    int pos;
    Token cur;
} Lexer;

void lexer_init(Lexer *lx, const char *src);
void lexer_next(Lexer *lx);
const char *tok_name(TokKind k);

#endif
