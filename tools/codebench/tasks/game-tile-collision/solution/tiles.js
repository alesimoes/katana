// Moves a box in a map of tiles, one axis at a time, stopping at the first solid face.
function solid(map, tx, ty) {
  return ty < 0 || ty >= map.rows.length || tx < 0 || tx >= map.rows[ty].length || map.rows[ty][tx] === "#";
}

// Goes along one axis: from, length and step on it; low and span on the other one.
function slide(map, from, length, step, low, span, blocked) {
  if (!step) return [from, 0];
  const size = map.size, first = Math.floor(low / size), last = Math.ceil((low + span) / size) - 1;
  const line = (t) => { for (let k = first; k <= last; k++) if (blocked(t, k)) return true; return false; };
  if (step > 0) {
    const edge = from + length, end = edge + step;
    for (let t = Math.ceil(edge / size); t * size < end; t++) if (line(t)) return [t * size - length, 1];
  } else {
    const end = from + step;
    for (let t = Math.floor(from / size) - 1; (t + 1) * size > end; t--) if (line(t)) return [(t + 1) * size, -1];
    const own = Math.floor(from / size);            // the tile the edge is in was free at the start
    if (own * size > end && line(own - 1)) return [own * size, -1];
  }
  return [from + step, 0];
}

function move(map, box, dx, dy) {
  const [x, hitX] = slide(map, box.x, box.w, dx, box.y, box.h, (t, k) => solid(map, t, k));
  const [y, hitY] = slide(map, box.y, box.h, dy, x, box.w, (t, k) => solid(map, k, t));
  return { x, y, hitX, hitY };
}

module.exports = { move };
