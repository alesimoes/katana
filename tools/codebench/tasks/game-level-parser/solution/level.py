"""Reads the text levels of the game."""
MAP = set("#.@EkDs")


class LevelError(ValueError):
    pass


def _header(n, line, found):
    key, colon, value = line.partition(":")
    key, value = key.strip(), value.strip()
    if not colon or not value:
        raise LevelError("line %d: expected `key: value`" % n)
    if key not in ("title", "light"):
        raise LevelError("line %d: unknown key %r" % (n, key))
    if key in found:
        raise LevelError("line %d: repeated key %r" % (n, key))
    if key == "light":
        try:
            value = float(value)
        except ValueError:
            value = -1.0
        if not 0 <= value <= 1:
            raise LevelError("line %d: light must be a number from 0 to 1" % n)
    found[key] = value


def _reaches(rows, start, goal):
    todo, seen = [start], {start}
    while todo:
        x, y = todo.pop()
        if (x, y) == goal:
            return True
        for p in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
            if p not in seen and 0 <= p[1] < len(rows) and 0 <= p[0] < len(rows[0]) and rows[p[1]][p[0]] != "#":
                seen.add(p)
                todo.append(p)
    return False


def parse(text):
    lines = [l.rstrip() for l in text.splitlines()]
    while lines and not lines[-1]:
        lines.pop()
    found, start = {}, len(lines)
    for i, line in enumerate(lines):
        if line and set(line) <= MAP:
            start = i
            break
        if line and not line.startswith("# "):
            _header(i + 1, line, found)
    if "title" not in found:
        raise LevelError("level: no title")
    if start == len(lines):
        raise LevelError("level: no map")
    spots = {c: [] for c in "@EkDs"}
    for y, line in enumerate(lines[start:]):
        n = start + y + 1
        if not line:
            raise LevelError("line %d: empty line inside the map" % n)
        for x, c in enumerate(line):
            if c not in MAP:
                raise LevelError("line %d: unknown map character %r" % (n, c))
            if c in spots:
                spots[c].append((x, y))
        if len(spots["@"]) > 1 or len(spots["E"]) > 1:
            raise LevelError("line %d: a second %s" % (n, "player" if len(spots["@"]) > 1 else "exit"))
    if not spots["@"] or not spots["E"]:
        raise LevelError("level: no %s" % ("exit" if spots["@"] else "player"))
    if len(spots["D"]) > len(spots["k"]):
        raise LevelError("level: more doors than keys")
    width = max(map(len, lines[start:]))
    rows = [l.ljust(width, "#").translate(str.maketrans("@ks", "...")) for l in lines[start:]]
    if not _reaches(rows, spots["@"][0], spots["E"][0]):
        raise LevelError("level: the exit cannot be reached")
    return dict(title=found["title"], light=found.get("light", 1.0), width=width, height=len(rows), rows=rows, player=spots["@"][0], exit=spots["E"][0],
                keys=spots["k"], sparks=spots["s"])
