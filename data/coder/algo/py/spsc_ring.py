"""Fila circular de um produtor e um consumidor. Em Python serve para estudar o protocolo: a ordem das escritas e garantida
pelo interpretador; em C ou Rust sao necessarios release/acquire. Para uso real em Python, prefira queue.SimpleQueue."""


class Ring:
    def __init__(self, cap):
        assert cap > 0 and cap & (cap - 1) == 0, "potencia de 2"
        self.buf, self.mask, self.head, self.tail = [None] * cap, cap - 1, 0, 0

    def push(self, v):
        """so o produtor; False = cheia"""
        t = self.tail
        if t - self.head > self.mask:
            return False
        self.buf[t & self.mask] = v
        self.tail = t + 1                                  # publica depois de gravar o conteudo
        return True

    def pop(self):
        """so o consumidor; (False, None) = vazia"""
        h = self.head
        if h == self.tail:
            return False, None
        v = self.buf[h & self.mask]; self.buf[h & self.mask] = None
        self.head = h + 1
        return True, v


# --- tests ---
if __name__ == "__main__":
    import threading, time
    r, got, n = Ring(8), [], 20000
    assert r.pop() == (False, None) and all(r.push(i) for i in range(8)) and not r.push(9)
    assert [r.pop()[1] for _ in range(8)] == list(range(8))

    def prod():
        for i in range(n):
            while not r.push(i):
                time.sleep(0)
    t = threading.Thread(target=prod); t.start()
    while len(got) < n:
        ok, v = r.pop()
        if ok:
            got.append(v)
        else:
            time.sleep(0)
    t.join(); assert got == list(range(n))
