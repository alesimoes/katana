// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Simulador de cache associativa por conjuntos com LRU e gravacao adiada (write-back).

pub struct CacheSim { line: u64, ways: usize, sets: Vec<Vec<(u64, bool)>>, pub hits: u64, pub misses: u64, pub writebacks: u64 } // conjunto: (etiqueta, suja), a mais usada no fim

impl CacheSim {
    pub fn new(size: u64, ways: usize, line: u64) -> Self { CacheSim { line, ways, sets: vec![Vec::new(); (size / (ways as u64 * line)) as usize], hits: 0, misses: 0, writebacks: 0 } }
    /// true = acerto.
    pub fn access(&mut self, addr: u64, write: bool) -> bool {
        let (n, line) = (self.sets.len() as u64, addr / self.line);
        let (tag, s) = (line / n, &mut self.sets[(line % n) as usize]);
        let at = s.iter().position(|e| e.0 == tag);
        let dirty = match at { Some(i) => s.remove(i).1, None => false };
        if at.is_some() { self.hits += 1; } else {
            self.misses += 1;
            if s.len() == self.ways && s.remove(0).1 { self.writebacks += 1; }
        }
        s.push((tag, dirty || write));
        at.is_some()
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn capacity_and_conflict() {
        let mut c = CacheSim::new(32768, 8, 64);
        for a in (0..32768).step_by(4) { c.access(a, false); }
        assert_eq!((c.misses, c.hits), (512, 8192 - 512));
        assert!((0..512).all(|i| c.access(i * 64, true)) && (512..1024).all(|i| !c.access(i * 64, false)));
        assert_eq!(c.writebacks, 512);
        for (n, hits) in [(9, 0), (8, 72)] { // 9 linhas no mesmo conjunto de 8 vias: LRU erra sempre
            let mut c = CacheSim::new(32768, 8, 64);
            for _ in 0..10 { for i in 0..n { c.access(i * 4096, false); } }
            assert_eq!(c.hits, hits);
        }
    }
}
