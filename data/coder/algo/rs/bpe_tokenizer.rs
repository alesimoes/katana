// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Tokenizacao por pares de bytes (BPE): tokens 0-255 = bytes, 256+i = juncao i, aplicadas na ordem aprendida.
use std::collections::HashMap;

pub struct Bpe { pub rules: Vec<(u32, u32)>, rank: HashMap<(u32, u32), usize> }

fn merge(t: &[u32], pair: (u32, u32), new: u32) -> Vec<u32> {
    let (mut out, mut i) = (Vec::with_capacity(t.len()), 0);
    while i < t.len() {
        if i + 1 < t.len() && (t[i], t[i + 1]) == pair { out.push(new); i += 2; } else { out.push(t[i]); i += 1; }
    }
    out
}
impl Bpe {
    /// Para quando nenhum par se repete.
    pub fn train(data: &[u8], merges: usize) -> Self {
        let (mut t, mut rules) = (data.iter().map(|&b| b as u32).collect::<Vec<_>>(), Vec::new());
        while rules.len() < merges {
            let mut count: HashMap<(u32, u32), usize> = HashMap::new();
            for w in t.windows(2) { *count.entry((w[0], w[1])).or_insert(0) += 1; }
            let Some((&p, &n)) = count.iter().max_by_key(|(&p, &n)| (n, std::cmp::Reverse(p))) else { break }; // empate: menor par
            if n < 2 { break; }
            t = merge(&t, p, 256 + rules.len() as u32);
            rules.push(p);
        }
        let rank = rules.iter().enumerate().map(|(i, &p)| (p, i)).collect();
        Bpe { rules, rank }
    }
    pub fn encode(&self, data: &[u8]) -> Vec<u32> {
        let mut t: Vec<u32> = data.iter().map(|&b| b as u32).collect();
        while let Some(r) = t.windows(2).filter_map(|w| self.rank.get(&(w[0], w[1])).copied()).min() { t = merge(&t, self.rules[r], 256 + r as u32); }
        t
    }
    /// None = token desconhecido.
    pub fn decode(&self, tokens: &[u32]) -> Option<Vec<u8>> {
        let mut text: Vec<Vec<u8>> = (0..=255u8).map(|b| vec![b]).collect();
        for &(a, b) in &self.rules { let s = [&text[a as usize][..], &text[b as usize][..]].concat(); text.push(s); }
        let mut out = Vec::new();
        for &t in tokens { out.extend_from_slice(text.get(t as usize)?); }
        Some(out)
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn classic_example_and_round_trip() {
        let b = Bpe::train(b"aaabdaaabac", 3);
        assert!(b.rules[0] == (97, 97) && b.encode(b"aaabdaaabac").len() == 5);
        let text = "casa carro caminho o rato casa o carro ".repeat(20);
        let b = Bpe::train(text.as_bytes(), 60);
        let t = b.encode(text.as_bytes());
        assert!(t.len() < text.len() / 4 && b.decode(&t).unwrap() == text.as_bytes());
        let any: Vec<u8> = (0..=255).collect();
        assert_eq!(b.decode(&b.encode(&any)), Some(any.clone()));
        assert!(b.encode(b"").is_empty() && b.decode(&[99999]).is_none());
    }
}
