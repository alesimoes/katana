// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Previsor de desvios: contador saturado de 2 bits e gshare (historico global misturado ao endereco).

pub struct Predictor { t: Vec<u8>, hist: usize, hist_mask: usize, pub hits: u64, pub misses: u64 }

impl Predictor {
    /// hist_bits = 0: so o contador; ate 12: gshare.
    pub fn new(hist_bits: u32) -> Self { Predictor { t: vec![1; 4096], hist: 0, hist_mask: (1 << hist_bits) - 1, hits: 0, misses: 0 } }
    /// Informa o desvio; devolve se a previsao acertou.
    pub fn branch(&mut self, pc: usize, taken: bool) -> bool {
        let c = &mut self.t[(pc ^ self.hist) & 4095];
        let ok = (*c >= 2) == taken;
        *c = if taken { (*c + 1).min(3) } else { c.saturating_sub(1) }; // muda de ideia so depois de dois erros
        self.hist = (self.hist << 1 | taken as usize) & self.hist_mask;
        if ok { self.hits += 1 } else { self.misses += 1 }
        ok
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    fn run(f: impl Fn(u32) -> bool) -> (u64, u64) {
        let (mut a, mut b) = (Predictor::new(0), Predictor::new(12));
        for i in 0..10000 { a.branch(77, f(i)); b.branch(77, f(i)); }
        (a.misses, b.misses)
    }
    #[test]
    fn patterns() {
        assert!(run(|i| i % 100 != 99).0 <= 102);
        let (a, b) = run(|i| i & 1 == 1);
        assert!(a >= 4999 && b < 50);
        let (a, b) = run(|i| (i.wrapping_mul(2654435761) ^ i.wrapping_mul(i)) >> 17 & 1 == 1); // quase aleatorio
        assert!(a > 3500 && b > 2000);
    }
}
