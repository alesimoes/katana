// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Reta de Bresenham: so inteiros, todos os octantes, inclui as pontas.

pub fn line((mut x, mut y): (i32, i32), (x1, y1): (i32, i32), mut plot: impl FnMut(i32, i32)) {
    let (dx, dy) = ((x1 - x).abs(), -(y1 - y).abs());
    let (sx, sy) = (if x < x1 { 1 } else { -1 }, if y < y1 { 1 } else { -1 });
    let mut err = dx + dy;
    loop {
        plot(x, y);
        if (x, y) == (x1, y1) { return; }
        let e = 2 * err;
        if e >= dy { err += dy; x += sx; }
        if e <= dx { err += dx; y += sy; }
    }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn all_octants() {
        for x in -9i32..=9 { for y in -9i32..=9 {
            let mut p = Vec::new();
            line((3, -2), (3 + x, y - 2), |a, b| p.push((a, b)));
            let m = x.abs().max(y.abs());
            assert!(p.len() as i32 == m + 1 && p[0] == (3, -2) && p[p.len() - 1] == (3 + x, y - 2));
            assert!(p.iter().all(|&(a, b)| 2 * (x * (b + 2) - y * (a - 3)).abs() <= m)); // a no maximo meio pixel da reta
        } }
    }
}
