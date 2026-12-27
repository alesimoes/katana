"""Deque de roubo de trabalho (Chase e Lev). Python nao tem compare-and-swap: Atomic imita um com trava, para estudar o protocolo.
Para uso real: concurrent.futures, ou collections.deque (append, pop e popleft sao atomicos)."""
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


class Deque:
    def __init__(self, cap=1024):
        self.cap, self.buf, self.top, self.bottom = cap, [None] * cap, Atomic(0), 0

    def push(self, v):
        """so o dono; False = cheio"""
        b = self.bottom
        if b - self.top.v >= self.cap:
            return False
        self.buf[b % self.cap] = v
        self.bottom = b + 1
        return True

    def pop(self):
        """so o dono, o mais novo; (False, None) = vazio"""
        self.bottom = b = self.bottom - 1                  # anuncia antes de olhar top
        t = self.top.v
        if t < b:
            return True, self.buf[b % self.cap]
        v = self.buf[b % self.cap]
        ok = t == b and self.top.cas(t, t + 1)             # ultimo item: disputa com os ladroes
        self.bottom = b + 1
        return ok, v if ok else None

    def steal(self):
        """qualquer thread, o mais antigo; (False, None) = vazio ou perdeu a disputa"""
        t = self.top.v
        if t >= self.bottom:
            return False, None
        v = self.buf[t % self.cap]
        return (True, v) if self.top.cas(t, t + 1) else (False, None)


# --- tests ---
if __name__ == "__main__":
    import time
    q, n, done, got = Deque(64), 10000, threading.Event(), [[] for _ in range(3)]
    assert q.pop() == q.steal() == (False, None); [q.push(i) for i in range(3)]
    assert q.steal() == (True, 0) and q.pop() == (True, 2) and q.pop() == (True, 1) and not q.pop()[0]

    def thief(out):
        while True:
            end = done.is_set(); ok, v = q.steal()
            if ok: out.append(v)
            elif end and q.top.v >= q.bottom: return
            else: time.sleep(0)
    ts = [threading.Thread(target=thief, args=(g,)) for g in got[:2]]
    for t in ts: t.start()
    for i in range(n):
        while not q.push(i):
            ok, v = q.pop()
            if ok: got[2].append(v)
        if i % 3 == 0:
            ok, v = q.pop()
            if ok: got[2].append(v)
    done.set()
    for t in ts: t.join()
    assert sorted(sum(got, [])) == list(range(n))
