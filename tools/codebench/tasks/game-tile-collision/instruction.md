Write tiles.js (works with `require` in Node, no dependencies) with `move(map, box, dx, dy)` for a platform game. `map` is `{ size, rows }`: `size` is the side of a tile in pixels and `rows` a list
of strings where `#` is solid and everything else is free; tile (0, 0) is the top left one, y grows down, and everything outside the map is solid. `box` is `{ x, y, w, h }`, in pixels, with x and y
at its top left corner; it can be larger than a tile and never starts inside a solid tile.
Move the box by dx first and then by dy, each axis stopping exactly at the face of the first solid tile in the way, however large the step is: it never goes through a tile. Return a new object
`{ x, y, hitX, hitY }`: hitX is -1 or 1 when the movement in x was cut short on that side, otherwise 0; the same for hitY (1 = it landed on something below). Touching a face without overlapping is not a
collision, so a box that stands on the floor slides along it freely. Positions may be fractional. Do not change the arguments.
