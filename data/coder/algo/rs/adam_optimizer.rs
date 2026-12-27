// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! AdamW: medias moveis do gradiente e do seu quadrado, correcao de inicio e decaimento de peso separado do gradiente.

pub struct AdamW { pub lr: f64, pub b1: f64, pub b2: f64, pub eps: f64, pub decay: f64, t: i32, m: Vec<f64>, v: Vec<f64> }

impl AdamW {
    pub fn new(n: usize, lr: f64) -> Self { AdamW { lr, b1: 0.9, b2: 0.999, eps: 1e-8, decay: 0.0, t: 0, m: vec![0.0; n], v: vec![0.0; n] } }
    pub fn step(&mut self, w: &mut [f64], g: &[f64]) {
        self.t += 1;
        let (c1, c2) = (1.0 - self.b1.powi(self.t), 1.0 - self.b2.powi(self.t));
        for i in 0..w.len() {
            self.m[i] = self.b1 * self.m[i] + (1.0 - self.b1) * g[i];
            self.v[i] = self.b2 * self.v[i] + (1.0 - self.b2) * g[i] * g[i];
            w[i] -= self.lr * (self.m[i] / c1 / ((self.v[i] / c2).sqrt() + self.eps) + self.decay * w[i]);
        }
    }
}
/// Reduz o gradiente se a norma passar de max; devolve a norma original.
pub fn clip_norm(g: &mut [f64], max: f64) -> f64 {
    let n = g.iter().map(|x| x * x).sum::<f64>().sqrt();
    if n > max { g.iter_mut().for_each(|x| *x *= max / n); }
    n
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn converges() {
        let mut w = [1.0, 1.0];
        AdamW::new(2, 0.1).step(&mut w, &[1000.0, -0.001]);
        assert!((w[0] - 0.9).abs() < 1e-6 && (w[1] - 1.1).abs() < 1e-5); // 1o passo = lr, qualquer que seja a escala
        let (mut x, mut o) = ([-1.2, 1.0], AdamW::new(2, 0.01));
        for _ in 0..20000 { let d = x[1] - x[0] * x[0]; let g = [-400.0 * x[0] * d - 2.0 * (1.0 - x[0]), 200.0 * d]; o.step(&mut x, &g); }
        assert!((x[0] - 1.0f64).abs() < 1e-2 && (x[1] - 1.0f64).abs() < 2e-2);
        let mut g = [3.0, 4.0];
        assert!(clip_norm(&mut g, 1.0) == 5.0 && (g[0] - 0.6).abs() < 1e-12);
    }
}
