// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Paxos de decreto unico: um grupo escolhe UM valor. Quem chama leva as mensagens; um aceitador real grava em disco antes de responder.
use std::collections::BTreeSet;

pub struct Acceptor<V> { promised: u64, accepted: Option<(u64, V)> }
pub struct Proposer<V> { pub n: u64, pub value: V, majority: usize, best: u64, promises: BTreeSet<usize>, accepts: BTreeSet<usize> }

impl<V: Clone> Acceptor<V> {
    pub fn new() -> Self { Acceptor { promised: 0, accepted: None } }
    /// Fase 1b: Some(o que ja aceitou) se prometeu; None se recusou.
    pub fn prepare(&mut self, n: u64) -> Option<Option<(u64, V)>> {
        if n <= self.promised { return None; }
        self.promised = n;
        Some(self.accepted.clone())
    }
    /// Fase 2b.
    pub fn accept(&mut self, n: u64, v: V) -> bool {
        if n < self.promised { return false; }
        self.promised = n;
        self.accepted = Some((n, v));
        true
    }
}
impl<V> Proposer<V> {
    /// n unico e crescente: rodada * nos + id, com rodada >= 1.
    pub fn new(n: u64, value: V, nodes: usize) -> Self { Proposer { n, value, majority: nodes / 2 + 1, best: 0, promises: BTreeSet::new(), accepts: BTreeSet::new() } }
    /// true uma vez, quando a maioria se forma: mande accept(n, value) a todos.
    pub fn on_promise(&mut self, from: usize, prior: Option<(u64, V)>) -> bool {
        if self.promises.len() >= self.majority || !self.promises.insert(from) { return false; }
        if let Some((n, v)) = prior { if n > self.best { self.best = n; self.value = v; } } // obrigatorio adotar o de maior numero
        self.promises.len() == self.majority
    }
    /// true uma vez, quando o valor foi escolhido.
    pub fn on_accepted(&mut self, from: usize) -> bool { self.accepts.insert(from) && self.accepts.len() == self.majority }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn later_proposer_keeps_the_chosen_value() {
        let mut a: Vec<Acceptor<&str>> = (0..5).map(|_| Acceptor::new()).collect();
        let mut p = Proposer::new(5, "x", 5);
        for i in 0..3 { let r = a[i].prepare(5).unwrap(); assert_eq!(p.on_promise(i, r), i == 2); }
        for i in 0..3 { assert!(a[i].accept(5, p.value)); assert_eq!(p.on_accepted(i), i == 2); }
        let mut q = Proposer::new(11, "y", 5);
        for i in 2..5 { let r = a[i].prepare(11).unwrap(); q.on_promise(i, r); }
        assert_eq!(q.value, "x");
        assert!(a[2].prepare(7).is_none() && !a[2].accept(5, "z"));
    }
}
