no jogo desta pasta (navegador, index.html; as regras do projeto estao no KATANA.md) quero pausa e recorde:
- a tecla P (KeyP) pausa e despausa. pausado, nada anda e a luz nao apaga, a tela continua sendo desenhada e mostra `Paused` no meio; voltando, o jogo continua do ponto em que estava, sem dar um pulo pelo tempo que ficou parado.
  com o jogo acabado P nao faz nada.
- `state.paused` guarda se esta pausado, e quem decide que nada anda é o `Game.step` (pausado ele nao muda nada, e `events` fica vazio). a troca é a funçao `Game.togglePause(state)`, em src/logic.js.
- o recorde da sessao aparece como `Best: N` no canto, e continua depois do recomeço (Enter). so muda quando a partida acaba com mais pontos.
o resto do jogo fica igual. poe os testes da regra em tests.js.
