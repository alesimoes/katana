"""Escalonador justo por tempo virtual: roda a tarefa que menos recebeu CPU em proporcao ao peso. Heap por tempo virtual."""
import heapq


class FairScheduler:
    def __init__(self):
        self.heap, self.vtime, self.weight, self.min, self.seq = [], {}, {}, 0.0, 0

    def wake(self, task, weight=1.0):
        """tarefa nova ou que acordou; quem dormiu volta no minimo atual, sem credito acumulado"""
        self.weight[task] = weight
        self._push(task, max(self.min, self.vtime.get(task, 0.0)))

    def _push(self, task, v):
        self.vtime[task] = v; self.seq += 1
        heapq.heappush(self.heap, (v, self.seq, task))

    def pick(self):
        """tira a proxima tarefa da fila, ou None"""
        if not self.heap:
            return None
        v, _, task = heapq.heappop(self.heap); self.min = max(self.min, v)
        return task

    def done(self, task, used, runnable=True):
        """cobra o tempo usado; runnable=False: foi dormir (volta com wake)"""
        v = self.vtime[task] + used / self.weight[task]
        if runnable:
            self._push(task, v)
        else:
            self.vtime[task] = v


# --- tests ---
if __name__ == "__main__":
    s, got = FairScheduler(), {"a": 0, "b": 0, "c": 0}
    assert s.pick() is None
    s.wake("a"); s.wake("b", 2); s.wake("c")
    for i in range(20000):
        t = s.pick(); got[t] += 1; s.done(t, 1)
    assert abs(got["b"] / got["a"] - 2) < .01 and abs(got["c"] / got["a"] - 1) < .01
    while (t := s.pick()) != "a": s.done(t, 1)
    s.done("a", 1, runnable=False)
    for _ in range(5000): t = s.pick(); assert t != "a"; s.done(t, 1)
    s.wake("a"); seq = []
    for _ in range(500): t = s.pick(); seq.append(t); s.done(t, 1)
    assert "aaaa" not in "".join(seq) and seq.count("a") > 100      # nao monopoliza
