// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! HyperLogLog: conta itens distintos com 2^P bytes; erro padrao perto de 1.04/sqrt(2^P).

const P: u32 = 12;
const M: usize = 1 << P;
pub struct HyperLogLog { r: Vec<u8> }

impl Default for HyperLogLog { fn default() -> Self { HyperLogLog { r: vec![0; M] } } }

impl HyperLogLog {
    pub fn add(&mut self, item: &[u8]) {
        let mut h = item.iter().fold(1469598103934665603u64, |h, &b| (h ^ b as u64).wrapping_mul(1099511628211));
        h ^= h >> 33; h = h.wrapping_mul(0xff51afd7ed558ccd);
        h ^= h >> 33; h = h.wrapping_mul(0xc4ceb9fe1a85ec53);
        h ^= h >> 33;
        let (i, rest) = ((h >> (64 - P)) as usize, h << P);
        let rank = if rest == 0 { 64 - P + 1 } else { rest.leading_zeros() + 1 } as u8;
        self.r[i] = self.r[i].max(rank);
    }
    pub fn count(&self) -> f64 {
        let m = M as f64;
        let z: f64 = self.r.iter().map(|&x| 0.5f64.powi(x as i32)).sum();
        let zero = self.r.iter().filter(|&&x| x == 0).count();
        let e = 0.7213 / (1.0 + 1.079 / m) * m * m / z;
        if e <= 2.5 * m && zero > 0 { m * (m / zero as f64).ln() } else { e } // poucos itens: contagem linear
    }
    pub fn merge(&mut self, o: &Self) { for (a, &b) in self.r.iter_mut().zip(&o.r) { *a = (*a).max(b); } }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn estimates() {
        let (mut a, mut b) = (HyperLogLog::default(), HyperLogLog::default());
        assert_eq!(a.count(), 0.0);
        for i in (0..100u32).chain(0..100) { a.add(&i.to_le_bytes()); }
        assert!((a.count() - 100.0).abs() < 5.0);
        for i in 0..200000u32 { a.add(&i.to_le_bytes()); b.add(&(i + 100000).to_le_bytes()); }
        assert!((a.count() / 200000.0 - 1.0).abs() < 0.07);
        a.merge(&b);
        assert!((a.count() / 300000.0 - 1.0).abs() < 0.07);
    }
}
