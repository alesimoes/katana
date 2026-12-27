"""Troca de paginas CLOCK (segunda chance): aproxima LRU com 1 bit por quadro."""


class Clock:
    def __init__(self, n):
        self.page, self.ref, self.pin, self.dirty = [None] * n, [0] * n, [0] * n, [False] * n
        self.where, self.hand = {}, 0                      # where: pagina -> quadro

    def get(self, page):
        """(quadro, faltou, pagina suja que saiu ou None); IndexError se todos estao fixados"""
        f = self.where.get(page)
        if f is not None:
            self.ref[f] = 1
            return f, False, None
        for _ in range(2 * len(self.page) + 1):
            f = self.hand; self.hand = (f + 1) % len(self.page)
            if self.pin[f]:
                continue
            if self.ref[f]:
                self.ref[f] = 0                            # segunda chance
                continue
            old = self.page[f]; out = old if self.dirty[f] else None
            self.where.pop(old, None)
            self.page[f], self.ref[f], self.dirty[f], self.where[page] = page, 1, False, f
            return f, True, out
        raise IndexError("todos os quadros estao fixados")


# --- tests ---
if __name__ == "__main__":
    c = Clock(3)
    for p in "123": assert c.get(p)[1]
    assert not c.get("2")[1] and c.get("4")[:2] == (0, True) and "1" not in c.where
    c.get("2"); c.get("5"); assert "2" in c.where and "3" not in c.where
    c.dirty[c.where["4"]] = True; c.pin = [1, 1, 1]
    try: c.get("6"); raise SystemExit("devia falhar")
    except IndexError: pass
    c.pin[c.where["4"]] = 0; assert c.get("6")[2] == "4"
