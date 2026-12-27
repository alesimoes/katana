// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Skip list: mapa ordenado com niveis sorteados (probabilidade 1/4). Nos num vetor, ligados por indice: sem unsafe.

const MAX: usize = 16;
const NIL: usize = usize::MAX;
struct Node<K, V> { kv: Option<(K, V)>, next: Vec<usize> } // kv None = cabeca ou posicao livre

pub struct SkipList<K, V> { nodes: Vec<Node<K, V>>, free: Vec<usize>, rng: u64, len: usize }

impl<K: Ord, V> SkipList<K, V> {
    pub fn new(seed: u64) -> Self { SkipList { nodes: vec![Node { kv: None, next: vec![NIL; MAX] }], free: Vec::new(), rng: seed | 1, len: 0 } }
    pub fn len(&self) -> usize { self.len }
    pub fn is_empty(&self) -> bool { self.len == 0 }
    fn key(&self, i: usize) -> &K { &self.nodes[i].kv.as_ref().unwrap().0 }
    /// prev[l] = ultimo no do nivel l com chave < k; e o no com a chave, se existe.
    fn seek(&self, k: &K) -> ([usize; MAX], Option<usize>) {
        let (mut prev, mut x) = ([0; MAX], 0);
        for l in (0..MAX).rev() {
            loop {
                let n = self.nodes[x].next[l];
                if n == NIL || self.key(n) >= k { break; }
                x = n;
            }
            prev[l] = x;
        }
        let n = self.nodes[x].next[0];
        (prev, if n != NIL && self.key(n) == k { Some(n) } else { None })
    }
    pub fn get(&self, k: &K) -> Option<&V> { self.seek(k).1.map(|i| &self.nodes[i].kv.as_ref().unwrap().1) }
    pub fn insert(&mut self, k: K, v: V) {
        let (prev, hit) = self.seek(&k);
        if let Some(i) = hit { self.nodes[i].kv = Some((k, v)); return; }
        self.rng ^= self.rng << 13; self.rng ^= self.rng >> 7; self.rng ^= self.rng << 17;
        let lv = (1 + (self.rng >> 8).trailing_zeros() as usize / 2).min(MAX); // pares de zeros: probabilidade 1/4 por nivel
        let next: Vec<usize> = (0..lv).map(|l| self.nodes[prev[l]].next[l]).collect();
        let node = Node { kv: Some((k, v)), next };
        let i = match self.free.pop() { Some(i) => { self.nodes[i] = node; i } None => { self.nodes.push(node); self.nodes.len() - 1 } };
        for l in 0..lv { self.nodes[prev[l]].next[l] = i; }
        self.len += 1;
    }
    pub fn remove(&mut self, k: &K) -> Option<V> {
        let (prev, hit) = self.seek(k);
        let i = hit?;
        let next = std::mem::take(&mut self.nodes[i].next);
        for (l, n) in next.into_iter().enumerate() { self.nodes[prev[l]].next[l] = n; }
        self.free.push(i);
        self.len -= 1;
        self.nodes[i].kv.take().map(|e| e.1)
    }
    /// Pares em ordem.
    pub fn iter(&self) -> impl Iterator<Item = (&K, &V)> + '_ {
        let mut x = self.nodes[0].next[0];
        std::iter::from_fn(move || {
            if x == NIL { return None; }
            let n = &self.nodes[x];
            x = n.next[0];
            n.kv.as_ref().map(|e| (&e.0, &e.1))
        })
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn matches_btreemap() {
        let (mut s, mut m, mut r) = (SkipList::new(42), std::collections::BTreeMap::new(), 5u32);
        for i in 0..30000 {
            r = r.wrapping_mul(1103515245).wrapping_add(12345);
            let k = (r >> 8) % 1000;
            if (r >> 24) & 1 == 1 { s.insert(k, i); m.insert(k, i); } else { assert_eq!(s.remove(&k), m.remove(&k)); }
        }
        assert_eq!(s.len(), m.len());
        assert!(s.iter().eq(m.iter()));
        assert!((0..1000).all(|k| s.get(&k) == m.get(&k)));
    }
}
