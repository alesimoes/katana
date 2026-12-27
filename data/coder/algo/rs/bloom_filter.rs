// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Filtro de Bloom: "talvez esteja" ou "com certeza nao esta".

pub struct Bloom { bits: Vec<u64>, m: u64, k: u32 }

fn hash(data: &[u8], seed: u64) -> u64 {
    let mut h = data.iter().fold(1469598103934665603 ^ seed, |h, &b| (h ^ b as u64).wrapping_mul(1099511628211));
    h ^= h >> 33; h = h.wrapping_mul(0xff51afd7ed558ccd);
    h ^= h >> 33; h = h.wrapping_mul(0xc4ceb9fe1a85ec53);
    h ^ h >> 33
}

impl Bloom {
    /// n itens esperados; fp = taxa de falso positivo desejada (0 < fp < 1).
    pub fn new(n: usize, fp: f64) -> Self {
        let (n, ln2) = (n.max(1) as f64, std::f64::consts::LN_2);
        let words = ((-n * fp.ln() / (ln2 * ln2)) / 64.0).ceil().max(1.0) as usize;
        let m = words as u64 * 64;
        Bloom { bits: vec![0; words], m, k: ((m as f64 / n * ln2).round() as u32).clamp(1, 30) }
    }
    fn positions(&self, item: &[u8]) -> impl Iterator<Item = (usize, u64)> {
        let (h, g, m) = (hash(item, 0), hash(item, 0x9e3779b97f4a7c15) | 1, self.m);
        (0..self.k as u64).map(move |i| { let p = h.wrapping_add(i.wrapping_mul(g)) % m; ((p / 64) as usize, 1u64 << (p % 64)) })
    }
    pub fn insert(&mut self, item: &[u8]) { for (w, b) in self.positions(item) { self.bits[w] |= b; } }
    pub fn maybe_contains(&self, item: &[u8]) -> bool { self.positions(item).all(|(w, b)| self.bits[w] & b != 0) }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn no_false_negative_and_rate_near_target() {
        let mut b = Bloom::new(10000, 0.01);
        for i in 0..10000u32 { b.insert(&i.to_le_bytes()); }
        assert!((0..10000u32).all(|i| b.maybe_contains(&i.to_le_bytes())));
        assert!((10000..110000u32).filter(|i| b.maybe_contains(&i.to_le_bytes())).count() < 1500);
    }
}
