// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Busca com o vetor em ordem de arvore por niveis (Eytzinger): sem desvio imprevisivel, boa em vetores grandes e imutaveis.

pub struct Eytzinger<T> { t: Vec<T> } // no k (de 1 em diante) em t[k - 1]; filhos em 2k e 2k+1

impl<T: Ord + Copy> Eytzinger<T> {
    pub fn new(sorted: &[T]) -> Self {
        fn fill<T: Copy>(s: &mut std::slice::Iter<T>, t: &mut [T], k: usize) {
            if k <= t.len() { fill(s, t, 2 * k); t[k - 1] = *s.next().unwrap(); fill(s, t, 2 * k + 1); }
        }
        let mut t = sorted.to_vec();
        fill(&mut sorted.iter(), &mut t, 1);
        Eytzinger { t }
    }
    /// Menor valor >= x.
    pub fn lower_bound(&self, x: T) -> Option<T> {
        let mut k = 1;
        while k <= self.t.len() { k = 2 * k + (self.t[k - 1] < x) as usize; }
        k >>= k.trailing_ones() + 1; // desfaz as descidas a direita do fim
        if k == 0 { None } else { Some(self.t[k - 1]) }
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn matches_linear() {
        for n in 0..70i32 {
            let a: Vec<i32> = (0..n).map(|i| i / 2 * 4).collect();
            let e = Eytzinger::new(&a);
            for x in -2..2 * n + 6 { assert_eq!(e.lower_bound(x), a.iter().copied().find(|&v| v >= x)); }
        }
    }
}
