// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! LZ77 por bytes. Formato, em sequencias: [literais: varint][bytes][tamanho-4: varint][distancia: 2 bytes LE]; a ultima tem so os
//! literais. O mesmo formato das versoes em C e Python.
use std::collections::HashMap;

fn put(out: &mut Vec<u8>, mut v: usize) {
    while v > 127 { out.push(v as u8 | 128); v >>= 7; }
    out.push(v as u8);
}
pub fn compress(d: &[u8]) -> Vec<u8> {
    let (mut out, mut last, mut i, mut lit) = (Vec::new(), HashMap::new(), 0, 0);
    while i + 4 <= d.len() {
        match last.insert(&d[i..i + 4], i) {
            Some(m) if i - m <= 65535 => {
                let l = 4 + d[i + 4..].iter().zip(&d[m + 4..]).take_while(|(a, b)| a == b).count();
                put(&mut out, i - lit);
                out.extend_from_slice(&d[lit..i]);
                put(&mut out, l - 4);
                out.extend_from_slice(&((i - m) as u16).to_le_bytes());
                i += l;
                lit = i;
            }
            _ => i += 1,
        }
    }
    put(&mut out, d.len() - lit);
    out.extend_from_slice(&d[lit..]);
    out
}
fn get(b: &[u8], i: &mut usize) -> Option<usize> {
    let mut v = 0;
    for s in (0..35).step_by(7) {
        let x = *b.get(*i)?;
        *i += 1;
        v |= ((x & 127) as usize) << s;
        if x < 128 { return Some(v); }
    }
    None
}
/// None = dado corrompido ou maior que `limit`.
pub fn decompress(b: &[u8], limit: usize) -> Option<Vec<u8>> {
    let (mut out, mut i) = (Vec::new(), 0);
    loop {
        let l = get(b, &mut i)?;
        if l > b.len() - i || l > limit - out.len() { return None; }
        out.extend_from_slice(&b[i..i + l]);
        i += l;
        if i == b.len() { return Some(out); }
        let m = get(b, &mut i)?.checked_add(4)?;
        let d = u16::from_le_bytes([*b.get(i)?, *b.get(i + 1)?]) as usize;
        i += 2;
        if d == 0 || d > out.len() || m > limit - out.len() { return None; }
        for _ in 0..m { out.push(out[out.len() - d]); } // um a um: a copia pode se sobrepor
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn round_trip_and_corruption() {
        let mut s = 1u32;
        let mut rnd = move || { s = s.wrapping_mul(1103515245).wrapping_add(12345); (s >> 8) as usize };
        for n in [0usize, 1, 4, 5, 3000] {
            for d in [vec![b'a'; n], b"o rato roeu a roupa ".iter().copied().cycle().take(n).collect(), (0..n).map(|_| rnd() as u8).collect::<Vec<u8>>()] {
                let mut c = compress(&d);
                assert_eq!(decompress(&c, n).as_deref(), Some(&d[..]));
                for _ in 0..50 { let k = rnd() % c.len(); let old = c[k]; c[k] = rnd() as u8; let _ = decompress(&c, 10000); c[k] = old; }
            }
        }
        assert!(compress(&[b'a'; 3000]).len() < 12);
    }
}
