// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Escalonador justo por tempo virtual: roda a tarefa que menos recebeu CPU em proporcao ao peso.
use std::collections::BTreeSet;

const UNIT: u64 = 1024; // peso normal
#[derive(Default)]
pub struct FairScheduler { queue: BTreeSet<(u64, usize)>, tasks: Vec<(u64, u64)>, min: u64 } // tasks: (tempo virtual, peso)

impl FairScheduler {
    /// Tarefa nova, pronta para rodar; weight > 0.
    pub fn add(&mut self, weight: u64) -> usize {
        self.tasks.push((self.min, weight));
        self.queue.insert((self.min, self.tasks.len() - 1));
        self.tasks.len() - 1
    }
    /// Tira da fila a proxima tarefa.
    pub fn pick(&mut self) -> Option<usize> {
        let (v, id) = self.queue.pop_first()?;
        self.min = self.min.max(v);
        Some(id)
    }
    /// Cobra o tempo usado; runnable = false: foi dormir (volta com wake).
    pub fn done(&mut self, id: usize, ns: u64, runnable: bool) {
        let t = &mut self.tasks[id];
        t.0 += ns * UNIT / t.1;
        if runnable { self.queue.insert((t.0, id)); }
    }
    /// Quem dormiu volta no minimo atual, sem credito acumulado.
    pub fn wake(&mut self, id: usize) {
        let t = &mut self.tasks[id];
        t.0 = t.0.max(self.min);
        self.queue.insert((t.0, id));
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn proportional_and_no_monopoly() {
        let mut s = FairScheduler::default();
        for w in [1024, 2048, 1024] { s.add(w); }
        let mut got = [0f64; 3];
        for _ in 0..40000 { let t = s.pick().unwrap(); got[t] += 1.0; s.done(t, 1000, true); }
        assert!((got[1] / got[0] - 2.0).abs() < 0.01 && (got[2] / got[0] - 1.0).abs() < 0.01);
        loop { let t = s.pick().unwrap(); s.done(t, 1000, t != 0); if t == 0 { break; } }
        for _ in 0..5000 { let t = s.pick().unwrap(); assert_ne!(t, 0); s.done(t, 1000, true); }
        s.wake(0);
        let first: Vec<usize> = (0..12).map(|_| { let t = s.pick().unwrap(); s.done(t, 1000, true); t }).collect();
        assert!(first.windows(4).all(|w| w != [0, 0, 0, 0]));
    }
}
