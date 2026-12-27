// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Protocolo MESI de coerencia, uma linha de memoria e varios nucleos.

#[derive(Clone, Copy, PartialEq, Debug)]
pub enum State { Invalid, Shared, Exclusive, Modified }
use State::*;
pub struct Line { pub cpu: Vec<(State, i64)>, pub mem: i64, pub bus_reads: u64, pub invalidations: u64, pub writebacks: u64 }

impl Line {
    pub fn new(ncpu: usize, mem: i64) -> Self { Line { cpu: vec![(Invalid, 0); ncpu], mem, bus_reads: 0, invalidations: 0, writebacks: 0 } }
    /// Avisa as outras copias; o dono modificado grava na memoria. Devolve se havia copia.
    fn others(&mut self, c: usize, to: State) -> bool {
        let mut found = false;
        for (i, s) in self.cpu.iter_mut().enumerate() {
            if i == c || s.0 == Invalid { continue; }
            if s.0 == Modified { self.mem = s.1; self.writebacks += 1; }
            if to == Invalid { self.invalidations += 1; }
            s.0 = to;
            found = true;
        }
        found
    }
    pub fn read(&mut self, c: usize) -> i64 {
        if self.cpu[c].0 == Invalid {
            self.bus_reads += 1;
            let st = if self.others(c, Shared) { Shared } else { Exclusive };
            self.cpu[c] = (st, self.mem);
        }
        self.cpu[c].1
    }
    pub fn write(&mut self, c: usize, v: i64) {
        if matches!(self.cpu[c].0, Invalid | Shared) { // precisa da posse
            if self.cpu[c].0 == Invalid { self.bus_reads += 1; }
            self.others(c, Invalid);
        }
        self.cpu[c] = (Modified, v); // de E para M nao ha trafego
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn coherent() {
        let mut f = Line::new(2, 0);
        for i in 0..1000 { f.write(i & 1, i as i64); }
        assert_eq!(f.invalidations, 999); // falso compartilhamento
        let (mut l, mut last, mut s) = (Line::new(8, 0), 0, 1u32);
        for i in 0..20000 {
            s = s.wrapping_mul(1103515245).wrapping_add(12345);
            let c = (s >> 8) as usize % 8;
            if (s >> 16) % 3 == 0 { l.write(c, i); last = i; } else { assert_eq!(l.read(c), last); }
            let live: Vec<_> = l.cpu.iter().filter(|e| e.0 != Invalid).collect();
            assert!(live.iter().all(|e| e.1 == last) && (live.len() == 1 || live.iter().all(|e| e.0 == Shared)));
        }
    }
}
