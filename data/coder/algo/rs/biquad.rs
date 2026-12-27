// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Filtro IIR de segunda ordem (biquad), forma direta II transposta.
use std::f64::consts::PI;

#[derive(Clone)]
pub struct Biquad { b: [f64; 3], a: [f64; 2], z: [f64; 2] }

impl Biquad {
    fn new(b0: f64, b1: f64, w: f64, q: f64) -> Self {
        let al = w.sin() / (2.0 * q);
        let a0 = 1.0 + al;
        Biquad { b: [b0 / a0, b1 / a0, b0 / a0], a: [-2.0 * w.cos() / a0, (1.0 - al) / a0], z: [0.0; 2] }
    }
    /// f = frequencia / taxa de amostragem (0 a 0.5); q = FRAC_1_SQRT_2 da Butterworth.
    pub fn lowpass(f: f64, q: f64) -> Self { let w = 2.0 * PI * f; Self::new((1.0 - w.cos()) / 2.0, 1.0 - w.cos(), w, q) }
    pub fn highpass(f: f64, q: f64) -> Self { let w = 2.0 * PI * f; Self::new((1.0 + w.cos()) / 2.0, -(1.0 + w.cos()), w, q) }
    pub fn step(&mut self, x: f64) -> f64 {
        let y = self.b[0] * x + self.z[0];
        self.z[0] = self.b[1] * x - self.a[0] * y + self.z[1];
        self.z[1] = self.b[2] * x - self.a[1] * y;
        y
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    fn gain(mut b: Biquad, f: f64) -> f64 { (0..6000).map(|i| b.step((2.0 * PI * f * i as f64).sin())).skip(3000).fold(0.0, |m, y| m.max(y.abs())) }
    #[test]
    fn response() {
        let q = std::f64::consts::FRAC_1_SQRT_2;
        let (l, h) = (Biquad::lowpass(0.05, q), Biquad::highpass(0.05, q));
        assert!((gain(l.clone(), 0.001) - 1.0).abs() < 1e-3 && (gain(l.clone(), 0.05) - q).abs() < 2e-3 && gain(l, 0.4) < 0.01);
        assert!(gain(h.clone(), 0.001) < 1e-3 && (gain(h, 0.05) - q).abs() < 2e-3);
    }
}
