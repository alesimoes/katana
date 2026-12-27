// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Dominadores imediatos (Cooper, Harvey e Kennedy) e fronteira de dominancia. Bloco 0 = entrada.
use std::collections::BTreeSet;

/// (idom, fronteira); idom[0] = Some(0) e None para bloco inalcancavel.
pub fn dominators(succ: &[Vec<usize>]) -> (Vec<Option<usize>>, Vec<BTreeSet<usize>>) {
    let n = succ.len();
    let (mut order, mut seen, mut stack) = (Vec::new(), vec![false; n], vec![(0, 0)]);
    seen[0] = true;
    while let Some(top) = stack.last_mut() { // pos-ordem sem recursao
        let x = top.0;
        if let Some(&y) = succ[x].get(top.1) {
            top.1 += 1;
            if !seen[y] { seen[y] = true; stack.push((y, 0)); }
        } else { order.push(x); stack.pop(); }
    }
    let mut num = vec![0; n];
    for (i, &x) in order.iter().enumerate() { num[x] = i; }
    let mut pred = vec![BTreeSet::new(); n];
    for &x in &order { for &y in &succ[x] { pred[y].insert(x); } }
    let mut idom: Vec<Option<usize>> = vec![None; n];
    idom[0] = Some(0);
    loop {
        let mut changed = false;
        for &x in order.iter().rev().skip(1) {
            let mut d: Option<usize> = None;
            for &p in &pred[x] {
                if idom[p].is_none() { continue; }
                d = Some(match d {
                    None => p,
                    Some(mut b) => {
                        let mut a = p;
                        while a != b {
                            while num[a] < num[b] { a = idom[a].unwrap(); }
                            while num[b] < num[a] { b = idom[b].unwrap(); }
                        }
                        a
                    }
                });
            }
            if idom[x] != d { idom[x] = d; changed = true; }
        }
        if !changed { break; }
    }
    let mut front = vec![BTreeSet::new(); n];
    for &x in &order {
        for &p in &pred[x] {
            let mut a = p;
            while x == 0 || Some(a) != idom[x] { // sobe ate o dominador de x
                front[a].insert(x);
                if a == 0 { break; }
                a = idom[a].unwrap();
            }
        }
    }
    (idom, front)
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn diamond_with_loop() {
        let (d, f) = dominators(&[vec![1, 2], vec![3], vec![3], vec![1, 4], vec![], vec![0]]);
        assert_eq!(d, [Some(0), Some(0), Some(0), Some(0), Some(3), None]);
        assert_eq!(f[1], BTreeSet::from([3]));
        assert_eq!(f[2], BTreeSet::from([3]));
        assert_eq!(f[3], BTreeSet::from([1]));
        assert!(f[0].is_empty() && f[4].is_empty());
    }
}
