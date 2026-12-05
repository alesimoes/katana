# Bug: tabela torta e caracteres quebrados com acentos

Rodando `./tabfmt -w 8 < samples/clientes.tsv`:

```
nome     | cidade   | saldo
Ana      | Recife   | 10
João Pe~ | São Pau~ | 2500
Zoë      | Köln     | 7
```

As colunas não ficam alinhadas nas linhas com acento, e às vezes o terminal mostra `�` no
corte (o corte cai no meio de um caractere). Com texto só ASCII fica certo.
