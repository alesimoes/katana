"""Seqlock: leitores nao bloqueiam o escritor e repetem se houve escrita no meio. Em Python serve para estudar o protocolo; na
pratica, troque uma tupla imutavel de uma vez so (self.v = novo), que ja e atomico."""
import threading


class Seqlock:
    def __init__(self, values):
        self.seq, self.w, self._writer = 0, list(values), threading.Lock()

    def write(self, values):
        with self._writer:                                 # um escritor por vez
            self.seq += 1                                  # impar = escrita em andamento
            for i, v in enumerate(values):
                self.w[i] = v
            self.seq += 1

    def read(self):
        while True:
            a = self.seq
            if a & 1:
                continue
            v = [self.w[i] for i in range(len(self.w))]
            if self.seq == a:
                return v


# --- tests ---
if __name__ == "__main__":
    import sys
    sys.setswitchinterval(1e-5); s, done, bad = Seqlock([0, 0, 0]), threading.Event(), []

    def reader():
        last = 0
        while not done.is_set():
            a, b, c = s.read()
            if b != 2 * a or c != -a or a < last: bad.append((a, b, c))
            last = a
    ts = [threading.Thread(target=reader) for _ in range(2)]
    for t in ts: t.start()
    for i in range(1, 10001): s.write([i, 2 * i, -i])
    done.set()
    for t in ts: t.join()
    assert not bad and s.read() == [10000, 20000, -10000] and s.seq == 20000
