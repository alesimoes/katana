// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Fila limitada de varios produtores e consumidores (Vyukov): cada posicao tem um numero de sequencia que diz de quem e a vez.
use std::cell::UnsafeCell;
use std::mem::MaybeUninit;
use std::sync::atomic::{AtomicUsize, Ordering::*};

struct Cell<T> { seq: AtomicUsize, val: UnsafeCell<MaybeUninit<T>> }
#[repr(align(64))]
struct Pad(AtomicUsize);
pub struct Mpmc<T> { buf: Box<[Cell<T>]>, mask: usize, tail: Pad, head: Pad }
// SAFETY: a sequencia da a uma unica thread por vez o acesso a cada posicao.
unsafe impl<T: Send> Sync for Mpmc<T> {}
unsafe impl<T: Send> Send for Mpmc<T> {}

impl<T> Mpmc<T> {
    /// cap = potencia de 2, no minimo 2.
    pub fn new(cap: usize) -> Self {
        assert!(cap >= 2 && cap.is_power_of_two());
        Mpmc { buf: (0..cap).map(|i| Cell { seq: AtomicUsize::new(i), val: UnsafeCell::new(MaybeUninit::uninit()) }).collect(), mask: cap - 1, tail: Pad(AtomicUsize::new(0)), head: Pad(AtomicUsize::new(0)) }
    }
    pub fn push(&self, v: T) -> Result<(), T> {
        let mut p = self.tail.0.load(Relaxed);
        loop {
            let c = &self.buf[p & self.mask];
            let d = c.seq.load(Acquire).wrapping_sub(p) as isize;
            if d < 0 { return Err(v); } // cheia
            if d > 0 { p = self.tail.0.load(Relaxed); continue; }
            match self.tail.0.compare_exchange_weak(p, p.wrapping_add(1), Relaxed, Relaxed) {
                Ok(_) => {
                    // SAFETY: a troca reservou esta posicao para esta thread.
                    unsafe { (*c.val.get()).write(v); }
                    c.seq.store(p.wrapping_add(1), Release);
                    return Ok(());
                }
                Err(x) => p = x,
            }
        }
    }
    pub fn pop(&self) -> Option<T> {
        let mut p = self.head.0.load(Relaxed);
        loop {
            let c = &self.buf[p & self.mask];
            let d = c.seq.load(Acquire).wrapping_sub(p.wrapping_add(1)) as isize;
            if d < 0 { return None; } // vazia
            if d > 0 { p = self.head.0.load(Relaxed); continue; }
            match self.head.0.compare_exchange_weak(p, p.wrapping_add(1), Relaxed, Relaxed) {
                Ok(_) => {
                    // SAFETY: preenchida pelo produtor (acquire em seq) e reservada por esta thread.
                    let v = unsafe { (*c.val.get()).assume_init_read() };
                    c.seq.store(p.wrapping_add(self.mask + 1), Release);
                    return Some(v);
                }
                Err(x) => p = x,
            }
        }
    }
}
impl<T> Drop for Mpmc<T> { fn drop(&mut self) { while self.pop().is_some() {} } }

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn each_item_once() {
        let q = Mpmc::new(16);
        for i in 0..16 { q.push(i).unwrap(); }
        assert_eq!(q.push(99), Err(99));
        assert!((0..16).all(|i| q.pop() == Some(i)) && q.pop().is_none());
        let (n, left) = (20000usize, AtomicUsize::new(40000));
        let mut got = std::thread::scope(|s| {
            for k in 0..2 { let q = &q; s.spawn(move || for i in 0..n { while q.push(k * n + i).is_err() { std::thread::yield_now(); } }); }
            let hs: Vec<_> = (0..2).map(|_| s.spawn(|| { let mut v = Vec::new(); while left.load(SeqCst) > 0 { match q.pop() { Some(x) => { v.push(x); left.fetch_sub(1, SeqCst); } None => std::thread::yield_now() } } v })).collect();
            hs.into_iter().flat_map(|h| h.join().unwrap()).collect::<Vec<_>>()
        });
        got.sort_unstable();
        assert!(got.into_iter().eq(0..2 * n));
    }
}
