// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Controle de concorrencia por versoes (MVCC) com isolamento de snapshot: o primeiro a confirmar vence. Nao impede write skew.
//! Para varias threads, guarde o Store num RwLock: a transacao so o usa durante cada chamada.
use std::collections::HashMap;
use std::hash::Hash;

pub struct Store<K, V> { versions: HashMap<K, Vec<(u64, Option<V>)>>, clock: u64 } // None = apagado; em ordem crescente de instante
pub struct Txn<K, V> { pub start: u64, writes: HashMap<K, Option<V>> }
#[derive(Debug, PartialEq)]
pub struct Conflict;

impl<K: Hash + Eq + Clone, V: Clone> Store<K, V> {
    pub fn new() -> Self { Store { versions: HashMap::new(), clock: 0 } }
    pub fn begin(&self) -> Txn<K, V> { Txn { start: self.clock, writes: HashMap::new() } }
    pub fn get(&self, t: &Txn<K, V>, k: &K) -> Option<V> {
        if let Some(w) = t.writes.get(k) { return w.clone(); } // le o que ela mesma escreveu
        self.versions.get(k)?.iter().rev().find(|v| v.0 <= t.start)?.1.clone()
    }
    /// Conflict: nada foi gravado; repita a transacao inteira.
    pub fn commit(&mut self, t: Txn<K, V>) -> Result<(), Conflict> {
        let late = |k: &K| self.versions.get(k).and_then(|v| v.last()).map_or(false, |v| v.0 > t.start);
        if t.writes.keys().any(late) { return Err(Conflict); }
        if t.writes.is_empty() { return Ok(()); }
        self.clock += 1;
        for (k, v) in t.writes { self.versions.entry(k).or_default().push((self.clock, v)); }
        Ok(())
    }
    /// Descarta o que ninguem mais ve; oldest = menor start das transacoes abertas.
    pub fn vacuum(&mut self, oldest: u64) {
        self.versions.retain(|_, v| {
            let keep = v.iter().rposition(|x| x.0 <= oldest).unwrap_or(0);
            v.drain(..keep);
            if v[0].0 <= oldest && v[0].1.is_none() { v.remove(0); }
            !v.is_empty()
        });
    }
}
impl<K: Hash + Eq, V> Txn<K, V> {
    pub fn put(&mut self, k: K, v: V) { self.writes.insert(k, Some(v)); }
    pub fn delete(&mut self, k: K) { self.writes.insert(k, None); }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn snapshot_and_first_committer_wins() {
        let mut s = Store::new();
        let mut a = s.begin();
        a.put("x", 10);
        let b = s.begin();
        assert_eq!(s.get(&a, &"x"), Some(10));
        s.commit(a).unwrap();
        assert_eq!(s.get(&b, &"x"), None);
        let (mut a, mut b, c) = (s.begin(), s.begin(), s.begin());
        a.put("x", 11); b.put("x", 12); b.put("y", 1);
        s.commit(a).unwrap();
        assert_eq!(s.commit(b), Err(Conflict));
        s.vacuum(c.start);
        let d = s.begin();
        assert_eq!((s.get(&c, &"x"), s.get(&d, &"x"), s.get(&d, &"y")), (Some(10), Some(11), None));
        let mut e = s.begin();
        e.delete("x");
        s.commit(e).unwrap();
        assert_eq!((s.get(&s.begin(), &"x"), s.get(&d, &"x")), (None, Some(11)));
        s.vacuum(s.clock);
        assert!(s.versions.is_empty());
    }
}
