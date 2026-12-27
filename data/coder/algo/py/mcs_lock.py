"""Trava MCS: fila de espera, cada thread espera no seu proprio no. Em Python a espera usa Event e a troca atomica e imitada com
trava, para estudar o protocolo; na pratica use threading.Lock."""
import threading


class Node:
    def __init__(self):
        self.next, self.go = None, threading.Event()


class McsLock:
    def __init__(self):
        self.tail, self._atomic = None, threading.Lock()

    def _swap(self, new):
        with self._atomic:
            old, self.tail = self.tail, new
            return old

    def _cas(self, old, new):
        with self._atomic:
            if self.tail is not old:
                return False
            self.tail = new
            return True

    def acquire(self):
        me = Node(); prev = self._swap(me)
        if prev is not None:
            prev.next = me
            me.go.wait()                                   # so o antecessor acorda este no: ordem de chegada
        return me

    def release(self, me):
        if me.next is None:
            if self._cas(me, None):
                return
            while me.next is None:                         # alguem entrou na fila e ainda vai se ligar
                pass
        me.next.go.set()


# --- tests ---
if __name__ == "__main__":
    import sys
    sys.setswitchinterval(1e-5); l, total, inside = McsLock(), [0], [0]

    def work():
        for _ in range(1500):
            n = l.acquire(); inside[0] += 1; assert inside[0] == 1
            v = total[0]; total[0] = v + 1
            inside[0] -= 1; l.release(n)
    ts = [threading.Thread(target=work) for _ in range(4)]
    for t in ts: t.start()
    for t in ts: t.join()
    assert total[0] == 6000 and l.tail is None
