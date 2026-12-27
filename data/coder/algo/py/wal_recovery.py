"""Recuperacao por registro previo (WAL), ARIES resumido: repete a historia pelo LSN e desfaz quem nao terminou, com registros de
compensacao. Regras do disco: o registro antes da pagina que ele descreve; o commit so vale com o registro gravado (fsync)."""


class Db:
    def __init__(self, npages):
        self.log = []                                      # LSN = indice + 1
        self.pages = [(0, 0)] * npages                     # (valor, lsn do ultimo registro aplicado)

    def _apply(self, rec, page, val):
        self.log.append(rec); self.pages[page] = (val, len(self.log))

    def write(self, txn, page, val):
        old = self.pages[page][0]
        self._apply(("write", txn, page, old, val), page, val)

    def commit(self, txn):
        self.log.append(("commit", txn))                   # aqui: fsync do registro

    def abort(self, txn):
        self._undo({txn})

    def _undo(self, losers, limit=None):
        done = {r[5] for r in self.log if r[0] == "undo"}
        for i in range(len(self.log) - 1, -1, -1):
            r = self.log[i]
            if r[0] != "write" or r[1] not in losers or i + 1 in done:
                continue
            if limit is not None:                          # so para simular queda no meio
                if not limit: return
                limit -= 1
            self._apply(("undo", r[1], r[2], r[4], r[3], i + 1), r[2], r[3])
        self.log += [("abort", t) for t in sorted(losers)]

    def recover(self, limit=None):
        """chame ao abrir, com o registro e as paginas que estavam em disco; repetir nao muda nada"""
        losers = set()
        for lsn, r in enumerate(self.log, 1):
            if r[0] in ("commit", "abort"):
                losers.discard(r[1]); continue
            losers.add(r[1])
            if self.pages[r[2]][1] < lsn:
                self.pages[r[2]] = (r[4], lsn)
        self._undo(losers, limit)


# --- tests ---
if __name__ == "__main__":
    import random
    r = random.Random(1)
    for _ in range(500):
        d, disk, lock, good, cur, nt = Db(8), Db(8), {}, [0] * 8, [0, 1, 2, 3], 4
        for _ in range(r.randrange(100)):
            k, p, a = r.randrange(4), r.randrange(8), r.random(); x = cur[k]
            if a < .7:
                if lock.setdefault(p, x) == x: d.write(x, p, r.randrange(1, 1000))       # trava por pagina ate o fim
            else:
                d.commit(x) if a < .9 else d.abort(x)
                for q in [q for q in lock if lock[q] == x]:
                    if a < .9: good[q] = d.pages[q][0]
                    del lock[q]
                cur[k] = nt; nt += 1
            if r.random() < .25: p = r.randrange(8); disk.pages[p] = d.pages[p]          # pagina suja pode ir ao disco
        disk.log = d.log[:]                                # queda
        for _ in range(r.randrange(4)): disk.recover(r.randrange(3))                     # quedas durante a recuperacao
        disk.recover(); assert [p[0] for p in disk.pages] == good
        n = len(disk.log); disk.recover(); assert len(disk.log) == n
