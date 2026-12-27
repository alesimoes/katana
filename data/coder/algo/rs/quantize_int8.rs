// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Quantizacao simetrica em int8 por bloco de 32 pesos, uma escala por bloco.

pub const BLOCK: usize = 32;
#[derive(Clone, Copy)]
pub struct QBlock { pub scale: f32, pub q: [i8; BLOCK] }

/// x.len() multiplo de 32.
pub fn quantize(x: &[f32]) -> Vec<QBlock> {
    assert_eq!(x.len() % BLOCK, 0);
    x.chunks_exact(BLOCK).map(|b| {
        let m = b.iter().fold(0f32, |a, v| a.max(v.abs()));
        let inv = if m > 0.0 { 127.0 / m } else { 0.0 };
        QBlock { scale: m / 127.0, q: std::array::from_fn(|i| (b[i] * inv).round() as i8) }
    }).collect()
}
pub fn restore(q: &[QBlock]) -> Vec<f32> { q.iter().flat_map(|b| b.q.iter().map(move |&v| b.scale * v as f32)).collect() }
/// Soma em inteiros dentro do bloco; so a escala e real.
pub fn dot(a: &[QBlock], b: &[QBlock]) -> f32 {
    a.iter().zip(b).map(|(x, y)| x.scale * y.scale * x.q.iter().zip(&y.q).map(|(&p, &r)| p as i32 * r as i32).sum::<i32>() as f32).sum()
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn small_error() {
        let mut s = 1u32;
        let mut gen = |z: usize| (0..1024).map(|i| { s = s.wrapping_mul(1103515245).wrapping_add(12345); if i < z { 0.0 } else { ((s >> 8) % 20001) as f32 / 10000.0 - 1.0 } }).collect::<Vec<f32>>();
        let (x, y) = (gen(32), gen(0));
        let (a, b) = (quantize(&x), quantize(&y));
        for (i, (u, v)) in x.iter().zip(restore(&a)).enumerate() { assert!((u - v).abs() <= a[i / BLOCK].scale * 0.5001); }
        let e: f32 = x.iter().zip(&y).map(|(p, q)| p * q).sum();
        assert!(a[0].scale == 0.0 && (dot(&a, &b) - e).abs() < 2.0);
    }
}
