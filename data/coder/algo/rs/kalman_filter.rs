// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Filtro de Kalman de velocidade constante: posicao e velocidade a partir de medidas ruidosas de posicao.

pub struct Kalman { pub x: f64, pub v: f64, p00: f64, p01: f64, p11: f64 }

impl Kalman {
    /// Incerteza inicial grande: a primeira medida manda.
    pub fn new() -> Self { Kalman { x: 0.0, v: 0.0, p00: 1e6, p01: 0.0, p11: 1e6 } }
    /// q = variancia da aceleracao.
    pub fn predict(&mut self, dt: f64, q: f64) {
        self.x += dt * self.v;
        self.p00 += dt * (2.0 * self.p01 + dt * self.p11) + q * dt.powi(4) / 4.0;
        self.p01 += dt * self.p11 + q * dt.powi(3) / 2.0;
        self.p11 += q * dt * dt;
    }
    /// r = variancia do ruido da medida; devolve a inovacao.
    pub fn update(&mut self, z: f64, r: f64) -> f64 {
        let (y, s) = (z - self.x, self.p00 + r);
        let (k0, k1) = (self.p00 / s, self.p01 / s);
        self.x += k0 * y;
        self.v += k1 * y;
        self.p11 -= k1 * self.p01;
        self.p01 *= 1.0 - k0;
        self.p00 *= 1.0 - k0;
        y
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn beats_raw_measurement() {
        let (mut k, mut s, mut raw, mut est) = (Kalman::new(), 1u32, 0.0, 0.0);
        for i in 0..2000 {
            let pos = 5.0 + 0.2 * i as f64;
            let z = pos + (0..12).map(|_| { s = s.wrapping_mul(1103515245).wrapping_add(12345); ((s >> 8) % 10000) as f64 / 10000.0 - 0.5 }).sum::<f64>();
            k.predict(0.1, 1e-4);
            k.update(z, 1.0);
            if i > 200 { raw += (z - pos).powi(2); est += (k.x - pos).powi(2); }
        }
        assert!(est < raw / 10.0 && (k.v - 2.0).abs() < 0.2);
    }
}
