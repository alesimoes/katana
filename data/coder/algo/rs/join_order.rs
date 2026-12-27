// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Ordem de juncao por programacao dinamica sobre subconjuntos (Selinger, arvores ramificadas). Custo = soma dos intermediarios.

#[derive(Clone, Debug, PartialEq)]
pub enum Plan { Table(usize), Join(Box<Plan>, Box<Plan>) }

/// rows = linhas por tabela; sel[i][j] = seletividade (1 = sem condicao), simetrica. O(3^n): de 1 a 16 tabelas.
pub fn join_order(rows: &[f64], sel: &[Vec<f64>]) -> Option<(f64, Plan)> {
    let n = rows.len();
    if n == 0 || n > 16 { return None; }
    let (mut size, mut cost, mut left) = (vec![1.0; 1 << n], vec![0.0; 1 << n], vec![0usize; 1 << n]);
    for s in 1usize..1 << n {
        let (i, rest) = (s.trailing_zeros() as usize, s & (s - 1));
        size[s] = (0..n).filter(|j| rest >> j & 1 == 1).fold(size[rest] * rows[i], |x, j| x * sel[i][j]);
        if rest == 0 { continue; }
        cost[s] = f64::INFINITY;
        let mut l = (s - 1) & s;
        while l > 0 { // todos os subconjuntos proprios
            let r = s ^ l;
            let c = cost[l] + cost[r] + size[s];
            if l > r && c < cost[s] { cost[s] = c; left[s] = l; } // o par e simetrico
            l = (l - 1) & s;
        }
    }
    fn plan(s: usize, left: &[usize]) -> Plan {
        if left[s] == 0 { Plan::Table(s.trailing_zeros() as usize) } else { Plan::Join(Box::new(plan(left[s], left)), Box::new(plan(s ^ left[s], left))) }
    }
    let all = (1 << n) - 1;
    Some((cost[all], plan(all, &left)))
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn avoids_the_cartesian_product() {
        // estrela: 0 grande, ligada a 1 e 2; 1 x 2 nao tem condicao
        let sel = vec![vec![1.0, 0.001, 0.1], vec![0.001, 1.0, 1.0], vec![0.1, 1.0, 1.0]];
        let (c, p) = join_order(&[1000.0, 100.0, 10.0], &sel).unwrap();
        assert!((c - 200.0).abs() < 1e-9); // (0 x 1) = 100, depois com 2 = 100
        assert!(matches!(p, Plan::Join(ref a, ref b) if **a == Plan::Table(2) || **b == Plan::Table(2)));
        assert_eq!(join_order(&[5.0], &[vec![1.0]]), Some((0.0, Plan::Table(0))));
    }
}
