escreve snake.js, so as regras do jogo da cobrinha (sem tela, sem relogio, sem Math.random; roda com require no Node):
- `create({ width, height, seed })`: devolve o estado com `snake` (lista de {x, y}, a cabeça primeiro; começa com 3 pedaços na linha do meio, `y = Math.floor(height / 2)`, com a cabeça em
  `x = Math.floor(width / 2)` e o corpo pra esquerda), `dir` ("right"), `food` ({x, y}), `score` 0 e `over` false.
- `step(state, turn)`: anda uma casa e devolve o estado novo, sem mudar o que recebeu. `turn` é "up", "down", "left", "right" ou nada; virar pro lado oposto do que ela esta indo nao vale, ela segue
  reto. y cresce pra baixo.
- comeu: cresce um pedaço (o rabo nao anda nesse passo), `score` + 1 e nasce comida numa casa livre, sorteada pela semente que vai dentro do estado. a comida nunca cai em cima da cobra.
- bateu na parede ou nela mesma: `over` vira true e a cobra fica onde estava. ir pra casa que o rabo esta deixando agora vale. depois de `over`, step devolve o estado sem mudar nada.
- encheu o tabuleiro: `over` true, `won` true, `food` null.
mesma semente e mesmas jogadas dao sempre o mesmo jogo, e sementes diferentes dao comidas diferentes.
