// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Raft: eleicao, replicacao e confirmacao, como maquina de estados pura: cada chamada acrescenta em `out` as mensagens a enviar.
//! Um servidor real grava term, vote e log com fsync antes de responder. Sem snapshot nem mudanca de membros.

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Role { Follower, Candidate, Leader }
#[derive(Clone, Debug)]
pub enum Body<C> {
    VoteReq { last: usize, last_term: u64 },
    VoteRep { ok: bool },
    AppReq { prev: usize, prev_term: u64, entries: Vec<(u64, C)>, commit: usize },
    AppRep { ok: bool, idx: usize },
}
#[derive(Clone, Debug)]
pub struct Msg<C> { pub from: usize, pub to: usize, pub term: u64, pub body: Body<C> }

pub struct Raft<C> {
    pub id: usize, n: usize, pub term: u64, vote: Option<usize>, pub role: Role, votes: Vec<bool>,
    pub log: Vec<(u64, C)>, // indice i do protocolo = log[i - 1]
    pub commit: usize, next: Vec<usize>, matched: Vec<usize>, pub out: Vec<Msg<C>>,
}

impl<C: Clone> Raft<C> {
    pub fn new(id: usize, n: usize) -> Self {
        Raft { id, n, term: 0, vote: None, role: Role::Follower, votes: vec![false; n], log: Vec::new(), commit: 0, next: vec![1; n], matched: vec![0; n], out: Vec::new() }
    }
    fn term_at(&self, i: usize) -> u64 { if i == 0 { 0 } else { self.log[i - 1].0 } }
    fn send(&mut self, to: usize, body: Body<C>) { self.out.push(Msg { from: self.id, to, term: self.term, body }); }
    pub fn election_timeout(&mut self) {
        if self.role == Role::Leader { return; }
        self.role = Role::Candidate;
        self.term += 1;
        self.vote = Some(self.id);
        self.votes = (0..self.n).map(|i| i == self.id).collect();
        let last = self.log.len();
        let last_term = self.term_at(last);
        for p in (0..self.n).filter(|&p| p != self.id).collect::<Vec<_>>() { self.send(p, Body::VoteReq { last, last_term }); }
    }
    pub fn heartbeat(&mut self) {
        if self.role != Role::Leader { return; }
        for p in 0..self.n {
            if p == self.id { continue; }
            let prev = self.next[p] - 1;
            let body = Body::AppReq { prev, prev_term: self.term_at(prev), entries: self.log[prev..].to_vec(), commit: self.commit };
            self.send(p, body);
        }
    }
    /// Indice do comando, ou None se nao e o lider. So vale quando `commit` alcanca o indice.
    pub fn propose(&mut self, cmd: C) -> Option<usize> {
        if self.role != Role::Leader { return None; }
        self.log.push((self.term, cmd));
        self.matched[self.id] = self.log.len();
        Some(self.log.len())
    }
    pub fn receive(&mut self, m: Msg<C>) {
        if m.term > self.term { self.term = m.term; self.vote = None; self.role = Role::Follower; }
        let (now, last) = (m.term == self.term, self.log.len());
        match m.body {
            Body::VoteReq { last: l, last_term } => {
                let fresh = (last_term, l) >= (self.term_at(last), last); // registro ao menos tao atual
                let ok = now && fresh && self.vote.map_or(true, |v| v == m.from);
                if ok { self.vote = Some(m.from); }
                self.send(m.from, Body::VoteRep { ok });
            }
            Body::VoteRep { ok } => {
                if self.role != Role::Candidate || !now || !ok { return; }
                self.votes[m.from] = true;
                if self.votes.iter().filter(|&&v| v).count() > self.n / 2 {
                    self.role = Role::Leader;
                    self.next = vec![last + 1; self.n];
                    self.matched = vec![0; self.n];
                    self.matched[self.id] = last;
                    self.heartbeat();
                }
            }
            Body::AppReq { prev, prev_term, entries, commit } => {
                let (mut ok, mut idx) = (false, 0);
                if now {
                    self.role = Role::Follower;
                    if prev <= last && self.term_at(prev) == prev_term {
                        idx = prev + entries.len();
                        for (i, e) in entries.into_iter().enumerate() { // corta so onde ha conflito
                            let at = prev + i;
                            if at < self.log.len() && self.log[at].0 == e.0 { continue; }
                            self.log.truncate(at);
                            self.log.push(e);
                        }
                        ok = true;
                        self.commit = self.commit.max(commit.min(idx));
                    } else { idx = last.min(prev - 1); } // sugestao de recuo
                }
                self.send(m.from, Body::AppRep { ok, idx });
            }
            Body::AppRep { ok, idx } => {
                if self.role != Role::Leader || !now { return; }
                let p = m.from;
                if !ok { self.next[p] = self.next[p].min(idx + 1).max(self.matched[p] + 1); return; }
                self.matched[p] = self.matched[p].max(idx);
                self.next[p] = self.matched[p] + 1;
                let mut s = self.matched.clone();
                s.sort_unstable();
                let best = s[(self.n - 1) / 2]; // maior indice presente numa maioria
                if best > self.commit && self.term_at(best) == self.term { self.commit = best; } // so conta entradas do termo atual
            }
        }
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn safe_on_a_bad_network() {
        for seed in 1..10u32 {
            let mut x = seed * 77;
            let mut rnd = |n: usize| { x = x.wrapping_mul(1103515245).wrapping_add(12345); (x >> 8) as usize % n };
            let mut s: Vec<Raft<usize>> = (0..5).map(|i| Raft::new(i, 5)).collect();
            let (mut net, mut chosen, mut cut) = (Vec::new(), Vec::<usize>::new(), 9);
            for step in 0..4000 {
                let (a, i) = (rnd(100), rnd(5));
                match a {
                    0 => s[i].election_timeout(),
                    1..=11 => s[i].heartbeat(),
                    12..=14 => { s[i].propose(step); }
                    _ => if !net.is_empty() { let m: Msg<usize> = net.swap_remove(rnd(net.len())); if m.from != cut && m.to != cut { let to = m.to; s[to].receive(m); } }
                }
                for k in 0..5 { for m in std::mem::take(&mut s[k].out) { let r = rnd(10); if r != 0 { net.push(m.clone()); } if r == 1 { net.push(m); } } }
                if step % 700 == 699 { cut = rnd(6); }
                for r in &s { for k in 0..r.commit { if k < chosen.len() { assert_eq!(chosen[k], r.log[k].1); } else { chosen.push(r.log[k].1); } } }
            }
            assert!(!chosen.is_empty());
        }
    }
}
