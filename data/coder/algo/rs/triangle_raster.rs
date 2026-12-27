// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Rasterizacao de triangulo por funcoes de aresta, com regra superior-esquerda e z-buffer. x e y em 1/16 de pixel; y para baixo.

#[derive(Clone, Copy)]
pub struct Vert { pub x: i32, pub y: i32, pub z: f32 }
pub struct Target { pub w: usize, pub h: usize, pub color: Vec<u32>, pub depth: Vec<f32> }

impl Target { pub fn new(w: usize, h: usize) -> Self { Target { w, h, color: vec![0; w * h], depth: vec![f32::INFINITY; w * h] } } }

fn edge(a: Vert, b: Vert, x: i64, y: i64) -> i64 { (b.x - a.x) as i64 * (y - a.y as i64) - (b.y - a.y) as i64 * (x - a.x as i64) }
/// Na borda exata, o pixel e do triangulo que tem a aresta em cima ou a esquerda.
fn bias(a: Vert, b: Vert) -> i64 { if b.y < a.y || (b.y == a.y && b.x > a.x) { 0 } else { 1 } }

/// Ordem dos vertices livre; menor z = mais perto. Devolve quantos pixels gravou.
pub fn raster(t: &mut Target, a: Vert, mut b: Vert, mut c: Vert, color: u32) -> usize {
    let mut area = edge(a, b, c.x as i64, c.y as i64);
    if area == 0 { return 0; }
    if area < 0 { std::mem::swap(&mut b, &mut c); area = -area; }
    let range = |v: [i32; 3], n: usize| {
        let (lo, hi) = (v.iter().min().unwrap().div_euclid(16).max(0), v.iter().max().unwrap().div_euclid(16).min(n as i32 - 1));
        lo..hi + 1 // vazio se estiver fora da tela
    };
    let (ta, tb, tc, mut n) = (bias(b, c), bias(c, a), bias(a, b), 0);
    for y in range([a.y, b.y, c.y], t.h) {
        for x in range([a.x, b.x, c.x], t.w) {
            let (px, py) = (x as i64 * 16 + 8, y as i64 * 16 + 8); // centro do pixel
            let (u, v, w) = (edge(b, c, px, py), edge(c, a, px, py), edge(a, b, px, py));
            if u < ta || v < tb || w < tc { continue; }
            let z = (u as f32 * a.z + v as f32 * b.z + w as f32 * c.z) / area as f32;
            let i = y as usize * t.w + x as usize;
            if z < t.depth[i] { t.depth[i] = z; t.color[i] = color; n += 1; }
        }
    }
    n
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn fan_covers_each_pixel_once() {
        let v = |x, y, z| Vert { x, y, z };
        let q = [v(0, 0, 1.0), v(256, 0, 1.0), v(256, 256, 1.0), v(0, 256, 1.0)];
        for m in [(100, 37), (128, 128), (8, 8), (201, 90)] {
            let n: usize = (0..4).map(|i| raster(&mut Target::new(16, 16), v(m.0, m.1, 1.0), q[i], q[(i + 1) % 4], 1)).sum();
            assert_eq!(n, 256);
        }
        let mut t = Target::new(16, 16);
        assert!(raster(&mut t, v(0, 0, 5.0), v(256, 0, 5.0), v(0, 256, 5.0), 1) > 0);
        assert_eq!(raster(&mut t, v(0, 0, 9.0), v(256, 0, 9.0), v(0, 256, 9.0), 2), 0);
        assert_eq!(raster(&mut t, v(-99, -99, 1.0), v(-50, -99, 1.0), v(-99, -50, 1.0), 2), 0);
    }
}
