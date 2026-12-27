"""Pilha de Treiber. Python nao tem compare-and-swap: Atomic imita um com trava, para estudar o protocolo. Com coletor de lixo e
nos novos a cada push nao ha problema ABA (o endereco nao e reusado enquanto alguem o segura). Para uso real: list ou deque."""
import threading


class Atomic:
    def __init__(self, v):
        self.v, self._l = v, threading.Lock()

    def cas(self, old, new):
        with self._l:
            if self.v is not old:
                return False
            self.v = new
            return True


class TreiberStack:
    def __init__(self):
        self.top = Atomic(None)                            # no = (valor, proximo)

    def push(self, v):
        while True:
            old = self.top.v
            if self.top.cas(old, (v, old)):
                return

    def pop(self):
        """(False, None) = vazia"""
        while True:
            old = self.top.v
            if old is None:
                return False, None
            if self.top.cas(old, old[1]):
                return True, old[0]


# --- tests ---
if __name__ == "__main__":
    s, got = TreiberStack(), [[] for _ in range(4)]
    for i in range(5):
        s.push(i)
    assert [s.pop()[1] for _ in range(5)] == [4, 3, 2, 1, 0] and s.pop() == (False, None)

    def work(k):
        for i in range(3000):
            s.push(k * 3000 + i)
            if i % 2:
                got[k].append(s.pop()[1])
    ts = [threading.Thread(target=work, args=(k,)) for k in range(4)]
    for t in ts:
        t.start()
    for t in ts:
        t.join()
    rest = []
    while (x := s.pop())[0]:
        rest.append(x[1])
    assert sorted(sum(got, rest)) == list(range(12000))
