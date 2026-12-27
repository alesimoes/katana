// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! CRDT conjunto com remocao observada (OR-Set otimizado, sem marcas de apagado): replicas convergem ao trocar estado em qualquer
//! ordem. Numa inclusao concorrente com uma remocao, a inclusao vence.
use std::collections::BTreeMap;

#[derive(Clone, Debug, PartialEq)]
pub struct OrSet<T: Ord> { me: u32, dots: BTreeMap<T, BTreeMap<u32, u64>>, seen: BTreeMap<u32, u64> } // seen: replica -> maior contador visto

fn at(m: &BTreeMap<u32, u64>, r: u32) -> u64 { m.get(&r).copied().unwrap_or(0) }

impl<T: Ord + Clone> OrSet<T> {
    pub fn new(me: u32) -> Self { OrSet { me, dots: BTreeMap::new(), seen: BTreeMap::new() } }
    pub fn contains(&self, x: &T) -> bool { self.dots.contains_key(x) }
    pub fn insert(&mut self, x: T) {
        let n = self.seen.entry(self.me).or_insert(0);
        *n += 1;
        self.dots.insert(x, BTreeMap::from([(self.me, *n)]));
    }
    /// Apaga so o que esta replica ja viu.
    pub fn remove(&mut self, x: &T) { self.dots.remove(x); }
    pub fn merge(&mut self, o: &Self) {
        let (empty, mut out) = (BTreeMap::new(), BTreeMap::new());
        for x in self.dots.keys().chain(o.dots.keys()) {
            let (a, b) = (self.dots.get(x).unwrap_or(&empty), o.dots.get(x).unwrap_or(&empty));
            let mut d = BTreeMap::new();
            for &r in a.keys().chain(b.keys()) {
                let (mut p, mut q) = (at(a, r), at(b, r));
                if p != q { // visto pelo outro lado e ausente la: foi removido
                    if p <= at(&o.seen, r) { p = 0; }
                    if q <= at(&self.seen, r) { q = 0; }
                }
                if p.max(q) > 0 { d.insert(r, p.max(q)); }
            }
            if !d.is_empty() { out.insert(x.clone(), d); }
        }
        self.dots = out;
        for (&r, &n) in &o.seen { let c = self.seen.entry(r).or_insert(0); *c = (*c).max(n); }
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn add_wins_and_converges() {
        let (mut a, mut b) = (OrSet::new(0), OrSet::new(1));
        a.insert("x");
        b.merge(&a);
        b.remove(&"x");
        a.merge(&b);
        assert!(!a.contains(&"x"));
        a.insert("y");
        b.merge(&a);
        a.remove(&"y");
        b.insert("y");
        let old = a.clone();
        a.merge(&b);
        b.merge(&old);
        assert!(a.contains(&"y") && a.dots == b.dots && a.seen == b.seen);
        let before = a.clone();
        a.merge(&b);
        assert_eq!(a, before); // idempotente
    }
}
