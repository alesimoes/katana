// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Expressao regular por automato de Thompson: O(texto x expressao), sem retrocesso exponencial. Literais, . * + ? | ( ) e \.

#[derive(Clone, Copy)]
enum State { Char(char, usize), Any(usize), Split(usize, usize), Accept } // Split(a, NONE) = passagem vazia
const NONE: usize = usize::MAX;
pub struct Regex { s: Vec<State>, start: usize }
struct Parser { p: Vec<char>, i: usize, s: Vec<State> }

impl Parser {
    fn new_state(&mut self, s: State) -> usize { self.s.push(s); self.s.len() - 1 }
    fn eps(&mut self) -> usize { self.new_state(State::Split(NONE, NONE)) }
    fn link(&mut self, from: usize, to: usize) { self.s[from] = State::Split(to, NONE); }
    fn peek(&self) -> Option<char> { self.p.get(self.i).copied() }
    /// Trechos sao (entrada, saida vazia ainda sem destino).
    fn alt(&mut self, depth: u32) -> Result<(usize, usize), String> {
        if depth > 100 { return Err("parenteses demais".into()); }
        let (mut a, mut e) = self.seq(depth)?;
        while self.peek() == Some('|') {
            self.i += 1;
            let (b, f) = self.seq(depth)?;
            let out = self.eps();
            self.link(e, out);
            self.link(f, out);
            a = self.new_state(State::Split(a, b));
            e = out;
        }
        Ok((a, e))
    }
    fn seq(&mut self, depth: u32) -> Result<(usize, usize), String> {
        let start = self.eps();
        let mut end = start;
        while let Some(c) = self.peek() {
            if c == '|' || c == ')' { break; }
            self.i += 1;
            let (mut x, mut y) = match c {
                '(' => { let f = self.alt(depth + 1)?; if self.peek() != Some(')') { return Err("falta )".into()); } self.i += 1; f }
                '*' | '+' | '?' => return Err("nada para repetir".into()),
                _ => {
                    let out = self.eps();
                    let st = match c { '.' => State::Any(out), '\\' => { let l = self.peek().ok_or("\\ no fim")?; self.i += 1; State::Char(l, out) } _ => State::Char(c, out) };
                    (self.new_state(st), out)
                }
            };
            while let Some(op @ ('*' | '+' | '?')) = self.peek() {
                self.i += 1;
                let out = self.eps();
                let split = self.new_state(State::Split(x, out));
                self.link(y, if op == '?' { out } else { split });
                if op != '+' { x = split; }
                y = out;
            }
            self.link(end, x);
            end = y;
        }
        Ok((start, end))
    }
}
impl Regex {
    pub fn new(pattern: &str) -> Result<Self, String> {
        let mut p = Parser { p: pattern.chars().collect(), i: 0, s: Vec::new() };
        let (start, end) = p.alt(0)?;
        if p.i < p.p.len() { return Err(format!("sobra na posicao {}", p.i)); }
        let acc = p.new_state(State::Accept);
        p.link(end, acc);
        Ok(Regex { s: p.s, start })
    }
    fn close(&self, from: impl IntoIterator<Item = usize>) -> Vec<usize> {
        let (mut on, mut stack, mut out) = (vec![false; self.s.len()], from.into_iter().collect::<Vec<_>>(), Vec::new());
        while let Some(x) = stack.pop() {
            if x == NONE || std::mem::replace(&mut on[x], true) { continue; }
            if let State::Split(a, b) = self.s[x] { stack.push(a); stack.push(b); } else { out.push(x); }
        }
        out
    }
    /// Casa o texto inteiro.
    pub fn is_match(&self, text: &str) -> bool {
        let mut cur = self.close([self.start]);
        for c in text.chars() {
            let next: Vec<usize> = cur.iter().filter_map(|&x| match self.s[x] { State::Char(k, a) if k == c => Some(a), State::Any(a) => Some(a), _ => None }).collect();
            if next.is_empty() { return false; }
            cur = self.close(next);
        }
        cur.iter().any(|&x| matches!(self.s[x], State::Accept))
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn matches() {
        for bad in ["(", ")", "*a", "a|*", "a)", "\\"] { assert!(Regex::new(bad).is_err(), "{bad}"); }
        for (p, yes, no) in [("a*b", "aaab", "aba"), ("(a|b)*abb", "babaabb", "ab"), ("a(bc|d)+e?", "abcde", "ae"), (r"a\*b", "a*b", "aab"), ("", "", "a"), ("(a*)*b", "aab", "aa"), (".é?", "xé", "éxé")] {
            let r = Regex::new(p).unwrap();
            assert!(r.is_match(yes) && !r.is_match(no), "{p}");
        }
        assert!(Regex::new(&("a?".repeat(28) + &"a".repeat(28))).unwrap().is_match(&"a".repeat(28)));
    }
}
