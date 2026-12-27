// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Fila circular sem trava de um produtor e um consumidor. As duas pontas sao tipos separados que nao se clonam: o compilador
//! garante que so uma thread usa cada uma. N = potencia de 2.
use std::cell::UnsafeCell;
use std::mem::MaybeUninit;
use std::sync::atomic::{AtomicUsize, Ordering::*};
use std::sync::Arc;

#[repr(align(64))]
struct Pad(AtomicUsize); // linhas de cache separadas: sem falso compartilhamento
struct Ring<T, const N: usize> { head: Pad, tail: Pad, buf: [UnsafeCell<MaybeUninit<T>>; N] }
// SAFETY: cada posicao e acessada por uma ponta de cada vez, com release/acquire em head e tail.
unsafe impl<T: Send, const N: usize> Sync for Ring<T, N> {}

pub struct Producer<T, const N: usize>(Arc<Ring<T, N>>);
pub struct Consumer<T, const N: usize>(Arc<Ring<T, N>>);

pub fn ring<T, const N: usize>() -> (Producer<T, N>, Consumer<T, N>) {
    assert!(N.is_power_of_two());
    let r = Arc::new(Ring { head: Pad(AtomicUsize::new(0)), tail: Pad(AtomicUsize::new(0)), buf: std::array::from_fn(|_| UnsafeCell::new(MaybeUninit::uninit())) });
    (Producer(r.clone()), Consumer(r))
}
impl<T, const N: usize> Producer<T, N> {
    /// Devolve o valor se a fila esta cheia.
    pub fn push(&mut self, v: T) -> Result<(), T> {
        let r = &*self.0;
        let t = r.tail.0.load(Relaxed);
        if t.wrapping_sub(r.head.0.load(Acquire)) == N { return Err(v); }
        // SAFETY: posicao livre; o consumidor so a le depois do store abaixo.
        unsafe { (*r.buf[t % N].get()).write(v); }
        r.tail.0.store(t.wrapping_add(1), Release);
        Ok(())
    }
}
impl<T, const N: usize> Consumer<T, N> {
    pub fn pop(&mut self) -> Option<T> {
        let r = &*self.0;
        let h = r.head.0.load(Relaxed);
        if h == r.tail.0.load(Acquire) { return None; }
        // SAFETY: posicao publicada pelo produtor e ainda nao lida.
        let v = unsafe { (*r.buf[h % N].get()).assume_init_read() };
        r.head.0.store(h.wrapping_add(1), Release);
        Some(v)
    }
}
impl<T, const N: usize> Drop for Ring<T, N> {
    fn drop(&mut self) {
        let (mut h, t) = (*self.head.0.get_mut(), *self.tail.0.get_mut());
        while h != t {
            // SAFETY: acesso exclusivo; [head, tail) esta preenchido.
            unsafe { self.buf[h % N].get_mut().assume_init_drop(); }
            h = h.wrapping_add(1);
        }
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn keeps_order() {
        let (mut p, mut c) = ring::<String, 8>();
        assert!(c.pop().is_none());
        for i in 0..8 { p.push(i.to_string()).unwrap(); }
        assert_eq!(p.push("x".into()), Err("x".to_string()));
        for i in 0..8 { assert_eq!(c.pop(), Some(i.to_string())); }
        let t = std::thread::spawn(move || for i in 0..100000 { let mut v = i.to_string(); while let Err(b) = p.push(v) { v = b; std::thread::yield_now(); } });
        for i in 0..100000 { loop { if let Some(v) = c.pop() { assert_eq!(v, i.to_string()); break; } std::thread::yield_now(); } }
        t.join().unwrap();
    }
}
