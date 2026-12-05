A calculadora em C desta pasta (`make` gera `./calc`) está errando contas. Usuários reclamaram de três coisas:

- `./calc "-2^2"` mostra 4, mas o certo (como em matemática e em Python) é -4: a potência vale antes do menos unário.
- `./calc "2^3^2"` mostra 64, mas a potência é associativa à direita: 2^(3^2) = 512.
- `./calc "1/0"` imprime `inf` e sai com 0; divisão por zero tem de ser um erro: mensagem `error: ...` em stderr (contendo "division by zero") e código de saída 1.

Corrija no código, sem quebrar o resto (precedência de + - * /, parênteses, `2^-1` = 0.5, erros de sintaxe). Compile com make e confira.
