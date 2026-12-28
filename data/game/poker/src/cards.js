// Baralho e sorteio com semente. Sem DOM nem relogio: a mesma semente da a mesma partida.
// Carta = 0..51: valor * 4 + naipe; valor 0 = 2 .. 12 = A; naipe 0 = c, 1 = d, 2 = h, 3 = s.
var Poker = typeof Poker === "undefined" ? {} : Poker;

Poker.RANKS = "23456789TJQKA";
Poker.SUITS = "cdhs";
Poker.SUIT_SIGNS = ["♣", "♦", "♥", "♠"];

Poker.card = function (text) { return Poker.RANKS.indexOf(text[0]) * 4 + Poker.SUITS.indexOf(text[1]); };
Poker.cards = function (text) { return text.trim().split(/\s+/).map(Poker.card); };
Poker.cardText = function (c) { return Poker.RANKS[c >> 2] + Poker.SUITS[c & 3]; };
Poker.cardPretty = function (c) { return (c >> 2 === 8 ? "10" : Poker.RANKS[c >> 2]) + Poker.SUIT_SIGNS[c & 3]; };

// Numero de 0 a 1; o estado do sorteio mora em quem o usa (campo seed).
Poker.random = function (o) {
  o.seed = (o.seed + 0x6d2b79f5) | 0;
  var t = Math.imul(o.seed ^ (o.seed >>> 15), 1 | o.seed);
  t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
  return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
};

Poker.shuffle = function (o) {
  var deck = [], i, j, t;
  for (i = 0; i < 52; i++) deck.push(i);
  for (i = 51; i > 0; i--) { j = Math.floor(Poker.random(o) * (i + 1)); t = deck[i]; deck[i] = deck[j]; deck[j] = t; }
  return deck;
};
