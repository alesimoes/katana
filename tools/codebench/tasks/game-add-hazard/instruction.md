This folder has a small browser game (index.html; KATANA.md has the rules of the project). Add thorns:
- `state.thorns` is a list of 3 circles `{ x, y, r }` with r 10, placed by the seeded generator of the game when it is created, entirely inside the field and with the center at least 80 pixels from the center of the player.
- Touching a thorn takes 0.2 of light at once, puts "thorn" in `state.events` and makes the player safe from every thorn for 1 second. Light never goes below 0, and the game ends as before when it gets there.
- They are drawn in red, `#ff5a5a`, on every frame, and there is a sound for the event "thorn".
Everything else stays as it is, and the rule gets its tests in tests.js.
