"""Traducao de endereco virtual em 4 niveis de 9 bits, paginas de 4 KiB ou 2 MiB, com TLB mapeada direta."""


class PageFault(Exception):
    pass


class Mmu:
    def __init__(self, tlb=64):
        self.root, self.tlb, self.walks, self.reads = {}, [None] * tlb, 0, 0

    @staticmethod
    def _ix(va, level):
        return va >> (12 + 9 * level) & 511

    def map(self, va, pa, write=True, big=False):
        """big = pagina de 2 MiB (folha no nivel 1)"""
        t, last = self.root, 1 if big else 0
        for l in range(3, last, -1):
            t = t.setdefault(self._ix(va, l), {})
            if isinstance(t, tuple):
                raise ValueError("ja ha uma pagina grande aqui")
        t[self._ix(va, last)] = (pa, write)
        self.tlb = [None] * len(self.tlb)                  # simples: invalida tudo (real: so as paginas mudadas)

    def translate(self, va, write=False):
        vpn = va >> 12; e = self.tlb[vpn % len(self.tlb)]
        if not e or e[0] != vpn:
            t, self.walks = self.root, self.walks + 1
            for l in range(3, -1, -1):                     # ate 4 leituras de memoria por falta na TLB
                self.reads += 1; t = t.get(self._ix(va, l))
                if t is None:
                    raise PageFault(hex(va))
                if isinstance(t, tuple):
                    break
            pa, w = t
            if l == 1:
                pa += (vpn & 511) << 12
            e = self.tlb[vpn % len(self.tlb)] = (vpn, pa, w)
        if write and not e[2]:
            raise PageFault("so leitura: " + hex(va))
        return e[1] | va & 4095


# --- tests ---
if __name__ == "__main__":
    def faults(f, *a):
        try: f(*a)
        except PageFault: return True
    m = Mmu(); assert faults(m.translate, 0x1000); m.map(0x7f0012345000, 0xabc000); assert m.translate(0x7f0012345678, True) == 0xabc678
    w = m.walks; assert m.translate(0x7f0012345fff) == 0xabcfff and m.walks == w
    m.map(0x7f0012346000, 0xdef000, write=False); assert m.translate(0x7f0012346000) == 0xdef000 and faults(m.translate, 0x7f0012346000, True)
    m.map(0x7f0012345000, 0x111000); assert m.translate(0x7f0012345001) == 0x111001
    m.map(0x40000000, 0x80000000, big=True); r = m.reads; assert m.translate(0x40123456) == 0x80123456 and m.reads - r == 3
