// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Juncao por dispersao: tabela com o lado menor, percurso do outro. Se nao couber na memoria, particione os dois lados pelo hash.
use std::collections::HashMap;
use std::hash::Hash;

/// Chama emit(linha da esquerda, linha da direita) para cada par de chave igual. Chave None (nulo) nao casa, como em SQL.
pub fn hash_join<'a, L, R, K: Hash + Eq>(left: &'a [L], right: &'a [R], lkey: impl Fn(&'a L) -> Option<K>, rkey: impl Fn(&'a R) -> Option<K>, mut emit: impl FnMut(&'a L, &'a R)) {
    if left.len() <= right.len() {
        let mut t: HashMap<K, Vec<&'a L>> = HashMap::with_capacity(left.len());
        for l in left { if let Some(k) = lkey(l) { t.entry(k).or_default().push(l); } }
        for r in right { if let Some(v) = rkey(r).and_then(|k| t.get(&k)) { for &l in v { emit(l, r); } } }
    } else {
        hash_join(right, left, rkey, lkey, |r, l| emit(l, r));
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn matches_nested_loop() {
        let make = |n: usize, m: usize| (0..n).map(|i| (if i % 7 == 0 { None } else { Some(i * m % 20) }, i)).collect::<Vec<_>>();
        for (n, m) in [(0, 5), (5, 0), (100, 30), (30, 100)] {
            let (a, b) = (make(n, 3), make(m, 11));
            let (mut got, mut want) = (Vec::new(), Vec::new());
            hash_join(&a, &b, |x| x.0, |y| y.0, |x, y| got.push((x.1, y.1)));
            for x in &a { for y in &b { if x.0.is_some() && x.0 == y.0 { want.push((x.1, y.1)); } } }
            got.sort_unstable();
            want.sort_unstable();
            assert_eq!(got, want);
        }
    }
}
