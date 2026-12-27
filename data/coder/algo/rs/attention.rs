// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Atencao causal com varias cabecas: softmax(Q K^T / sqrt(d)) V. q, k, v ja projetados, [seq][heads*d] num vetor so.

pub fn softmax(x: &mut [f32]) {
    let m = x.iter().copied().fold(f32::NEG_INFINITY, f32::max); // subtrai o maximo para nao estourar
    let mut s = 0.0;
    for v in x.iter_mut() { *v = (*v - m).exp(); s += *v; }
    for v in x.iter_mut() { *v /= s; }
}
/// Linhas [from, to) da saida, em `out` (dim por linha). Na geracao passo a passo, guarde k e v e calcule so a ultima.
pub fn attention(q: &[f32], k: &[f32], v: &[f32], from: usize, to: usize, heads: usize, d: usize, out: &mut [f32]) {
    let (dim, scale) = (heads * d, 1.0 / (d as f32).sqrt());
    let row = |m: &'_ [f32], t: usize, h: usize| -> std::ops::Range<usize> { debug_assert!(m.len() >= (t + 1) * dim); t * dim + h * d..t * dim + (h + 1) * d };
    for t in from..to {
        for h in 0..heads {
            let qt = &q[row(q, t, h)];
            let mut w: Vec<f32> = (0..=t).map(|j| qt.iter().zip(&k[row(k, j, h)]).map(|(a, b)| a * b).sum::<f32>() * scale).collect(); // so ate t
            softmax(&mut w);
            let o = &mut out[(t - from) * dim + h * d..(t - from) * dim + (h + 1) * d];
            o.fill(0.0);
            for (j, &wj) in w.iter().enumerate() { for (a, b) in o.iter_mut().zip(&v[row(v, j, h)]) { *a += wj * b; } }
        }
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn causal_and_incremental() {
        let mut s = 1u32;
        let mut mat = || (0..48).map(|_| { s = s.wrapping_mul(1103515245).wrapping_add(12345); ((s >> 8) % 2000) as f32 / 500.0 - 2.0 }).collect::<Vec<f32>>();
        let (q, k, v) = (mat(), mat(), mat());
        let mut all = vec![0.0; 48];
        attention(&q, &k, &v, 0, 6, 2, 4, &mut all);
        assert!((0..8).all(|i| (all[i] - v[i]).abs() < 1e-6)); // a primeira posicao so ve a si mesma
        for t in 0..6 { let n = (t + 1) * 8; let mut one = [0.0; 8]; attention(&q[..n], &k[..n], &v[..n], t, t + 1, 2, 4, &mut one); assert_eq!(one[..], all[t * 8..n]); }
        let mut big = [1000.0, 1000.0, -1000.0];
        softmax(&mut big);
        assert_eq!(big, [0.5, 0.5, 0.0]);
    }
}
