O `logstats` (Rust, sem dependências) resume um log de acesso: `cargo run -- samples/access.log` imprime uma linha por rota, `ROTA TOTAL ERROS MEDIA_MS`, da mais acessada para a menos acessada. Tem três problemas:

1. Ele quebra (panic) quando uma linha do log está incompleta ou tem número inválido. Linha ruim deve ser pulada, e no fim sai em stderr `N linhas ignoradas` (só quando N > 0). O código de saída continua 0. Linha em branco não conta como ruim.
2. A mesma rota com query string (`/login?next=/a`) aparece separada; tem que contar junto com `/login`.
3. Com empate no total a ordem muda a cada execução; no empate, ordem alfabética da rota.

E uma opção nova: `--top N` mostra só as N primeiras (`logstats --top 2 ARQUIVO` ou `logstats ARQUIVO --top 2`). N inválido ou faltando: mensagem em stderr e código 2, como já é quando falta o arquivo. Arquivo que não existe: mensagem em stderr e código 1. Sem adicionar crates. Cada linha do log é `METODO ROTA STATUS MS`; erro é status 500 ou maior; a média é arredondada para baixo.
