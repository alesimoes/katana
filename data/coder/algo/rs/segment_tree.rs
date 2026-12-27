// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Arvore de segmentos com propagacao preguicosa: soma v em [l, r) e consulta (soma, minimo) de [l, r).

#[derive(Clone, Copy)]
struct Seg { sum: i64, min: i64, add: i64 }
pub struct SegTree { n: usize, t: Vec<Seg> }

impl SegTree {
    pub fn new(a: &[i64]) -> Self {
        let mut s = SegTree { n: a.len(), t: vec![Seg { sum: 0, min: i64::MAX, add: 0 }; 4 * a.len().max(1)] };
        if !a.is_empty() { s.build(a, 1, 0, a.len()); }
        s
    }
    fn pull(&mut self, x: usize) {
        self.t[x].sum = self.t[2 * x].sum + self.t[2 * x + 1].sum;
        self.t[x].min = self.t[2 * x].min.min(self.t[2 * x + 1].min);
    }
    fn build(&mut self, a: &[i64], x: usize, lo: usize, hi: usize) {
        if hi - lo == 1 { self.t[x] = Seg { sum: a[lo], min: a[lo], add: 0 }; return; }
        let m = (lo + hi) / 2;
        self.build(a, 2 * x, lo, m);
        self.build(a, 2 * x + 1, m, hi);
        self.pull(x);
    }
    fn apply(&mut self, x: usize, len: usize, v: i64) {
        let s = &mut self.t[x];
        s.sum += v * len as i64; s.min += v; s.add += v;
    }
    fn push(&mut self, x: usize, lo: usize, m: usize, hi: usize) {
        let v = std::mem::take(&mut self.t[x].add);
        if v != 0 { self.apply(2 * x, m - lo, v); self.apply(2 * x + 1, hi - m, v); }
    }
    pub fn add(&mut self, l: usize, r: usize, v: i64) { if l < r { self.add_at(1, 0, self.n, l, r, v); } }
    fn add_at(&mut self, x: usize, lo: usize, hi: usize, l: usize, r: usize, v: i64) {
        if r <= lo || hi <= l { return; }
        if l <= lo && hi <= r { self.apply(x, hi - lo, v); return; }
        let m = (lo + hi) / 2;
        self.push(x, lo, m, hi);
        self.add_at(2 * x, lo, m, l, r, v);
        self.add_at(2 * x + 1, m, hi, l, r, v);
        self.pull(x);
    }
    /// Intervalo vazio: (0, i64::MAX).
    pub fn query(&mut self, l: usize, r: usize) -> (i64, i64) { if l < r { self.query_at(1, 0, self.n, l, r) } else { (0, i64::MAX) } }
    fn query_at(&mut self, x: usize, lo: usize, hi: usize, l: usize, r: usize) -> (i64, i64) {
        if r <= lo || hi <= l { return (0, i64::MAX); }
        if l <= lo && hi <= r { return (self.t[x].sum, self.t[x].min); }
        let m = (lo + hi) / 2;
        self.push(x, lo, m, hi);
        let (a, b) = (self.query_at(2 * x, lo, m, l, r), self.query_at(2 * x + 1, m, hi, l, r));
        (a.0 + b.0, a.1.min(b.1))
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn matches_brute_force() {
        let mut a: Vec<i64> = (0..137).map(|i| i * 31 % 50 - 20).collect();
        let (mut t, mut s) = (SegTree::new(&a), 7u32);
        for k in 0..3000 {
            s = s.wrapping_mul(1103515245).wrapping_add(12345);
            let (x, y) = ((s >> 8) as usize % 138, (s >> 17) as usize % 138);
            let (l, r) = (x.min(y), x.max(y));
            if k % 2 == 1 { let v = (s >> 25) as i64 - 60; t.add(l, r, v); a[l..r].iter_mut().for_each(|e| *e += v); }
            else { assert_eq!(t.query(l, r), (a[l..r].iter().sum(), a[l..r].iter().copied().min().unwrap_or(i64::MAX))); }
        }
    }
}
