// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Relogio vetorial: diz se um evento aconteceu antes de outro ou se foram concorrentes (partial_cmp = None).
use std::cmp::Ordering;
use std::collections::BTreeMap;

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct VClock(BTreeMap<u32, u64>); // processo -> contador; ausente = 0

impl VClock {
    /// Evento local ou envio (mande uma copia depois do tick).
    pub fn tick(&mut self, me: u32) { *self.0.entry(me).or_insert(0) += 1; }
    pub fn receive(&mut self, me: u32, msg: &VClock) {
        for (&p, &n) in &msg.0 { let c = self.0.entry(p).or_insert(0); *c = (*c).max(n); }
        self.tick(me);
    }
    fn le(&self, o: &Self) -> bool { self.0.iter().all(|(p, n)| o.0.get(p).map_or(false, |m| n <= m)) }
}
impl PartialOrd for VClock {
    fn partial_cmp(&self, o: &Self) -> Option<Ordering> {
        match (VClock::le(self, o), VClock::le(o, self)) { (true, true) => Some(Ordering::Equal), (true, false) => Some(Ordering::Less), (false, true) => Some(Ordering::Greater), _ => None }
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn causality() {
        let (mut a, mut b, mut c) = (VClock::default(), VClock::default(), VClock::default());
        a.tick(0);
        c.tick(2);
        b.receive(1, &a);
        assert!(a < b && b > a);
        assert_eq!(b.partial_cmp(&c), None); // concorrentes
        c.receive(2, &b);
        assert!(a < c && b < c);
        a.tick(0);
        assert_eq!(a.partial_cmp(&c), None);
        assert_eq!(a.partial_cmp(&a.clone()), Some(Ordering::Equal));
    }
}
