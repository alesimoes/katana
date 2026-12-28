// Rules of the snake game: a state goes in, a new state comes out.
const MOVES = { up: [0, -1], down: [0, 1], left: [-1, 0], right: [1, 0] };
const OPPOSITE = { up: "down", down: "up", left: "right", right: "left" };

function random(seed) {
  let t = (seed + 0x6d2b79f5) | 0;
  const next = t;
  t = Math.imul(t ^ (t >>> 15), 1 | t);
  t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
  return [((t ^ (t >>> 14)) >>> 0) / 4294967296, next];
}

function placeFood(state) {
  const taken = new Set(state.snake.map((c) => c.x + "," + c.y));
  const free = [];
  for (let y = 0; y < state.height; y++) for (let x = 0; x < state.width; x++) if (!taken.has(x + "," + y)) free.push({ x, y });
  if (!free.length) return { ...state, food: null, over: true, won: true };
  const [r, seed] = random(state.seed);
  return { ...state, seed, food: free[Math.floor(r * free.length)] };
}

function create({ width, height, seed }) {
  const x = Math.floor(width / 2), y = Math.floor(height / 2);
  const snake = [0, 1, 2].map((i) => ({ x: x - i, y }));
  return placeFood({ width, height, seed: seed | 0, snake, dir: "right", food: null, score: 0, over: false, won: false });
}

function step(state, turn) {
  if (state.over) return state;
  const dir = MOVES[turn] && OPPOSITE[turn] !== state.dir ? turn : state.dir;
  const head = { x: state.snake[0].x + MOVES[dir][0], y: state.snake[0].y + MOVES[dir][1] };
  const eats = state.food !== null && head.x === state.food.x && head.y === state.food.y;
  const body = eats ? state.snake : state.snake.slice(0, -1);
  const outside = head.x < 0 || head.y < 0 || head.x >= state.width || head.y >= state.height;
  if (outside || body.some((c) => c.x === head.x && c.y === head.y)) return { ...state, dir, over: true };
  const next = { ...state, dir, snake: [head, ...body] };
  return eats ? placeFood({ ...next, score: state.score + 1 }) : next;
}

module.exports = { create, step };
