// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Alocacao de registradores por varredura linear (Poletto e Sarkar).

/// iv = (inicio, fim) com vida em [inicio, fim). Devolve o registrador de cada intervalo, ou None (vai para a pilha).
pub fn linear_scan(iv: &[(u32, u32)], nreg: usize) -> Vec<Option<usize>> {
    let mut reg = vec![None; iv.len()];
    let mut free: Vec<usize> = (0..nreg).rev().collect();
    let mut active: Vec<usize> = Vec::new(); // em ordem de fim
    let mut order: Vec<usize> = (0..iv.len()).collect();
    order.sort_by_key(|&i| iv[i].0);
    for i in order {
        let (start, end) = iv[i];
        let done = active.partition_point(|&j| iv[j].1 <= start);
        for j in active.drain(..done) { free.extend(reg[j]); }
        if let Some(r) = free.pop() { reg[i] = Some(r); }
        else {
            match active.last().copied() {
                Some(j) if iv[j].1 > end => { active.pop(); reg[i] = reg[j].take(); } // quem termina mais tarde sai
                _ => continue,
            }
        }
        let at = active.partition_point(|&j| iv[j].1 <= end);
        active.insert(at, i);
    }
    reg
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn no_overlap_shares_a_register() {
        assert_eq!(linear_scan(&[(0, 10), (1, 3), (2, 5), (3, 6)], 2)[0], None);
        let mut s = 2u32;
        for t in 0..200 {
            let v: Vec<(u32, u32)> = (0..40).map(|_| { s = s.wrapping_mul(1103515245).wrapping_add(12345); let a = (s >> 8) % 100; (a, a + 1 + (s >> 20) % 20) }).collect();
            let k = 1 + t % 8;
            let r = linear_scan(&v, k);
            for i in 0..40 { for j in 0..i { if v[i].0 < v[j].1 && v[j].0 < v[i].1 { assert!(r[i].is_none() || r[i] != r[j]); } } }
            let peak = (0..130).map(|p| v.iter().filter(|x| x.0 <= p && p < x.1).count()).max().unwrap();
            assert_eq!(r.contains(&None), peak > k);
        }
    }
}
