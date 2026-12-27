/* Traducao de endereco virtual em 4 niveis (indices de 9 bits, paginas de 4 KiB, como x86-64), com TLB mapeada direta.
 * Uma falta na TLB custa ate 4 leituras de memoria; pagina de 2 MiB corta uma e cobre 512 vezes mais com cada entrada. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define PG_P 1ull                     /* presente */
#define PG_W 2ull                     /* escrita permitida */
#define PG_BIG 128ull                 /* no nivel 1: pagina de 2 MiB */
#define PG_ADDR 0x000ffffffffff000ull
#define TLB_N 64
typedef struct { uint64_t (*frame)[512]; int nframe, cap; struct { uint64_t vpn, pte; int valid; } tlb[TLB_N]; long walks, reads; } Mmu;

/* memoria fisica das tabelas: `cap` quadros; o quadro 0 e a raiz */
int mmu_init(Mmu *m, int cap) { memset(m, 0, sizeof *m); m->frame = calloc((size_t)cap, sizeof *m->frame); m->cap = cap; m->nframe = 1; return m->frame != NULL; }
/* mapeia uma pagina (4 KiB, ou 2 MiB se big); 0 = sem quadros para as tabelas ou conflito com pagina grande */
int mmu_map(Mmu *m, uint64_t va, uint64_t pa, uint64_t flags, int big) {
    uint64_t t = 0; int last = big ? 1 : 0;
    for (int l = 3; l > last; l--) {
        uint64_t *e = &m->frame[t][va >> (12 + 9 * l) & 511];
        if (!(*e & PG_P)) { if (m->nframe == m->cap) return 0; *e = (uint64_t)m->nframe++ << 12 | PG_P | PG_W; }
        else if (l == 1 && (*e & PG_BIG)) return 0;
        t = (*e & PG_ADDR) >> 12;
    }
    m->frame[t][va >> (12 + 9 * last) & 511] = (pa & PG_ADDR) | flags | PG_P | (big ? PG_BIG : 0);
    m->tlb[(va >> 12) % TLB_N].valid = 0;                    /* invalida: a traducao antiga pode estar guardada */
    if (big) for (int i = 0; i < TLB_N; i++) m->tlb[i].valid = 0;
    return 1;
}
/* 1 = traduziu; 0 = falta de pagina ou de permissao */
int mmu_translate(Mmu *m, uint64_t va, int write, uint64_t *pa) {
    uint64_t vpn = va >> 12, pte = 0; int i = (int)(vpn % TLB_N);
    if (m->tlb[i].valid && m->tlb[i].vpn == vpn) pte = m->tlb[i].pte;
    else {
        uint64_t t = 0; m->walks++;
        for (int l = 3; l >= 0; l--) {
            uint64_t e = m->frame[t][va >> (12 + 9 * l) & 511]; m->reads++;
            if (!(e & PG_P)) return 0;
            if (l == 0) pte = e;
            else if (l == 1 && (e & PG_BIG)) { pte = e + ((vpn & 511) << 12); break; }       /* guarda como pagina de 4 KiB */
            else t = (e & PG_ADDR) >> 12;
        }
        m->tlb[i].vpn = vpn; m->tlb[i].pte = pte; m->tlb[i].valid = 1;
    }
    if (write && !(pte & PG_W)) return 0;
    *pa = (pte & PG_ADDR) | (va & 4095); return 1;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    Mmu m; uint64_t p; assert(mmu_init(&m, 64)); assert(!mmu_translate(&m, 0x1000, 0, &p));
    assert(mmu_map(&m, 0x7f0012345000, 0xabc000, PG_W, 0) && mmu_translate(&m, 0x7f0012345678, 1, &p) && p == 0xabc678);
    long w = m.walks; assert(mmu_translate(&m, 0x7f0012345fff, 0, &p) && p == 0xabcfff && m.walks == w);          /* veio da TLB */
    assert(mmu_map(&m, 0x7f0012346000, 0xdef000, 0, 0) && mmu_translate(&m, 0x7f0012346000, 0, &p) && !mmu_translate(&m, 0x7f0012346000, 1, &p));   /* so leitura */
    assert(mmu_map(&m, 0x7f0012345000, 0x111000, PG_W, 0) && mmu_translate(&m, 0x7f0012345001, 0, &p) && p == 0x111001);      /* remapear invalida */
    assert(mmu_map(&m, 0x40000000, 0x80000000, PG_W, 1)); long r = m.reads;
    assert(mmu_translate(&m, 0x40000000 + 0x123456, 1, &p) && p == 0x80123456 && m.reads - r == 3 && !mmu_map(&m, 0x40001000, 0, 0, 0));
    w = m.walks; for (uint64_t a = 0; a < 64 * 4096; a += 64) assert(mmu_translate(&m, 0x40000000 + a, 0, &p) && p == 0x80000000 + a); assert(m.walks - w == 64);
    free(m.frame); puts("ok"); return 0;
}
