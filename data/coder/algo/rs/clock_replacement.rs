// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Troca de paginas CLOCK (segunda chance): aproxima LRU com 1 bit por quadro.
use std::collections::HashMap;

#[derive(Clone, Default)]
pub struct Frame { page: Option<u64>, used: bool, pub dirty: bool, pub pins: u32 }
pub struct Clock { pub frames: Vec<Frame>, map: HashMap<u64, usize>, hand: usize }
#[derive(Debug, PartialEq)]
pub enum Access { Hit(usize), Miss { frame: usize, write_back: Option<u64> } } // write_back: pagina suja a gravar antes de reusar o quadro

impl Clock {
    pub fn new(n: usize) -> Self { Clock { frames: vec![Frame::default(); n], map: HashMap::new(), hand: 0 } }
    /// None = todos os quadros estao fixados.
    pub fn get(&mut self, page: u64) -> Option<Access> {
        if let Some(&f) = self.map.get(&page) { self.frames[f].used = true; return Some(Access::Hit(f)); }
        for _ in 0..2 * self.frames.len() + 1 {
            let i = self.hand;
            self.hand = (i + 1) % self.frames.len();
            let f = &mut self.frames[i];
            if f.pins > 0 { continue; }
            if f.used { f.used = false; continue; } // segunda chance
            let old = f.page.replace(page);
            let write_back = if f.dirty { old } else { None };
            f.used = true;
            f.dirty = false;
            if let Some(p) = old { self.map.remove(&p); }
            self.map.insert(page, i);
            return Some(Access::Miss { frame: i, write_back });
        }
        None
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn second_chance() {
        let mut c = Clock::new(3);
        for p in 1..=3 { assert!(matches!(c.get(p), Some(Access::Miss { .. }))); }
        assert_eq!(c.get(2), Some(Access::Hit(1)));
        assert_eq!(c.get(4), Some(Access::Miss { frame: 0, write_back: None }));
        c.get(2);
        assert_eq!(c.get(5), Some(Access::Miss { frame: 2, write_back: None })); // 2 foi usada: fica
        c.frames[0].dirty = true;
        for f in &mut c.frames { f.pins = 1; }
        assert_eq!(c.get(6), None);
        c.frames[0].pins = 0;
        assert_eq!(c.get(6), Some(Access::Miss { frame: 0, write_back: Some(4) }));
    }
}
