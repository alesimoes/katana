// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Seqlock: leitores nao bloqueiam o escritor e repetem se houve escrita no meio. Palavras u64 em atomicos: sem corrida de dados e
//! sem unsafe. `write` exige &mut no Writer: um escritor por vez.
use std::sync::atomic::{AtomicU64, Ordering::*};
use std::sync::Arc;

struct Inner<const N: usize> { seq: AtomicU64, w: [AtomicU64; N] }
pub struct Writer<const N: usize>(Arc<Inner<N>>);
#[derive(Clone)]
pub struct Reader<const N: usize>(Arc<Inner<N>>);

pub fn seqlock<const N: usize>(v: [u64; N]) -> (Writer<N>, Reader<N>) {
    let i = Arc::new(Inner { seq: AtomicU64::new(0), w: v.map(AtomicU64::new) });
    (Writer(i.clone()), Reader(i))
}
impl<const N: usize> Writer<N> {
    pub fn write(&mut self, v: [u64; N]) {
        let q = self.0.seq.load(Relaxed);
        self.0.seq.store(q + 1, Relaxed); // impar = escrita em andamento
        for (a, x) in self.0.w.iter().zip(v) { a.store(x, Release); } // nenhum dado aparece antes do impar
        self.0.seq.store(q + 2, Release);
    }
}
impl<const N: usize> Reader<N> {
    pub fn read(&self) -> [u64; N] {
        loop {
            let a = self.0.seq.load(Acquire);
            if a & 1 == 0 {
                let v = std::array::from_fn(|i| self.0.w[i].load(Acquire)); // a releitura de seq vem depois
                if self.0.seq.load(Relaxed) == a { return v; }
            }
            std::hint::spin_loop();
        }
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn never_torn() {
        let (mut w, r) = seqlock([0, 0, 0]);
        let hs: Vec<_> = (0..2).map(|_| { let r = r.clone(); std::thread::spawn(move || loop { let [a, b, c] = r.read(); assert!(b == 2 * a && c == 3 * a); if a == 100000 { return; } }) }).collect();
        for i in 1..=100000 { w.write([i, 2 * i, 3 * i]); }
        for h in hs { h.join().unwrap(); }
    }
}
