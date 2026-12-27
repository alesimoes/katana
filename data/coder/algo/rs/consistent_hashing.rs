// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Hash consistente com nos virtuais: ao entrar ou sair um servidor, so cerca de 1/n das chaves muda de lugar.
use std::collections::BTreeMap;

/// Estavel entre execucoes e versoes (o DefaultHasher da std nao promete isso).
fn hash(s: &str) -> u64 {
    let mut h = s.bytes().fold(1469598103934665603u64, |h, b| (h ^ b as u64).wrapping_mul(1099511628211));
    h ^= h >> 33; h = h.wrapping_mul(0xff51afd7ed558ccd);
    h ^= h >> 33; h = h.wrapping_mul(0xc4ceb9fe1a85ec53);
    h ^ h >> 33
}
pub struct Ring { points: BTreeMap<u64, String>, virt: u32 }

impl Ring {
    /// virt = pontos por servidor (128 e um bom comeco).
    pub fn new(virt: u32) -> Self { Ring { points: BTreeMap::new(), virt } }
    pub fn add(&mut self, node: &str) { for i in 0..self.virt { self.points.insert(hash(&format!("{node}#{i}")), node.to_string()); } }
    pub fn remove(&mut self, node: &str) { self.points.retain(|_, n| n != node); }
    /// Ate `want` servidores distintos: o primeiro e o dono, os outros sao replicas.
    pub fn lookup(&self, key: &str, want: usize) -> Vec<&str> {
        let (h, mut out) = (hash(key), Vec::new());
        for n in self.points.range(h..).chain(self.points.range(..h)).map(|e| e.1.as_str()) {
            if out.len() == want { break; }
            if !out.contains(&n) { out.push(n); }
        }
        out
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn few_keys_move() {
        let mut r = Ring::new(128);
        assert!(r.lookup("x", 1).is_empty());
        for i in 0..10 { r.add(&format!("s{i}")); }
        let keys: Vec<String> = (0..5000).map(|i| format!("k{i}")).collect();
        let own: Vec<String> = keys.iter().map(|k| r.lookup(k, 1)[0].to_string()).collect();
        r.add("novo");
        let moved = keys.iter().zip(&own).filter(|(k, o)| { let n = r.lookup(k, 1)[0]; assert!(n == o.as_str() || n == "novo"); n == "novo" }).count();
        assert!(moved > 200 && moved < 800);
        r.remove("novo");
        assert!(keys.iter().zip(&own).all(|(k, o)| r.lookup(k, 3).len() == 3 && r.lookup(k, 1)[0] == o.as_str()));
    }
}
