// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Alocacao de registradores por coloracao do grafo de interferencia (Chaitin e Briggs, otimista). Sem fusao de copias.
use std::collections::BTreeSet;

/// adj simetrica e sem laco; cost = custo de ir para a pilha; k cores. None = vai para a pilha.
pub fn color_graph(adj: &[BTreeSet<usize>], cost: &[f64], k: usize) -> Vec<Option<usize>> {
    let mut left: BTreeSet<usize> = (0..adj.len()).collect();
    let mut stack = Vec::new();
    while !left.is_empty() {
        let degree = |x: usize| adj[x].intersection(&left).count();
        let easy = left.iter().copied().find(|&x| degree(x) < k); // grau < k: sempre tera cor
        let x = easy.unwrap_or_else(|| {
            let score = |x: usize| cost[x] / degree(x) as f64; // candidato: talvez ainda ache cor
            left.iter().copied().min_by(|&a, &b| score(a).total_cmp(&score(b))).unwrap()
        });
        left.remove(&x);
        stack.push(x);
    }
    let mut color: Vec<Option<usize>> = vec![None; adj.len()];
    for x in stack.into_iter().rev() {
        color[x] = (0..k).find(|&c| adj[x].iter().all(|&y| color[y] != Some(c)));
    }
    color
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn optimistic_and_spill() {
        let ring: Vec<BTreeSet<usize>> = (0..4).map(|i| BTreeSet::from([(i + 1) % 4, (i + 3) % 4])).collect();
        let c = color_graph(&ring, &[1.0; 4], 2); // grau 2, mas cabe em 2 cores
        assert!(c.iter().all(|x| x.is_some()) && c[0] == c[2] && c[1] == c[3] && c[0] != c[1]);
        let full: Vec<BTreeSet<usize>> = (0..4).map(|i| (0..4).filter(|&j| j != i).collect()).collect();
        assert_eq!(color_graph(&full, &[9.0, 1.0, 9.0, 9.0], 3)[1], None);
    }
}
