// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Arvore B em memoria: insercao com divisao preventiva, busca e intervalo. Sem remocao. (std tem BTreeMap.)

pub struct Node<K, V> { keys: Vec<K>, vals: Vec<V>, kids: Vec<Node<K, V>> } // kids vazio = folha

pub struct BTree<K, V> { t: usize, root: Node<K, V>, len: usize }

impl<K: Ord, V> Node<K, V> {
    fn new() -> Self { Node { keys: Vec::new(), vals: Vec::new(), kids: Vec::new() } }
    /// Divide o filho cheio `i`; a chave do meio sobe para este no.
    fn split(&mut self, i: usize, t: usize) {
        let y = &mut self.kids[i];
        let mut z = Node::new();
        z.keys = y.keys.split_off(t);
        z.vals = y.vals.split_off(t);
        if !y.kids.is_empty() { z.kids = y.kids.split_off(t); }
        let (k, v) = (y.keys.pop().unwrap(), y.vals.pop().unwrap());
        self.keys.insert(i, k);
        self.vals.insert(i, v);
        self.kids.insert(i + 1, z);
    }
    fn range<'a>(&'a self, lo: &K, hi: &K, f: &mut dyn FnMut(&'a K, &'a V)) {
        let start = self.keys.partition_point(|k| k < lo);
        for i in start..=self.keys.len() {
            if let Some(c) = self.kids.get(i) { c.range(lo, hi, f); }
            if i == self.keys.len() || self.keys[i] > *hi { return; }
            f(&self.keys[i], &self.vals[i]);
        }
    }
}

impl<K: Ord, V> BTree<K, V> {
    /// Cada no guarda de t-1 a 2t-1 chaves; t >= 2.
    pub fn new(t: usize) -> Self { assert!(t >= 2); BTree { t, root: Node::new(), len: 0 } }
    pub fn len(&self) -> usize { self.len }
    pub fn is_empty(&self) -> bool { self.len == 0 }
    pub fn get(&self, key: &K) -> Option<&V> {
        let mut x = &self.root;
        loop {
            match x.keys.binary_search(key) {
                Ok(i) => return Some(&x.vals[i]),
                Err(i) => x = x.kids.get(i)?,
            }
        }
    }
    pub fn insert(&mut self, key: K, val: V) {
        let (t, full) = (self.t, 2 * self.t - 1);
        if self.root.keys.len() == full {
            let old = std::mem::replace(&mut self.root, Node::new());
            self.root.kids.push(old);
            self.root.split(0, t);
        }
        let mut x = &mut self.root;
        loop {
            match x.keys.binary_search(&key) {
                Ok(i) => { x.vals[i] = val; return; }
                Err(i) if x.kids.is_empty() => {
                    x.keys.insert(i, key);
                    x.vals.insert(i, val);
                    self.len += 1;
                    return;
                }
                Err(mut i) => {
                    if x.kids[i].keys.len() == full {
                        x.split(i, t);
                        match key.cmp(&x.keys[i]) {
                            std::cmp::Ordering::Equal => { x.vals[i] = val; return; }
                            std::cmp::Ordering::Greater => i += 1,
                            std::cmp::Ordering::Less => {}
                        }
                    }
                    x = &mut x.kids[i];
                }
            }
        }
    }
    /// Visita lo <= chave <= hi em ordem.
    pub fn range<'a>(&'a self, lo: &K, hi: &K, mut f: impl FnMut(&'a K, &'a V)) { self.root.range(lo, hi, &mut f); }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn works() {
        for t in [2, 3, 16] {
            let (mut b, n) = (BTree::new(t), 3001i64);
            for i in 0..n { b.insert(i * 7919 % n, 0); }
            for i in 0..n { b.insert(i, i * 3); }
            assert_eq!(b.len(), n as usize);
            assert!((0..n).all(|i| b.get(&i) == Some(&(i * 3))) && b.get(&n).is_none());
            let mut v = Vec::new();
            b.range(&100, &900, |k, _| v.push(*k));
            assert_eq!(v, (100..=900).collect::<Vec<_>>());
        }
    }
}
