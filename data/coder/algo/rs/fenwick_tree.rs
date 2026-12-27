// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Arvore de Fenwick (BIT): soma de prefixo e atualizacao pontual em O(log n).

pub struct Fenwick { t: Vec<i64> } // t[0] nao e usada

impl Fenwick {
    /// Constroi em O(n).
    pub fn new(a: &[i64]) -> Self {
        let mut t = vec![0; a.len() + 1];
        t[1..].copy_from_slice(a);
        for i in 1..t.len() {
            let j = i + (i & i.wrapping_neg());
            if j < t.len() { t[j] += t[i]; }
        }
        Fenwick { t }
    }
    pub fn add(&mut self, i: usize, v: i64) {
        let mut i = i + 1;
        while i < self.t.len() { self.t[i] += v; i += i & i.wrapping_neg(); }
    }
    /// Soma de a[0..i].
    pub fn sum(&self, mut i: usize) -> i64 {
        let mut s = 0;
        while i > 0 { s += self.t[i]; i &= i - 1; }
        s
    }
    /// Menor i com sum(i + 1) > x, ou n; exige valores >= 0.
    pub fn find(&self, mut x: i64) -> usize {
        let (mut p, mut b) = (0, self.t.len().next_power_of_two());
        while b > 0 {
            if p + b < self.t.len() && self.t[p + b] <= x { p += b; x -= self.t[p]; }
            b /= 2;
        }
        p
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn matches_brute_force() {
        for n in [1usize, 2, 100] {
            let mut a: Vec<i64> = (0..n as i64).map(|i| i * 17 % 11).collect();
            let mut f = Fenwick::new(&a);
            for k in 0..300usize {
                f.add(k * 7 % n, 5); a[k * 7 % n] += 5;
                let j = k * 13 % (n + 1);
                let s: i64 = a[..j].iter().sum();
                assert_eq!(f.sum(j), s);
                assert_eq!(f.find(s), (0..n).find(|&i| a[..=i].iter().sum::<i64>() > s).unwrap_or(n));
            }
        }
    }
}
