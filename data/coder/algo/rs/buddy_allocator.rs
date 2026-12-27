// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Alocador buddy (contabilidade de enderecos): blocos em potencias de 2, divididos ao alocar e fundidos ao liberar.
use std::collections::{BTreeSet, HashMap};

pub struct Buddy { lo: usize, free: Vec<BTreeSet<usize>>, used: HashMap<usize, usize> } // free[k] = blocos livres de ordem k

impl Buddy {
    /// Area de 2^max bytes, menor bloco 2^min.
    pub fn new(min: usize, max: usize) -> Self {
        let mut free = vec![BTreeSet::new(); max + 1];
        free[max].insert(0);
        Buddy { lo: min, free, used: HashMap::new() }
    }
    pub fn alloc(&mut self, n: usize) -> Option<usize> {
        let k = self.lo.max(n.max(1).checked_next_power_of_two()?.trailing_zeros() as usize);
        let mut j = (k..self.free.len()).find(|&j| !self.free[j].is_empty())?;
        let off = self.free[j].pop_first()?;
        while j > k { j -= 1; self.free[j].insert(off + (1 << j)); } // devolve a metade de cima
        self.used.insert(off, k);
        Some(off)
    }
    /// false = endereco invalido ou ja liberado.
    pub fn free(&mut self, mut off: usize) -> bool {
        let Some(mut k) = self.used.remove(&off) else { return false };
        while k + 1 < self.free.len() && self.free[k].remove(&(off ^ (1 << k))) { off &= !(1 << k); k += 1; }
        self.free[k].insert(off);
        true
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn splits_and_merges() {
        let (mut b, mut live, mut s) = (Buddy::new(5, 16), Vec::<(usize, usize)>::new(), 1u32);
        assert!(b.alloc((1 << 16) + 1).is_none());
        for _ in 0..5000 {
            s = s.wrapping_mul(1103515245).wrapping_add(12345);
            if s >> 31 == 0 && !live.is_empty() { let i = (s >> 8) as usize % live.len(); assert!(b.free(live.swap_remove(i).0)); }
            else {
                let n = 1 + (s >> 8) as usize % 1500;
                if let Some(o) = b.alloc(n) { assert!(live.iter().all(|&(p, m)| o + n <= p || p + m <= o)); live.push((o, n)); }
            }
        }
        for (o, _) in live { assert!(b.free(o) && !b.free(o)); }
        assert_eq!(b.alloc(1 << 16), Some(0));
    }
}
