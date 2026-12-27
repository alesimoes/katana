// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Trava MCS: fila de espera em que cada thread gira na sua propria linha de cache; ordem de chegada garantida.
use std::cell::UnsafeCell;
use std::ops::{Deref, DerefMut};
use std::ptr::{null_mut, NonNull};
use std::sync::atomic::{AtomicBool, AtomicPtr, Ordering::*};

#[repr(align(64))]
struct Node { next: AtomicPtr<Node>, wait: AtomicBool }
pub struct McsLock<T> { tail: AtomicPtr<Node>, data: UnsafeCell<T> }
// SAFETY: a trava garante acesso exclusivo a data.
unsafe impl<T: Send> Sync for McsLock<T> {}
pub struct Guard<'a, T> { lock: &'a McsLock<T>, node: NonNull<Node> } // NonNull: a guarda nao muda de thread

impl<T> McsLock<T> {
    pub fn new(v: T) -> Self { McsLock { tail: AtomicPtr::new(null_mut()), data: UnsafeCell::new(v) } }
    pub fn lock(&self) -> Guard<'_, T> {
        let me = Box::into_raw(Box::new(Node { next: AtomicPtr::new(null_mut()), wait: AtomicBool::new(true) }));
        let prev = self.tail.swap(me, AcqRel);
        if !prev.is_null() {
            // SAFETY: prev so e liberado depois de ver este no em next e soltar wait.
            unsafe { (*prev).next.store(me, Release); while (*me).wait.load(Acquire) { std::thread::yield_now(); } }
        }
        // SAFETY: Box::into_raw nunca devolve nulo.
        Guard { lock: self, node: unsafe { NonNull::new_unchecked(me) } }
    }
}
impl<T> Drop for Guard<'_, T> {
    fn drop(&mut self) {
        let me = self.node.as_ptr();
        // SAFETY: o no e desta guarda; o sucessor so e tocado enquanto espera; depois de avisa-lo ninguem mais usa este no.
        unsafe {
            if (*me).next.load(Acquire).is_null() && self.lock.tail.compare_exchange(me, null_mut(), Release, Relaxed).is_ok() { drop(Box::from_raw(me)); return; }
            while (*me).next.load(Acquire).is_null() { std::thread::yield_now(); } // alguem entrou e ainda vai se ligar
            (*(*me).next.load(Acquire)).wait.store(false, Release);
            drop(Box::from_raw(me));
        }
    }
}
// SAFETY (as duas): a guarda existe, entao a trava e desta thread.
impl<T> Deref for Guard<'_, T> { type Target = T; fn deref(&self) -> &T { unsafe { &*self.lock.data.get() } } }
impl<T> DerefMut for Guard<'_, T> { fn deref_mut(&mut self) -> &mut T { unsafe { &mut *self.lock.data.get() } } }

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn counts() {
        let l = McsLock::new(0u64);
        std::thread::scope(|s| for _ in 0..4 { s.spawn(|| for _ in 0..20000 { *l.lock() += 1; }); });
        assert_eq!(*l.lock(), 80000);
    }
}
