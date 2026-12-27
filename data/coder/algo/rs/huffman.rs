// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Codigo de Huffman canonico para bytes: basta guardar o comprimento de cada codigo.
use std::cmp::Reverse;
use std::collections::{BinaryHeap, HashMap};

pub fn code_lengths(data: &[u8]) -> [u8; 256] {
    let mut freq = [0u64; 256];
    for &b in data { freq[b as usize] += 1; }
    let mut len = [0u8; 256];
    let mut up: Vec<usize> = Vec::new(); // pai de cada no
    let mut leaf = Vec::new();
    let mut heap = BinaryHeap::new();
    for s in 0..256 { if freq[s] > 0 { heap.push(Reverse((freq[s], leaf.len()))); leaf.push(s); up.push(0); } }
    if leaf.len() == 1 { len[leaf[0]] = 1; return len; }
    while heap.len() > 1 {
        let (Reverse(a), Reverse(b)) = (heap.pop().unwrap(), heap.pop().unwrap());
        up[a.1] = up.len();
        up[b.1] = up.len();
        heap.push(Reverse((a.0 + b.0, up.len())));
        up.push(0);
    }
    for (i, &s) in leaf.iter().enumerate() {
        let mut x = i;
        while x + 1 != up.len() { x = up[x]; len[s] += 1; } // a raiz e o ultimo no
    }
    len
}
/// (codigo, comprimento) por simbolo, em ordem de comprimento e depois de simbolo. Com dados de ate 2^40 bytes cabe em u64.
fn canonical(len: &[u8; 256]) -> [(u64, u8); 256] {
    let mut syms: Vec<usize> = (0..256).filter(|&s| len[s] > 0).collect();
    syms.sort_by_key(|&s| (len[s], s));
    let (mut out, mut code, mut last) = ([(0, 0); 256], 0u64, 0);
    for s in syms { code <<= len[s] - last; last = len[s]; out[s] = (code, last); code += 1; }
    out
}
pub fn encode(data: &[u8]) -> ([u8; 256], Vec<u8>) {
    let len = code_lengths(data);
    let table = canonical(&len);
    let (mut out, mut cur, mut n) = (Vec::new(), 0u8, 0);
    for &b in data {
        let (c, l) = table[b as usize];
        for i in (0..l).rev() {
            cur = cur << 1 | (c >> i & 1) as u8;
            n += 1;
            if n == 8 { out.push(cur); cur = 0; n = 0; }
        }
    }
    if n > 0 { out.push(cur << (8 - n)); }
    (len, out)
}
/// None = dado invalido ou cortado.
pub fn decode(len: &[u8; 256], blob: &[u8], n: usize) -> Option<Vec<u8>> {
    let table: HashMap<(u64, u8), u8> = canonical(len).iter().enumerate().filter(|e| e.1 .1 > 0).map(|(s, &c)| (c, s as u8)).collect();
    let longest = len.iter().copied().max().unwrap_or(0);
    let mut bits = blob.iter().flat_map(|b| (0..8).rev().map(move |i| b >> i & 1));
    let mut out = Vec::new();
    while out.len() < n {
        let (mut code, mut l) = (0u64, 0u8);
        loop {
            code = code << 1 | bits.next()? as u64;
            l += 1;
            if let Some(&s) = table.get(&(code, l)) { out.push(s); break; }
            if l >= longest { return None; }
        }
    }
    Some(out)
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn round_trip() {
        let mut s = 1u32;
        for n in [0usize, 1, 2, 9, 5000] {
            for skew in [false, true] {
                let d: Vec<u8> = (0..n).map(|_| { s = s.wrapping_mul(1103515245).wrapping_add(12345); let r = (s >> 8) % 1000; if skew { (r * r / 20000) as u8 } else { r as u8 } }).collect();
                let (l, b) = encode(&d);
                assert_eq!(decode(&l, &b, n), Some(d));
                if n > 9 { assert!(decode(&l, &b[..b.len() / 2], n).is_none()); }
                if n > 9 && skew { assert!(b.len() < n * 3 / 4); }
            }
        }
    }
}
