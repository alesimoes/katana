// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Traducao de endereco virtual em 4 niveis de 9 bits, paginas de 4 KiB ou 2 MiB, com TLB mapeada direta.

const P: u64 = 1; // presente
const W: u64 = 2; // escrita permitida
const BIG: u64 = 128; // no nivel 1: pagina de 2 MiB
const ADDR: u64 = 0x000f_ffff_ffff_f000;
pub struct Mmu { frames: Vec<[u64; 512]>, tlb: [Option<(u64, u64)>; 64], pub walks: u64, pub reads: u64 }
#[derive(Debug, PartialEq)]
pub enum Fault { NotMapped, ReadOnly }

fn index(va: u64, level: u32) -> usize { (va >> (12 + 9 * level) & 511) as usize }

impl Mmu {
    pub fn new() -> Self { Mmu { frames: vec![[0; 512]], tlb: [None; 64], walks: 0, reads: 0 } } // o quadro 0 e a raiz
    /// false = ja ha uma pagina grande nesse lugar.
    pub fn map(&mut self, va: u64, pa: u64, write: bool, big: bool) -> bool {
        let (mut t, last) = (0, if big { 1 } else { 0 });
        for l in (last + 1..4).rev() {
            let i = index(va, l);
            if self.frames[t][i] & P == 0 {
                self.frames.push([0; 512]);
                self.frames[t][i] = ((self.frames.len() - 1) as u64) << 12 | P | W;
            } else if l == 1 && self.frames[t][i] & BIG != 0 { return false; }
            t = ((self.frames[t][i] & ADDR) >> 12) as usize;
        }
        self.frames[t][index(va, last)] = (pa & ADDR) | P | if write { W } else { 0 } | if big { BIG } else { 0 };
        self.tlb = [None; 64]; // simples: invalida tudo (real: so as paginas mudadas)
        true
    }
    pub fn translate(&mut self, va: u64, write: bool) -> Result<u64, Fault> {
        let vpn = va >> 12;
        let slot = (vpn % 64) as usize;
        let pte = match self.tlb[slot] { Some((v, e)) if v == vpn => e, _ => { let e = self.walk(va)?; self.tlb[slot] = Some((vpn, e)); e } };
        if write && pte & W == 0 { return Err(Fault::ReadOnly); }
        Ok((pte & ADDR) | (va & 4095))
    }
    fn walk(&mut self, va: u64) -> Result<u64, Fault> {
        self.walks += 1;
        let mut t = 0;
        for l in (0..4).rev() { // ate 4 leituras de memoria por falta na TLB
            let e = self.frames[t][index(va, l)];
            self.reads += 1;
            if e & P == 0 { return Err(Fault::NotMapped); }
            if l == 0 { return Ok(e); }
            if l == 1 && e & BIG != 0 { return Ok(e + ((va >> 12 & 511) << 12)); } // guarda como pagina de 4 KiB
            t = ((e & ADDR) >> 12) as usize;
        }
        unreachable!()
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn translate() {
        let mut m = Mmu::new();
        assert_eq!(m.translate(0x1000, false), Err(Fault::NotMapped));
        assert!(m.map(0x7f0012345000, 0xabc000, true, false) && m.map(0x7f0012346000, 0xdef000, false, false));
        assert_eq!(m.translate(0x7f0012345678, true), Ok(0xabc678));
        let w = m.walks;
        assert_eq!(m.translate(0x7f0012345fff, false), Ok(0xabcfff));
        assert_eq!(m.walks, w); // veio da TLB
        assert_eq!(m.translate(0x7f0012346000, true), Err(Fault::ReadOnly));
        assert!(m.map(0x40000000, 0x80000000, true, true));
        let r = m.reads;
        assert_eq!(m.translate(0x40123456, true), Ok(0x80123456));
        assert!(m.reads - r == 3 && !m.map(0x40001000, 0, true, false));
    }
}
