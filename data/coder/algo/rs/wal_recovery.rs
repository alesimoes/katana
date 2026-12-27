// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Recuperacao por registro previo (WAL), ARIES resumido: repete a historia pelo LSN e desfaz quem nao terminou, com compensacoes.
//! Regras do disco: o registro antes da pagina que ele descreve; o commit so vale com o registro gravado (fsync).
use std::collections::BTreeSet;

#[derive(Clone, Copy, Debug)]
pub enum Rec {
    Write { txn: u32, page: usize, old: i64, new: i64 },
    Undo { txn: u32, page: usize, new: i64, of: usize }, // compensacao da escrita de LSN `of`
    Commit(u32),
    Abort(u32), // desfeita por completo
}
#[derive(Clone, Default)]
pub struct Db { pub log: Vec<Rec>, pub pages: Vec<(i64, usize)> } // LSN = indice + 1; pagina = (valor, ultimo LSN aplicado)

impl Db {
    pub fn new(pages: usize) -> Self { Db { log: Vec::new(), pages: vec![(0, 0); pages] } }
    fn apply(&mut self, r: Rec, page: usize, v: i64) { self.log.push(r); self.pages[page] = (v, self.log.len()); }
    pub fn write(&mut self, txn: u32, page: usize, new: i64) { let old = self.pages[page].0; self.apply(Rec::Write { txn, page, old, new }, page, new); }
    pub fn commit(&mut self, txn: u32) { self.log.push(Rec::Commit(txn)); } // aqui: fsync do registro
    pub fn abort(&mut self, txn: u32) { self.undo(&BTreeSet::from([txn])); }
    fn undo(&mut self, losers: &BTreeSet<u32>) {
        let done: BTreeSet<usize> = self.log.iter().filter_map(|r| if let Rec::Undo { of, .. } = r { Some(*of) } else { None }).collect();
        for i in (0..self.log.len()).rev() {
            if let Rec::Write { txn, page, old, .. } = self.log[i] {
                if losers.contains(&txn) && !done.contains(&(i + 1)) { self.apply(Rec::Undo { txn, page, new: old, of: i + 1 }, page, old); }
            }
        }
        self.log.extend(losers.iter().map(|&t| Rec::Abort(t)));
    }
    /// Chame ao abrir, com o registro e as paginas que estavam em disco. Repetir nao muda nada.
    pub fn recover(&mut self) {
        let mut losers = BTreeSet::new();
        for (i, r) in self.log.iter().enumerate() {
            let (txn, page, new) = match *r {
                Rec::Commit(t) | Rec::Abort(t) => { losers.remove(&t); continue; }
                Rec::Write { txn, page, new, .. } | Rec::Undo { txn, page, new, .. } => (txn, page, new),
            };
            losers.insert(txn);
            if self.pages[page].1 < i + 1 { self.pages[page] = (new, i + 1); }
        }
        self.undo(&losers);
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn committed_stays_and_open_is_undone() {
        let mut d = Db::new(3);
        d.write(1, 0, 10); d.commit(1);
        d.write(2, 0, 20); d.write(2, 1, 21);
        d.write(3, 2, 30); d.abort(3);
        for dirty in 0..8 { // qualquer combinacao de paginas ja gravadas em disco
            let mut disk = Db { log: d.log.clone(), pages: (0..3).map(|p| if dirty >> p & 1 == 1 { d.pages[p] } else { (0, 0) }).collect() };
            for cut in 0..2 {
                disk.recover();
                assert_eq!(disk.pages.iter().map(|p| p.0).collect::<Vec<_>>(), [10, 0, 0]);
                if cut == 0 { disk.log.pop(); disk.pages = vec![(0, 0); 3]; } // queda antes de gravar o fim da recuperacao
            }
            let n = disk.log.len();
            disk.recover();
            assert_eq!(disk.log.len(), n);
        }
    }
}
