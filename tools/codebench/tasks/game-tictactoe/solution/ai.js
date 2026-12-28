// Tic-tac-toe: who won, and a move that never loses.
var TicTacToe = (function () {
  var LINES = [[0, 1, 2], [3, 4, 5], [6, 7, 8], [0, 3, 6], [1, 4, 7], [2, 5, 8], [0, 4, 8], [2, 4, 6]];

  function winner(board) {
    for (var i = 0; i < LINES.length; i++) {
      var a = board[LINES[i][0]];
      if (a && a === board[LINES[i][1]] && a === board[LINES[i][2]]) return a;
    }
    return board.indexOf(null) < 0 ? "draw" : null;
  }

  function other(player) { return player === "X" ? "O" : "X"; }

  // Best result for the player who moves now: 1 wins, 0 draws, -1 loses.
  function search(board, player) {
    var over = winner(board);
    if (over) return { score: over === "draw" ? 0 : over === player ? 1 : -1, move: null };
    var best = { score: -2, move: null };
    for (var i = 0; i < 9; i++) {
      if (board[i]) continue;
      board[i] = player;
      var score = -search(board, other(player)).score;
      board[i] = null;
      if (score > best.score) best = { score: score, move: i };
    }
    return best;
  }

  // The empty cell that completes a line of this player, or null.
  function completes(board, player) {
    for (var i = 0; i < 9; i++) {
      if (board[i]) continue;
      board[i] = player;
      var won = winner(board) === player;
      board[i] = null;
      if (won) return i;
    }
    return null;
  }

  function bestMove(board, player) {
    if (winner(board)) return null;
    var cells = board.slice(), move = completes(cells, player);
    if (move === null) move = completes(cells, other(player));
    return move === null ? search(cells, player).move : move;
  }

  return { winner: winner, bestMove: bestMove };
})();
if (typeof module !== "undefined") module.exports = TicTacToe;
