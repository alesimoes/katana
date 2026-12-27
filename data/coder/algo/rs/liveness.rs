// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Analise de vida de variaveis: in = use | (out & !def), out = uniao dos in dos sucessores. Ate 64 variaveis por mapa de bits.

pub struct Block { pub uses: u64, pub defs: u64, pub succ: Vec<usize> } // uses = lidas antes de escritas no bloco

/// (in, out) de cada bloco.
pub fn liveness(b: &[Block]) -> Vec<(u64, u64)> {
    let mut r = vec![(0, 0); b.len()];
    loop {
        let mut changed = false;
        for i in (0..b.len()).rev() { // ordem inversa converge mais rapido
            let out = b[i].succ.iter().fold(0, |a, &s| a | r[s].0);
            let new = (b[i].uses | (out & !b[i].defs), out);
            changed |= new != r[i];
            r[i] = new;
        }
        if !changed { return r; }
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn loop_example() {
        let (i, s, n, t) = (1, 2, 4, 8);
        let b = [
            Block { uses: 0, defs: i | s, succ: vec![1] }, Block { uses: i | n, defs: 0, succ: vec![2, 3] },
            Block { uses: s | i, defs: t | s | i, succ: vec![1] }, Block { uses: s, defs: 0, succ: vec![] },
        ];
        let all = i | s | n;
        assert_eq!(liveness(&b), [(n, all), (all, all), (all, all), (s, 0)]);
    }
}
