O `iniget` desta pasta (C, `make` gera `./iniget`; uso: `./iniget ARQUIVO SECAO CHAVE`) lê arquivos INI, mas não entende o formato que a gente usa de verdade (veja `examples/app.ini`). Precisa:

1. Valores entre aspas duplas: `banner = "Bem-vindo; digite \"help\""` devolve `Bem-vindo; digite "help"`. Dentro das aspas valem os escapes `\"`, `\\`, `\n` (quebra de linha) e `\t`; `;` e `#` dentro das aspas são texto. Espaços dentro das aspas são mantidos.
2. Comentário no fim da linha: em valor sem aspas, `;` ou `#` precedido de espaço começa um comentário (`port = 8080      # porta padrao` devolve `8080`). Depois da aspa de fechamento só pode vir espaço ou comentário.
3. Linha malformada é erro, não é mais ignorada: linha que não é seção, comentário nem `chave = valor`; seção sem `]`; aspas sem fechamento; texto depois da aspa de fechamento; escape desconhecido. Nesse caso escreva em stderr uma mensagem no formato `ARQUIVO:LINHA: motivo` e saia com código 2.

O resto continua igual (código 1 sem saída para chave ausente, a última definição vence, seção e chave sem diferenciar maiúsculas). Compile com make e teste.
