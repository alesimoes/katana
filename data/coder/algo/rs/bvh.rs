// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Hierarquia de caixas (BVH) para raio contra triangulos: mediana no eixo mais longo, cruzamento de Moller e Trumbore.

pub type V3 = [f32; 3];
pub type Tri = [V3; 3];
fn sub(a: V3, b: V3) -> V3 { [a[0] - b[0], a[1] - b[1], a[2] - b[2]] }
fn dot(a: V3, b: V3) -> f32 { a[0] * b[0] + a[1] * b[1] + a[2] * b[2] }
fn cross(a: V3, b: V3) -> V3 { [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]] }

/// Distancia ao longo de d.
pub fn ray_triangle(o: V3, d: V3, t: &Tri) -> Option<f32> {
    let (e1, e2) = (sub(t[1], t[0]), sub(t[2], t[0]));
    let p = cross(d, e2);
    let det = dot(e1, p);
    if det.abs() < 1e-12 { return None; } // paralelo
    let s = sub(o, t[0]);
    let u = dot(s, p) / det;
    let q = cross(s, e1);
    let v = dot(d, q) / det;
    let x = dot(e2, q) / det;
    (u >= 0.0 && v >= 0.0 && u + v <= 1.0 && x > 1e-6).then_some(x)
}
enum Kind { Leaf(Vec<usize>), Inner(Box<Node>, Box<Node>) }
struct Node { lo: V3, hi: V3, kind: Kind }
pub struct Bvh<'a> { tris: &'a [Tri], root: Node }

fn build(tris: &[Tri], mut ids: Vec<usize>) -> Node {
    let (mut lo, mut hi) = ([f32::INFINITY; 3], [f32::NEG_INFINITY; 3]);
    for p in ids.iter().flat_map(|&i| &tris[i]) { for k in 0..3 { lo[k] = lo[k].min(p[k]); hi[k] = hi[k].max(p[k]); } }
    if ids.len() <= 4 { return Node { lo, hi, kind: Kind::Leaf(ids) }; }
    let k = (0..3).max_by(|&a, &b| (hi[a] - lo[a]).total_cmp(&(hi[b] - lo[b]))).unwrap();
    let key = |i: usize| tris[i][0][k] + tris[i][1][k] + tris[i][2][k];
    let m = ids.len() / 2;
    ids.select_nth_unstable_by(m, |&a, &b| key(a).total_cmp(&key(b)));
    let right = ids.split_off(m);
    Node { lo, hi, kind: Kind::Inner(Box::new(build(tris, ids)), Box::new(build(tris, right))) }
}
impl Node {
    fn enter(&self, o: V3, inv: V3, best: f32) -> Option<f32> {
        let (mut t0, mut t1) = (0f32, best);
        for k in 0..3 { let (a, b) = ((self.lo[k] - o[k]) * inv[k], (self.hi[k] - o[k]) * inv[k]); t0 = t0.max(a.min(b)); t1 = t1.min(a.max(b)); }
        (t0 <= t1).then_some(t0)
    }
}
impl<'a> Bvh<'a> {
    pub fn new(tris: &'a [Tri]) -> Self { Bvh { tris, root: build(tris, (0..tris.len()).collect()) } }
    /// (distancia, indice) do triangulo mais proximo.
    pub fn hit(&self, o: V3, d: V3) -> Option<(f32, usize)> {
        let (inv, mut best, mut stack) = (d.map(|x| 1.0 / x), None, vec![&self.root]);
        while let Some(n) = stack.pop() {
            let far = best.map_or(f32::INFINITY, |b: (f32, usize)| b.0);
            if n.enter(o, inv, far).is_none() { continue; }
            match &n.kind {
                Kind::Leaf(ids) => for &i in ids { if let Some(t) = ray_triangle(o, d, &self.tris[i]) { if best.map_or(true, |b| t < b.0) { best = Some((t, i)); } } },
                Kind::Inner(a, b) => {
                    let near = |n: &Node| n.enter(o, inv, far).unwrap_or(f32::INFINITY);
                    if near(a) <= near(b) { stack.push(b); stack.push(a); } else { stack.push(a); stack.push(b); } // o mais perto sai primeiro
                }
            }
        }
        best
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn matches_brute_force() {
        let mut s = 1u32;
        let mut v = |r: f32| -> V3 { std::array::from_fn(|_| { s = s.wrapping_mul(1103515245).wrapping_add(12345); (((s >> 8) % 20001) as f32 / 10000.0 - 1.0) * r }) };
        let tris: Vec<Tri> = (0..500).map(|_| { let c = v(10.0); std::array::from_fn(|_| { let p = v(1.0); [c[0] + p[0], c[1] + p[1], c[2] + p[2]] }) }).collect();
        let b = Bvh::new(&tris);
        for _ in 0..500 {
            let (o, d) = (v(15.0), v(1.0));
            let e = tris.iter().filter_map(|t| ray_triangle(o, d, t)).min_by(f32::total_cmp);
            assert_eq!(b.hit(o, d).map(|h| h.0), e);
        }
        assert_eq!(ray_triangle([0.2, 0.2, 0.0], [0.0, 0.0, 1.0], &[[0.0, 0.0, 5.0], [1.0, 0.0, 5.0], [0.0, 1.0, 5.0]]), Some(5.0));
    }
}
