// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! FFT de base 2, iterativa e no lugar, e convolucao linear por FFT. Complexo = (real, imaginario).

pub type C = (f64, f64);
fn mul(a: C, b: C) -> C { (a.0 * b.0 - a.1 * b.1, a.0 * b.1 + a.1 * b.0) }

/// a.len() = potencia de 2; a inversa ja divide por n.
pub fn fft(a: &mut [C], inverse: bool) {
    let n = a.len();
    assert!(n.is_power_of_two());
    if n == 1 { return; }
    let bits = n.trailing_zeros();
    for i in 0..n {
        let j = i.reverse_bits() >> (usize::BITS - bits);
        if i < j { a.swap(i, j); }
    }
    let mut len = 2;
    while len <= n {
        let ang = if inverse { 2.0 } else { -2.0 } * std::f64::consts::PI / len as f64;
        let w: Vec<C> = (0..len / 2).map(|k| { let (s, c) = (ang * k as f64).sin_cos(); (c, s) }).collect();
        for block in a.chunks_exact_mut(len) {
            let (lo, hi) = block.split_at_mut(len / 2);
            for ((x, y), &t) in lo.iter_mut().zip(hi).zip(&w) {
                let (u, v) = (*x, mul(*y, t));
                *x = (u.0 + v.0, u.1 + v.1);
                *y = (u.0 - v.0, u.1 - v.1);
            }
        }
        len *= 2;
    }
    if inverse { for x in a.iter_mut() { *x = (x.0 / n as f64, x.1 / n as f64); } }
}
/// a e b nao vazios.
pub fn convolve(a: &[f64], b: &[f64]) -> Vec<f64> {
    let m = a.len() + b.len() - 1;
    let n = m.next_power_of_two(); // completa com zeros: sem volta circular
    let pad = |v: &[f64]| v.iter().map(|&x| (x, 0.0)).chain(std::iter::repeat((0.0, 0.0))).take(n).collect::<Vec<C>>();
    let (mut x, mut y) = (pad(a), pad(b));
    fft(&mut x, false);
    fft(&mut y, false);
    for (p, &q) in x.iter_mut().zip(&y) { *p = mul(*p, q); }
    fft(&mut x, true);
    x[..m].iter().map(|c| c.0).collect()
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn convolution_and_inverse() {
        let (a, b): (Vec<f64>, Vec<f64>) = ((0..50).map(|i| (i % 7) as f64 - 3.0).collect(), (0..13).map(|i| (i % 5) as f64 + 1.0).collect());
        for (k, o) in convolve(&a, &b).into_iter().enumerate() {
            let e: f64 = (0..50).filter(|&i| k >= i && k - i < 13).map(|i| a[i] * b[k - i]).sum();
            assert!((o - e).abs() < 1e-9);
        }
        let x: Vec<C> = (0..64).map(|i| (i as f64, (i * i % 17) as f64)).collect();
        let mut y = x.clone();
        fft(&mut y, false);
        assert!((y[0].0 - 2016.0).abs() < 1e-9);
        fft(&mut y, true);
        assert!(x.iter().zip(&y).all(|(p, q)| (p.0 - q.0).abs() < 1e-10 && (p.1 - q.1).abs() < 1e-10));
    }
}
