"""Juncao por dispersao: tabela com o lado menor, percurso do outro; e a versao particionada para dados que nao cabem na memoria."""
from collections import defaultdict


def hash_join(left, right, lkey, rkey):
    """gera (linha da esquerda, linha da direita) com chave igual"""
    swap = len(right) < len(left)
    build, probe, bk, pk = (right, left, rkey, lkey) if swap else (left, right, lkey, rkey)
    table = defaultdict(list)
    for row in build:
        if (k := bk(row)) is not None:                     # como em SQL, nulo nao casa com nulo
            table[k].append(row)
    for row in probe:
        for other in table.get(pk(row), ()):
            yield (row, other) if swap else (other, row)


def grace_join(left, right, lkey, rkey, parts=16):
    """chaves iguais caem na mesma particao; em disco, cada particao e um arquivo"""
    lp, rp = [[] for _ in range(parts)], [[] for _ in range(parts)]
    for rows, out, key in ((left, lp, lkey), (right, rp, rkey)):
        for row in rows:
            out[hash(("part", key(row))) % parts].append(row)
    for a, b in zip(lp, rp):
        yield from hash_join(a, b, lkey, rkey)


# --- tests ---
if __name__ == "__main__":
    import random
    r, key = random.Random(1), lambda x: x[0]
    for n, m in ((0, 5), (5, 0), (100, 30), (30, 100)):
        a = [(r.choice([None, *range(20)]), i) for i in range(n)]; b = [(r.choice([None, *range(20)]), -i) for i in range(m)]
        e = sorted((x, y) for x in a for y in b if x[0] == y[0] and x[0] is not None)
        assert sorted(hash_join(a, b, key, key)) == e == sorted(grace_join(a, b, key, key))
