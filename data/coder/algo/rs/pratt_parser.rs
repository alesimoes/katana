// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Analisador de expressoes por precedencia (Pratt): numeros, + - * / ^, menos unario e parenteses. Avalia direto.

struct Parser<'a> { s: &'a [u8], i: usize }

/// (forca a esquerda, forca a direita); direita menor = associa a direita.
fn power(op: u8) -> Option<(u8, u8)> {
    match op { b'+' | b'-' => Some((10, 11)), b'*' | b'/' => Some((20, 21)), b'^' => Some((41, 40)), _ => None }
}
impl Parser<'_> {
    fn peek(&mut self) -> Option<u8> {
        while self.s.get(self.i).map_or(false, |c| c.is_ascii_whitespace()) { self.i += 1; }
        self.s.get(self.i).copied()
    }
    fn expr(&mut self, min: u8, depth: u32) -> Result<f64, String> {
        if depth > 200 { return Err("expressao funda demais".into()); }
        let mut a = match self.peek() {
            Some(b'(') => {
                self.i += 1;
                let v = self.expr(0, depth + 1)?;
                if self.peek() != Some(b')') { return Err("falta )".into()); }
                self.i += 1;
                v
            }
            Some(b'-') => { self.i += 1; -self.expr(30, depth + 1)? } // entre * e ^: -2^2 = -4
            Some(c) if c.is_ascii_digit() || c == b'.' => {
                let start = self.i;
                while self.s.get(self.i).map_or(false, |c| c.is_ascii_digit() || *c == b'.') { self.i += 1; }
                std::str::from_utf8(&self.s[start..self.i]).unwrap().parse::<f64>().map_err(|e| e.to_string())?
            }
            _ => return Err(format!("esperado um valor na posicao {}", self.i)),
        };
        while let Some(op) = self.peek() {
            let Some((left, right)) = power(op) else { break };
            if left < min { break; }
            self.i += 1;
            let b = self.expr(right, depth + 1)?;
            a = match op { b'+' => a + b, b'-' => a - b, b'*' => a * b, b'/' => a / b, _ => a.powf(b) };
        }
        Ok(a)
    }
}
pub fn eval(text: &str) -> Result<f64, String> {
    let mut p = Parser { s: text.as_bytes(), i: 0 };
    let v = p.expr(0, 0)?;
    if p.peek().is_some() { return Err(format!("sobra texto na posicao {}", p.i)); }
    Ok(v)
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn precedence_and_errors() {
        for (t, v) in [("1 + 2 * 3", 7.0), ("(1+2)*3", 9.0), ("10-4-3", 3.0), ("2^3^2", 512.0), ("-2^2", -4.0), ("2*-3", -6.0), ("2^-1", 0.5), ("8/4/2", 1.0)] { assert_eq!(eval(t), Ok(v), "{t}"); }
        for t in ["", "1+", "(1", "1 2", "*3", ")", "."] { assert!(eval(t).is_err(), "{t}"); }
        assert!(eval(&"(".repeat(5000)).is_err());
    }
}
