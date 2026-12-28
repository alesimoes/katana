Write ai.js for a tic-tac-toe game in the browser, a classic script that also works with `require` in Node (no dependencies). The board is an array of 9 cells in
reading order, each "X", "O" or null; X always plays first.
- `winner(board)`: "X", "O", "draw" when the board is full without a line, or null while the game goes on.
- `bestMove(board, player)`: the index of the move of a player that never loses from a position that is not already lost. When it can win in this move it must win now, and when the
  other side threatens to win and there is no win of its own it must block. null when the game is over. It never changes the board, and answers the empty board in under a second.
In the browser both functions must be reachable as `TicTacToe.winner` and `TicTacToe.bestMove`; in Node, `require("./ai.js")` gives the same object.
