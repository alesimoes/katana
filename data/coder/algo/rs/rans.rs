// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! rANS por bytes, com frequencias somando 2^12. Codifica de tras para frente, decodifica para frente.

const BITS: u32 = 12;
const SUM: u32 = 1 << BITS;
const LOW: u32 = 1 << 23; // estado sempre em [2^23, 2^31)

/// Frequencias que somam 4096, no minimo 1 para quem aparece; data nao vazio.
pub fn model(data: &[u8]) -> [u32; 256] {
    let (mut c, mut f) = ([0u64; 256], [0u32; 256]);
    for &b in data { c[b as usize] += 1; }
    for i in 0..256 { if c[i] > 0 { f[i] = ((c[i] * SUM as u64 / data.len() as u64) as u32).max(1); } }
    loop { // acerta a sobra no mais frequente
        let d = SUM as i32 - f.iter().sum::<u32>() as i32;
        if d == 0 { return f; }
        let b = (0..256).max_by_key(|&i| f[i]).unwrap();
        f[b] = (f[b] as i32 + d.max(-(f[b] as i32 / 2))) as u32;
    }
}
fn cumulative(f: &[u32; 256]) -> [u32; 256] {
    let (mut c, mut s) = ([0; 256], 0);
    for i in 0..256 { c[i] = s; s += f[i]; }
    c
}
pub fn encode(f: &[u32; 256], data: &[u8]) -> Vec<u8> {
    let (cum, mut x, mut out) = (cumulative(f), LOW, Vec::new());
    for &b in data.iter().rev() {
        let (s, q) = (b as usize, f[b as usize]);
        while x as u64 >= ((LOW >> BITS) as u64) * 256 * q as u64 { out.push(x as u8); x >>= 8; }
        x = ((x / q) << BITS) + x % q + cum[s];
    }
    out.extend_from_slice(&x.to_le_bytes());
    out.reverse();
    out
}
/// None = dado corrompido (o estado final serve de conferencia).
pub fn decode(f: &[u32; 256], blob: &[u8], n: usize) -> Option<Vec<u8>> {
    if f.iter().map(|&x| x as u64).sum::<u64>() != SUM as u64 || blob.len() < 4 { return None; }
    let cum = cumulative(f);
    let sym: Vec<u8> = (0..256).flat_map(|s| std::iter::repeat(s as u8).take(f[s] as usize)).collect();
    let (head, mut rest) = blob.split_at(4);
    let mut x = u32::from_be_bytes(head.try_into().ok()?);
    let mut out = Vec::new();
    for _ in 0..n {
        let r = x & (SUM - 1);
        let s = sym[r as usize] as usize;
        out.push(s as u8);
        x = f[s].wrapping_mul(x >> BITS).wrapping_add(r - cum[s]);
        while x < LOW { let (&b, t) = rest.split_first()?; rest = t; x = x << 8 | b as u32; }
    }
    if x == LOW && rest.is_empty() { Some(out) } else { None }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn round_trip() {
        let mut s = 1u32;
        for n in [1usize, 2, 10, 6000] {
            let d: Vec<u8> = (0..n).map(|_| { s = s.wrapping_mul(1103515245).wrapping_add(12345); let r = (s >> 8) % 1000; (r * r / 30000) as u8 }).collect();
            let f = model(&d);
            let b = encode(&f, &d);
            assert_eq!(decode(&f, &b, n), Some(d));
            assert!(decode(&f, &b[..b.len() - 1], n).is_none());
        }
    }
}
