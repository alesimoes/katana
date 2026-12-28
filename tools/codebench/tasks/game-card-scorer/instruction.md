preciso de um poker.py (so biblioteca padrao) que diz quem ganhou uma mao de poker de 5 cartas. carta é valor + naipe: valores 2 a 9, T, J, Q, K, A; naipes c d h s. uma mao é um texto com 5 cartas separadas por espaço.
- `category(hand)`: um destes nomes: "high card", "pair", "two pair", "three of a kind", "straight", "flush", "full house", "four of a kind", "straight flush".
- `winners(hands)`: lista com as posiçoes (a partir de 0, em ordem) das maos que ganham; mais de uma se empatar. naipe nunca desempata; o resto segue a regra normal de desempate carta a carta. o as vale 1 so na
  sequencia A 2 3 4 5, e nela a carta alta é o 5.
- mao errada (numero de cartas, carta que nao existe, carta repetida na mesma mao) da ValueError. a mesma carta em maos diferentes pode (é jogo com varios baralhos). lista vazia tambem da ValueError.
