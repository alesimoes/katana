// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Construcao de SSA (Cytron e outros): phis na fronteira de dominancia iterada e renomeacao pela arvore de dominadores.
//! Bloco 0 = entrada, sem predecessores. Valor 0 = indefinido. Forma minima: pode sobrar phi morto.
use std::collections::{BTreeMap, BTreeSet};

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Ins { pub dst: usize, pub a: usize, pub b: usize } // entram variaveis, saem valores
#[derive(Clone, Default)]
pub struct Block { pub ins: Vec<Ins>, pub succ: Vec<usize>, pub phis: BTreeMap<usize, Phi> } // phis: variavel -> phi
#[derive(Clone, Default)]
pub struct Phi { pub value: usize, pub args: BTreeMap<usize, usize> } // args: predecessor -> valor

fn dfs(b: &[Block], x: usize, num: &mut [usize], order: &mut Vec<usize>) {
    num[x] = 0;
    for &y in &b[x].succ { if num[y] == usize::MAX { dfs(b, y, num, order); } }
    num[x] = order.len();
    order.push(x);
}
fn rename(b: &mut [Block], x: usize, kids: &[Vec<usize>], mut cur: Vec<usize>, count: &mut usize) {
    let mut fresh = || { *count += 1; *count };
    for (&v, p) in b[x].phis.iter_mut() { p.value = fresh(); cur[v] = p.value; }
    for i in b[x].ins.iter_mut() {
        (i.a, i.b) = (cur[i.a], cur[i.b]);
        let new = fresh();
        cur[i.dst] = new;
        i.dst = new;
    }
    for y in b[x].succ.clone() { for (&v, p) in b[y].phis.iter_mut() { p.args.insert(x, cur[v]); } }
    for &y in &kids[x] { rename(b, y, kids, cur.clone(), count); }
}
/// nv = numero de variaveis. Devolve quantos valores foram criados.
pub fn build_ssa(b: &mut [Block], nv: usize) -> usize {
    let (n, mut order) = (b.len(), Vec::new());
    let mut num = vec![usize::MAX; n];
    dfs(b, 0, &mut num, &mut order);
    let mut pred = vec![BTreeSet::new(); n];
    for &x in &order { for &y in &b[x].succ { pred[y].insert(x); } }
    let mut idom: Vec<Option<usize>> = vec![None; n];
    idom[0] = Some(0);
    let mut changed = true;
    while changed {
        changed = false;
        for &x in order.iter().rev().skip(1) {
            let mut d: Option<usize> = None;
            for &p in &pred[x] {
                if idom[p].is_none() { continue; }
                let (mut a, mut e) = (p, d.unwrap_or(p));
                while a != e {
                    while num[a] < num[e] { a = idom[a].unwrap(); }
                    while num[e] < num[a] { e = idom[e].unwrap(); }
                }
                d = Some(a);
            }
            if idom[x] != d { idom[x] = d; changed = true; }
        }
    }
    let (mut front, mut kids) = (vec![BTreeSet::new(); n], vec![Vec::new(); n]);
    for &x in &order {
        if x != 0 { kids[idom[x].unwrap()].push(x); }
        for &p in &pred[x] { let mut a = p; while Some(a) != idom[x] { front[a].insert(x); a = idom[a].unwrap(); } }
    }
    for v in 0..nv {
        let mut work: Vec<usize> = order.iter().copied().filter(|&x| b[x].ins.iter().any(|i| i.dst == v)).collect();
        while let Some(x) = work.pop() { // um phi tambem define v: volta para a fila
            for &y in &front[x] { if !b[y].phis.contains_key(&v) { b[y].phis.insert(v, Phi::default()); work.push(y); } }
        }
    }
    let mut count = 0;
    rename(b, 0, &kids, vec![0; nv], &mut count);
    count
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn loop_counter_gets_a_phi() {
        // 0: i = i+i -> 1 -> 2 (i = i+i) -> 1; 1 -> 3 (j = i+i)
        let block = |ins: &[Ins], succ: &[usize]| Block { ins: ins.to_vec(), succ: succ.to_vec(), ..Default::default() };
        let mut b = vec![block(&[Ins { dst: 0, a: 0, b: 0 }], &[1]), block(&[], &[2, 3]), block(&[Ins { dst: 0, a: 0, b: 0 }], &[1]), block(&[Ins { dst: 1, a: 0, b: 0 }], &[])];
        assert_eq!(build_ssa(&mut b, 2), 4);
        let p = &b[1].phis[&0];
        assert_eq!(p.args, BTreeMap::from([(0, b[0].ins[0].dst), (2, b[2].ins[0].dst)]));
        assert_eq!((b[2].ins[0].a, b[3].ins[0].a), (p.value, p.value));
        assert!(b[0].ins[0].a == 0 && !b[1].phis.contains_key(&1));
    }
}
