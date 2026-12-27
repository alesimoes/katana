// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Escalonamento de instrucoes por lista, com prioridade pelo caminho critico.

pub struct Ins { pub latency: u32, pub deps: Vec<usize> } // deps = instrucoes anteriores

/// (ciclo de inicio de cada instrucao, total de ciclos); width = instrucoes iniciadas por ciclo.
pub fn list_schedule(v: &[Ins], width: usize) -> (Vec<u32>, u32) {
    assert!(width > 0);
    let mut prio: Vec<u32> = v.iter().map(|i| i.latency).collect();
    for i in (0..v.len()).rev() { for &d in &v[i].deps { prio[d] = prio[d].max(v[d].latency + prio[i]); } } // maior caminho ate o fim
    let mut start: Vec<Option<u32>> = vec![None; v.len()];
    let (mut left, mut t, mut end) = (v.len(), 0, 0);
    while left > 0 {
        for _ in 0..width {
            let ready = |i: &usize| start[*i].is_none() && v[*i].deps.iter().all(|&d| start[d].map_or(false, |s| s + v[d].latency <= t));
            let Some(i) = (0..v.len()).filter(ready).max_by_key(|&i| (prio[i], std::cmp::Reverse(i))) else { break };
            start[i] = Some(t);
            end = end.max(t + v[i].latency);
            left -= 1;
        }
        t += 1;
    }
    (start.into_iter().map(|s| s.unwrap()).collect(), end)
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn hides_latency() {
        let v = || [(3, vec![]), (1, vec![0]), (3, vec![]), (1, vec![2])].into_iter().map(|(latency, deps)| Ins { latency, deps }).collect::<Vec<_>>();
        assert_eq!(list_schedule(&v(), 1).1, 5); // em ordem seriam 8
        assert_eq!(list_schedule(&v(), 2).1, 4);
        assert_eq!(list_schedule(&[], 1).1, 0);
    }
}
