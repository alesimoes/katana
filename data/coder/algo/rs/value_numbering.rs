// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Numeracao local de valores: contas repetidas, constantes e identidades num bloco basico. Aritmetica de 32 bits com volta.
use std::collections::HashMap;

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum Ins { Const(i32), Arg(usize), Add(usize, usize), Sub(usize, usize), Mul(usize, usize) } // operandos = indices anteriores

/// (instrucoes reescritas, same): same[i] = primeira instrucao com o mesmo valor; so same[i] == i precisa existir.
pub fn value_number(ins: &[Ins]) -> (Vec<Ins>, Vec<usize>) {
    let (mut out, mut same, mut table) = (Vec::<Ins>::new(), Vec::<usize>::new(), HashMap::new());
    for (i, &x) in ins.iter().enumerate() {
        let c = |k: usize| if let Ins::Const(v) = out[k] { Some(v) } else { None };
        let r: Result<Ins, usize> = match x { // Err(k) = igual a instrucao k
            Ins::Add(a, b) => {
                let (a, b) = (same[a].min(same[b]), same[a].max(same[b])); // comutativa: ordem unica
                match (c(a), c(b)) { (Some(p), Some(q)) => Ok(Ins::Const(p.wrapping_add(q))), (Some(0), _) => Err(b), (_, Some(0)) => Err(a), _ => Ok(Ins::Add(a, b)) }
            }
            Ins::Mul(a, b) => {
                let (a, b) = (same[a].min(same[b]), same[a].max(same[b]));
                match (c(a), c(b)) { (Some(p), Some(q)) => Ok(Ins::Const(p.wrapping_mul(q))), (Some(0), _) | (_, Some(0)) => Ok(Ins::Const(0)), (Some(1), _) => Err(b), (_, Some(1)) => Err(a), _ => Ok(Ins::Mul(a, b)) }
            }
            Ins::Sub(a, b) => {
                let (a, b) = (same[a], same[b]);
                match (c(a), c(b)) { (Some(p), Some(q)) => Ok(Ins::Const(p.wrapping_sub(q))), _ if a == b => Ok(Ins::Const(0)), (_, Some(0)) => Err(a), _ => Ok(Ins::Sub(a, b)) }
            }
            _ => Ok(x),
        };
        let k = match r { Ok(y) => *table.entry(y).or_insert(i), Err(k) => k };
        let y = match r { Ok(y) => y, Err(k) => out[k] };
        out.push(y);
        same.push(k);
    }
    (out, same)
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    fn run(v: &[Ins], arg: &[i32]) -> Vec<i32> {
        let mut r: Vec<i32> = Vec::new();
        for &x in v {
            let y = match x { Ins::Const(c) => c, Ins::Arg(i) => arg[i], Ins::Add(a, b) => r[a].wrapping_add(r[b]), Ins::Sub(a, b) => r[a].wrapping_sub(r[b]), Ins::Mul(a, b) => r[a].wrapping_mul(r[b]) };
            r.push(y);
        }
        r
    }
    #[test]
    fn same_values() {
        use Ins::*;
        let v = [Arg(0), Arg(1), Add(0, 1), Add(1, 0), Sub(2, 3), Add(0, 4), Const(1), Mul(6, 5), Mul(2, 7), Mul(0, 3)];
        let (o, s) = value_number(&v);
        assert_eq!(s, [0, 1, 2, 2, 4, 0, 6, 0, 8, 8]);
        assert_eq!(o[4], Const(0));
        assert_eq!(run(&o, &[7, -9]), run(&v, &[7, -9]));
    }
}
