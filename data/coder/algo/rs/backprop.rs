// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Retropropagacao numa rede de uma camada oculta (tanh, saida linear, erro quadratico medio).

pub struct Net { pub w1: Vec<Vec<f64>>, pub w2: Vec<Vec<f64>> } // cada linha termina com o vies

fn layer(w: &[Vec<f64>], x: &[f64]) -> Vec<f64> { w.iter().map(|r| r.iter().zip(x).map(|(a, b)| a * b).sum::<f64>() + r[x.len()]).collect() }

impl Net {
    pub fn new(nin: usize, nhid: usize, nout: usize, mut seed: u32) -> Self {
        let mut mat = |r: usize, c: usize| (0..r).map(|_| (0..c).map(|_| { seed = seed.wrapping_mul(1103515245).wrapping_add(12345); ((seed >> 8) % 2000) as f64 / 1000.0 - 1.0 }).collect()).collect::<Vec<Vec<f64>>>();
        Net { w1: mat(nhid, nin + 1), w2: mat(nout, nhid + 1) }
    }
    /// (camada oculta, saida)
    pub fn forward(&self, x: &[f64]) -> (Vec<f64>, Vec<f64>) {
        let h: Vec<f64> = layer(&self.w1, x).into_iter().map(f64::tanh).collect();
        let y = layer(&self.w2, &h);
        (h, y)
    }
    /// (perda media, gradiente com a mesma forma da rede)
    pub fn grad(&self, xs: &[Vec<f64>], ts: &[Vec<f64>]) -> (f64, Net) {
        let zero = |w: &Vec<Vec<f64>>| w.iter().map(|r| vec![0.0; r.len()]).collect::<Vec<_>>();
        let (mut g, mut loss, m) = (Net { w1: zero(&self.w1), w2: zero(&self.w2) }, 0.0, xs.len() as f64);
        for (x, t) in xs.iter().zip(ts) {
            let (h, y) = self.forward(x);
            let mut dh = vec![0.0; h.len()];
            for k in 0..y.len() {
                let e = y[k] - t[k];
                let d = 2.0 * e / m;
                loss += e * e / m;
                for j in 0..h.len() { g.w2[k][j] += d * h[j]; dh[j] += d * self.w2[k][j]; }
                g.w2[k][h.len()] += d;
            }
            for j in 0..h.len() {
                let d = dh[j] * (1.0 - h[j] * h[j]); // derivada de tanh
                for i in 0..x.len() { g.w1[j][i] += d * x[i]; }
                g.w1[j][x.len()] += d;
            }
        }
        (loss, g)
    }
    pub fn step(&mut self, g: &Net, lr: f64) {
        for (w, d) in self.w1.iter_mut().chain(self.w2.iter_mut()).zip(g.w1.iter().chain(&g.w2)) { for (a, b) in w.iter_mut().zip(d) { *a -= lr * b; } }
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn gradient_matches_and_learns_xor() {
        let xs = vec![vec![0., 0.], vec![0., 1.], vec![1., 0.], vec![1., 1.]];
        let ts = vec![vec![0.], vec![1.], vec![1.], vec![0.]];
        let mut n = Net::new(2, 8, 1, 3);
        let g = n.grad(&xs, &ts).1;
        for j in 0..8 { for i in 0..3 { // diferenca finita central
            let o = n.w1[j][i];
            n.w1[j][i] = o + 1e-5; let a = n.grad(&xs, &ts).0;
            n.w1[j][i] = o - 1e-5; let b = n.grad(&xs, &ts).0;
            n.w1[j][i] = o;
            assert!(((a - b) / 2e-5 - g.w1[j][i]).abs() < 1e-6);
        } }
        for _ in 0..5000 { let g = n.grad(&xs, &ts).1; n.step(&g, 0.1); }
        assert!(n.grad(&xs, &ts).0 < 1e-2);
    }
}
