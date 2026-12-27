// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Produto de matrizes C += A*B em blocos que cabem na cache, ordem i-k-j (o laco interno anda por linhas e vetoriza).

const B: usize = 64; // 3 blocos de 64x64 f32 = 48 KiB: ajuste para L1/L2
/// a [n][m], b [m][p], c [n][p], por linhas; zere c antes para ter C = A*B.
pub fn matmul(a: &[f32], b: &[f32], c: &mut [f32], n: usize, m: usize, p: usize) {
    assert!(a.len() >= n * m && b.len() >= m * p && c.len() >= n * p);
    for ii in (0..n).step_by(B) { for kk in (0..m).step_by(B) { for jj in (0..p).step_by(B) {
        let end = (jj + B).min(p);
        for i in ii..(ii + B).min(n) {
            let out = &mut c[i * p + jj..i * p + end];
            for k in kk..(kk + B).min(m) {
                let x = a[i * m + k];
                for (o, r) in out.iter_mut().zip(&b[k * p + jj..k * p + end]) { *o += x * r; }
            }
        }
    } } }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn matches_naive() {
        for (n, m, p) in [(1, 1, 1), (3, 70, 5), (65, 130, 129), (0, 5, 5)] {
            let a: Vec<f32> = (0..n * m).map(|i| (i * 7 % 13) as f32 - 6.0).collect();
            let b: Vec<f32> = (0..m * p).map(|i| (i * 11 % 17) as f32 - 8.0).collect();
            let mut c = vec![0.0; n * p];
            matmul(&a, &b, &mut c, n, m, p);
            for i in 0..n { for j in 0..p { assert_eq!(c[i * p + j], (0..m).map(|k| a[i * m + k] * b[k * p + j]).sum::<f32>()); } }
        }
    }
}
