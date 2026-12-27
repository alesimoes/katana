faz um programa de console em C#, um projeto chamado Ledger.csproj na raiz desta pasta (use a versao do .NET que estiver instalada), sem pacotes do NuGet. o programa le comandos da entrada padrao, um por linha:
deposit NOME VALOR
withdraw NOME VALOR
transfer DE PARA VALOR
balance NOME

VALOR é um decimal positivo com no maximo duas casas (10, 10.5, 0.01) e pode ter ate 15 digitos antes do ponto; as contas tem que ser exatas, sem ponto flutuante. deposit cria a conta se ela nao existe, transfer cria a conta PARA. balance escreve `NOME 12.30` (sempre duas casas) no stdout. linha em branco é ignorada, e os campos podem estar separados por mais de um espaço.
erro nao para o programa: escreve no stderr `line N: MOTIVO` (N conta todas as linhas, a partir de 1), nao muda nada e segue. os motivos, conferidos nesta ordem: `unknown command` (comando que nao existe ou numero errado de campos), `bad amount`, `unknown account` (withdraw, balance ou o DE do transfer), `insufficient funds`.
no fim escreve no stdout uma linha `= NOME VALOR` pra cada conta, em ordem crescente do nome comparado como texto (byte a byte, "10" vem antes de "9"). sai com 1 se teve algum erro, senao 0. os nomes podem ter acento (utf-8).
