// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Pilha de Treiber sobre um conjunto fixo de nos. O topo junta indice (32 bits) e contador (32 bits), que muda a cada troca e
//! evita o problema ABA. Guarda u64 em atomicos: sem unsafe. Para nos alocados, use recuperacao por epocas ou hazard pointers.
use std::sync::atomic::{AtomicU32, AtomicU64, Ordering::*};

struct Node { next: AtomicU32, val: AtomicU64 }
pub struct Treiber { top: AtomicU64, spare: AtomicU64, node: Vec<Node> } // indice 0 = vazio

impl Treiber {
    pub fn new(cap: u32) -> Self {
        let s = Treiber { top: AtomicU64::new(0), spare: AtomicU64::new(0), node: (0..=cap).map(|_| Node { next: AtomicU32::new(0), val: AtomicU64::new(0) }).collect() };
        for i in 1..=cap { s.link(&s.spare, i); }
        s
    }
    fn tag(old: u64, i: u32) -> u64 { ((old >> 32).wrapping_add(1) << 32) | i as u64 }
    fn link(&self, top: &AtomicU64, i: u32) {
        let mut old = top.load(Relaxed);
        loop {
            self.node[i as usize].next.store(old as u32, Relaxed);
            match top.compare_exchange_weak(old, Self::tag(old, i), Release, Relaxed) { Ok(_) => return, Err(x) => old = x }
        }
    }
    fn unlink(&self, top: &AtomicU64) -> Option<u32> {
        let mut old = top.load(Acquire);
        while old as u32 != 0 {
            let next = self.node[old as u32 as usize].next.load(Relaxed);
            match top.compare_exchange_weak(old, Self::tag(old, next), AcqRel, Acquire) { Ok(_) => return Some(old as u32), Err(x) => old = x }
        }
        None
    }
    /// false = sem nos livres.
    pub fn push(&self, v: u64) -> bool {
        let Some(i) = self.unlink(&self.spare) else { return false };
        self.node[i as usize].val.store(v, Relaxed);
        self.link(&self.top, i);
        true
    }
    pub fn pop(&self) -> Option<u64> {
        let i = self.unlink(&self.top)?;
        let v = self.node[i as usize].val.load(Relaxed);
        self.link(&self.spare, i);
        Some(v)
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn conserves_items() {
        let s = Treiber::new(64);
        assert!(s.pop().is_none() && (0..64).all(|i| s.push(i)) && !s.push(0));
        assert!((0..64).rev().all(|i| s.pop() == Some(i)));
        let sum = AtomicU64::new(0);
        std::thread::scope(|t| for k in 1..=4u64 {
            let (s, sum) = (&s, &sum);
            t.spawn(move || for i in 1..=20000 {
                while !s.push(i * k) { std::thread::yield_now(); }
                sum.fetch_add(i * k, SeqCst);
                if let Some(v) = s.pop() { sum.fetch_sub(v, SeqCst); }
            });
        });
        while let Some(v) = s.pop() { sum.fetch_sub(v, SeqCst); }
        assert_eq!(sum.load(SeqCst), 0);
    }
}
