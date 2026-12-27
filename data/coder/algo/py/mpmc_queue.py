"""Fila limitada de varios produtores e consumidores (Vyukov). Python nao tem compare-and-swap: a classe Atomic imita um com
trava, para estudar o protocolo. Para uso real em Python, prefira queue.Queue."""
import threading


class Atomic:
    def __init__(self, v):
        self.v, self._l = v, threading.Lock()

    def cas(self, old, new):
        with self._l:
            if self.v != old:
                return False
            self.v = new
            return True


class Mpmc:
    def __init__(self, cap):
        self.cap, self.seq, self.val = cap, list(range(cap)), [None] * cap
        self.tail, self.head = Atomic(0), Atomic(0)

    def push(self, v):
        while True:
            p = self.tail.v
            d = self.seq[p % self.cap] - p
            if d < 0:
                return False                               # cheia
            if d == 0 and self.tail.cas(p, p + 1):
                self.val[p % self.cap] = v
                self.seq[p % self.cap] = p + 1             # libera para o consumidor
                return True

    def pop(self):
        while True:
            p = self.head.v
            d = self.seq[p % self.cap] - (p + 1)
            if d < 0:
                return False, None                         # vazia
            if d == 0 and self.head.cas(p, p + 1):
                v = self.val[p % self.cap]
                self.seq[p % self.cap] = p + self.cap      # libera para a proxima volta
                return True, v


# --- tests ---
if __name__ == "__main__":
    import time
    q, n, got = Mpmc(16), 3000, [[], []]
    assert q.pop() == (False, None) and all(q.push(i) for i in range(16)) and not q.push(1)
    assert [q.pop()[1] for _ in range(16)] == list(range(16))
    stop = threading.Event()

    def prod(b):
        for i in range(n):
            while not q.push(b + i):
                time.sleep(0)

    def cons(out):
        while True:
            end = stop.is_set()
            ok, v = q.pop()
            if ok:
                out.append(v)
            elif end:
                return
            else:
                time.sleep(0)
    ps = [threading.Thread(target=prod, args=(k * n,)) for k in range(2)]; cs = [threading.Thread(target=cons, args=(g,)) for g in got]
    for t in ps + cs:
        t.start()
    for t in ps:
        t.join()
    stop.set()
    for t in cs:
        t.join()
    assert sorted(got[0] + got[1]) == list(range(2 * n))
    for g in got:                                          # a ordem de cada produtor se mantem em cada consumidor
        assert all([x for x in g if x // n == k] == sorted(x for x in g if x // n == k) for k in range(2))
