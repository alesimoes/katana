cria neste modulo Go (raiz da pasta, `package ttlcache`, so biblioteca padrao) um cache com validade, seguro pra varias goroutines:

- `func New[K comparable, V any](ttl time.Duration, opts ...Option) *Cache[K, V]`; ttl <= 0 da panic. `func WithClock(now func() time.Time) Option` troca o relogio (pra teste).
- `Set(key K, value V)`: a validade conta a partir de agora, e um Set novo renova. `Get(key K) (V, bool)`: item vencido (agora >= hora do Set + ttl) conta como ausente. `Delete(key K)`. `Len() int`: so os que ainda valem.
- `GetOrLoad(ctx context.Context, key K, load func(context.Context) (V, error)) (V, error)`: devolve o valor guardado ou chama load e guarda. varias chamadas ao mesmo tempo pra mesma chave fazem um load so e todas recebem o resultado; chaves diferentes nao esperam uma pela outra. erro nao fica guardado: vai pra quem estava esperando e a proxima chamada tenta de novo. se o ctx de quem espera acabar, ele volta na hora com ctx.Err(), sem atrapalhar os outros; o load continua mesmo que o ctx da primeira chamada seja cancelado (ele recebe um contexto com os valores mas sem o cancelamento). se load der panic, quem espera recebe um erro, nunca fica preso, e o programa nao cai.
- `Close()`: nenhuma goroutine sobra depois (se vc usar alguma pra limpeza); pode chamar duas vezes.
- item vencido tem que sair da memoria em algum momento sem ninguem ler ele.
passa em `go vet`, `gofmt` e `go test -race`. escreve tambem uns testes.
