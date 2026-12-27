// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Deque de roubo de trabalho (Chase e Lev, ordem de memoria de Le e outros). Capacidade fixa, itens u64 em atomicos: sem unsafe.
//! Worker nao se clona: so uma thread e a dona. Stealer pode ser clonado.
use std::sync::atomic::{AtomicI64, AtomicU64, Ordering::*};
use std::sync::Arc;

#[repr(align(64))]
struct Pad(AtomicI64);
struct Inner { top: Pad, bottom: Pad, buf: Vec<AtomicU64> }
pub struct Worker(Arc<Inner>);
#[derive(Clone)]
pub struct Stealer(Arc<Inner>);
#[derive(Debug, PartialEq)]
pub enum Steal { Item(u64), Empty, Retry }

/// cap = potencia de 2.
pub fn deque(cap: usize) -> (Worker, Stealer) {
    assert!(cap.is_power_of_two());
    let i = Arc::new(Inner { top: Pad(AtomicI64::new(0)), bottom: Pad(AtomicI64::new(0)), buf: (0..cap).map(|_| AtomicU64::new(0)).collect() });
    (Worker(i.clone()), Stealer(i))
}
impl Inner { fn slot(&self, i: i64) -> &AtomicU64 { &self.buf[i as usize & (self.buf.len() - 1)] } }
impl Worker {
    /// false = cheio.
    pub fn push(&mut self, v: u64) -> bool {
        let q = &*self.0;
        let b = q.bottom.0.load(Relaxed);
        if b - q.top.0.load(Acquire) >= q.buf.len() as i64 { return false; }
        q.slot(b).store(v, Relaxed);
        q.bottom.0.store(b + 1, Release);
        true
    }
    /// O item mais novo.
    pub fn pop(&mut self) -> Option<u64> {
        let q = &*self.0;
        let b = q.bottom.0.load(Relaxed) - 1;
        q.bottom.0.store(b, SeqCst);
        let t = q.top.0.load(SeqCst); // a ordem total entre estas duas linhas e essencial
        if t < b { return Some(q.slot(b).load(Relaxed)); }
        let v = if t == b && q.top.0.compare_exchange(t, t + 1, SeqCst, Relaxed).is_ok() { Some(q.slot(b).load(Relaxed)) } else { None }; // ultimo item: disputa
        q.bottom.0.store(b + 1, Relaxed);
        v
    }
}
impl Stealer {
    /// O item mais antigo.
    pub fn steal(&self) -> Steal {
        let q = &*self.0;
        let t = q.top.0.load(SeqCst);
        if t >= q.bottom.0.load(SeqCst) { return Steal::Empty; }
        let v = q.slot(t).load(Relaxed);
        if q.top.0.compare_exchange(t, t + 1, SeqCst, Relaxed).is_ok() { Steal::Item(v) } else { Steal::Retry }
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn each_item_once() {
        let (mut w, s) = deque(256);
        assert!(w.pop().is_none() && s.steal() == Steal::Empty);
        let done = Arc::new(AtomicU64::new(0));
        let hs: Vec<_> = (0..3).map(|_| {
            let (s, done) = (s.clone(), done.clone());
            std::thread::spawn(move || { let mut v = Vec::new(); loop { let end = done.load(SeqCst) == 1; match s.steal() { Steal::Item(x) => v.push(x), Steal::Empty if end => return v, _ => std::thread::yield_now() } } })
        }).collect();
        let mut got = Vec::new();
        for i in 0..50000 { while !w.push(i) { got.extend(w.pop()); } if i % 3 == 0 { got.extend(w.pop()); } }
        done.store(1, SeqCst);
        for h in hs { got.extend(h.join().unwrap()); }
        got.sort_unstable();
        assert!(got.into_iter().eq(0..50000));
    }
}
