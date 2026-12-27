// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Filtro FIR passa-baixa por sinc com janela de Hamming; atraso de (n-1)/2 amostras.
use std::f64::consts::PI;

/// n impar; cut = corte / taxa de amostragem (0 a 0.5); transicao de cerca de 3.3/n.
pub fn lowpass(n: usize, cut: f64) -> Vec<f64> {
    let mid = (n - 1) as f64 / 2.0;
    let mut h: Vec<f64> = (0..n).map(|i| {
        let t = i as f64 - mid;
        let v = if t == 0.0 { 2.0 * cut } else { (2.0 * PI * cut * t).sin() / (PI * t) };
        v * (0.54 - 0.46 * (2.0 * PI * i as f64 / (n - 1) as f64).cos())
    }).collect();
    let s: f64 = h.iter().sum();
    h.iter_mut().for_each(|v| *v /= s); // ganho 1 em frequencia zero
    h
}
pub fn highpass(n: usize, cut: f64) -> Vec<f64> {
    let mut h: Vec<f64> = lowpass(n, cut).into_iter().map(|v| -v).collect();
    h[(n - 1) / 2] += 1.0;
    h
}
pub fn apply(h: &[f64], x: &[f64]) -> Vec<f64> { (0..x.len()).map(|i| h.iter().zip(x[..=i].iter().rev()).map(|(a, b)| a * b).sum()).collect() }

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    fn gain(h: &[f64], f: f64) -> f64 {
        let p = |g: fn(f64) -> f64| h.iter().enumerate().map(|(i, v)| v * g(2.0 * PI * f * i as f64)).sum::<f64>();
        p(f64::cos).hypot(p(f64::sin))
    }
    #[test]
    fn response() {
        let h = lowpass(101, 0.1);
        assert!((0..8).all(|i| (gain(&h, i as f64 / 100.0) - 1.0).abs() < 0.01) && (12..=50).all(|i| gain(&h, i as f64 / 100.0) < 0.005));
        assert!(gain(&highpass(101, 0.1), 0.0) < 0.001);
        let tone = |f: f64, i: f64| (2.0 * PI * f * i).sin();
        let x: Vec<f64> = (0..400).map(|i| tone(0.02, i as f64) + tone(0.3, i as f64)).collect();
        for (i, y) in apply(&h, &x).into_iter().enumerate().skip(150) { assert!((y - tone(0.02, i as f64 - 50.0)).abs() < 0.01); }
    }
}
