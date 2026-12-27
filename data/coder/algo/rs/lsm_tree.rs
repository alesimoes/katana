// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Arvore LSM em memoria: tabela mutavel + sequencias ordenadas imutaveis; None = marca de remocao.
use std::collections::BTreeMap;

pub struct Lsm<K, V> { mem: BTreeMap<K, Option<V>>, runs: Vec<Vec<(K, Option<V>)>>, mem_max: usize, runs_max: usize } // runs: a ultima e a mais nova

impl<K: Ord + Clone, V: Clone> Lsm<K, V> {
    pub fn new(mem_max: usize, runs_max: usize) -> Self { Lsm { mem: BTreeMap::new(), runs: Vec::new(), mem_max, runs_max } }
    fn write(&mut self, k: K, v: Option<V>) {
        self.mem.insert(k, v);
        if self.mem.len() >= self.mem_max { self.flush(); }
    }
    pub fn put(&mut self, k: K, v: V) { self.write(k, Some(v)); }
    pub fn delete(&mut self, k: K) { self.write(k, None); }
    pub fn get(&self, k: &K) -> Option<&V> {
        if let Some(v) = self.mem.get(k) { return v.as_ref(); }
        for run in self.runs.iter().rev() { // do mais novo para o mais antigo
            if let Ok(i) = run.binary_search_by(|e| e.0.cmp(k)) { return run[i].1.as_ref(); }
        }
        None
    }
    pub fn flush(&mut self) {
        if !self.mem.is_empty() { self.runs.push(std::mem::take(&mut self.mem).into_iter().collect()); }
        if self.runs.len() > self.runs_max { self.compact(); }
    }
    /// Funde tudo; como inclui a base, as marcas de remocao podem sair.
    pub fn compact(&mut self) {
        let mut all = BTreeMap::new();
        for run in self.runs.drain(..) { all.extend(run); } // a mais nova por ultimo: ela vence
        self.runs.push(all.into_iter().filter(|e| e.1.is_some()).collect());
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn matches_map() {
        let (mut t, mut m, mut s) = (Lsm::new(256, 4), BTreeMap::new(), 1u32);
        for i in 0..30000u32 {
            s = s.wrapping_mul(1103515245).wrapping_add(12345);
            let k = (s >> 8) % 3000;
            if (s >> 24) % 4 == 0 { t.delete(k); m.remove(&k); } else { t.put(k, i); m.insert(k, i); }
        }
        assert!((0..3000).all(|k| t.get(&k) == m.get(&k)));
        t.flush(); t.compact();
        assert!((0..3000).all(|k| t.get(&k) == m.get(&k)));
    }
}
