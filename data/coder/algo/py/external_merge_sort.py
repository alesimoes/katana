"""Ordenacao externa: sequencias ordenadas do tamanho da memoria em arquivos temporarios, intercaladas com um heap."""
import heapq
import tempfile
from itertools import islice


def external_sort(lines, mem=100_000, fanout=64):
    """lines = iteravel de textos sem quebra de linha; gera em ordem, com ate `mem` linhas na memoria"""
    it, runs = iter(lines), []

    def spill(sorted_lines):
        f = tempfile.TemporaryFile("w+", encoding="utf-8", newline="\n")
        f.writelines(s + "\n" for s in sorted_lines); f.seek(0)
        return f

    def read(f):
        with f:
            for s in f:
                yield s[:-1]
    while chunk := list(islice(it, mem)):
        chunk.sort(); runs.append(spill(chunk))
        if len(runs) == fanout:                            # arquivos demais abertos: funde os que ha
            runs = [spill(heapq.merge(*map(read, runs)))]
    yield from heapq.merge(*map(read, runs))


# --- tests ---
if __name__ == "__main__":
    import random
    r = random.Random(1)
    for n, mem, fan in ((0, 10, 4), (1, 10, 4), (10, 10, 4), (11, 10, 4), (5000, 100, 7), (3000, 2999, 2)):
        a = ["%x" % r.randrange(1 << 20) + "é" * (i % 3) for i in range(n)]; assert list(external_sort(a, mem, fan)) == sorted(a)
