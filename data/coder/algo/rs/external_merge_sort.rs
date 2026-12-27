// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Ordenacao externa de linhas: sequencias ordenadas do tamanho da memoria em arquivos temporarios, intercaladas com um heap.
//! Uma passada de intercalacao: com sequencias demais para os arquivos abertos, intercale em grupos.
use std::cmp::Reverse;
use std::collections::BinaryHeap;
use std::fs::{self, File};
use std::io::{self, BufRead, BufReader, BufWriter, Write};
use std::path::{Path, PathBuf};

struct TempFiles(Vec<PathBuf>);
impl Drop for TempFiles { fn drop(&mut self) { for p in &self.0 { let _ = fs::remove_file(p); } } } // apaga tambem em caso de erro

/// Ordena as linhas de `input` em `output`, com ate `mem` linhas na memoria; `tmp` = pasta para os temporarios.
pub fn external_sort(input: impl BufRead, output: impl Write, mem: usize, tmp: &Path) -> io::Result<()> {
    let (mut runs, mut lines) = (TempFiles(Vec::new()), input.lines());
    loop {
        let mut chunk = lines.by_ref().take(mem).collect::<io::Result<Vec<String>>>()?;
        if chunk.is_empty() { break; }
        chunk.sort_unstable();
        let path = tmp.join(format!("sort-{}-{}.run", std::process::id(), runs.0.len()));
        let mut w = BufWriter::new(File::options().write(true).create_new(true).open(&path)?);
        runs.0.push(path);
        for l in &chunk { writeln!(w, "{l}")?; }
        w.flush()?;
    }
    let mut readers = runs.0.iter().map(|p| Ok(BufReader::new(File::open(p)?).lines())).collect::<io::Result<Vec<_>>>()?;
    let mut heap = BinaryHeap::new();
    for (i, r) in readers.iter_mut().enumerate() { if let Some(l) = r.next() { heap.push(Reverse((l?, i))); } }
    let mut out = BufWriter::new(output);
    while let Some(Reverse((l, i))) = heap.pop() {
        writeln!(out, "{l}")?;
        if let Some(n) = readers[i].next() { heap.push(Reverse((n?, i))); }
    }
    out.flush()
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn sorts() {
        for (n, mem) in [(0u32, 10), (10, 10), (11, 10), (3000, 100)] {
            let mut v: Vec<String> = (0..n).map(|i| format!("{:x}", i.wrapping_mul(2654435761) >> 12)).collect();
            let text: String = v.iter().map(|l| format!("{l}\n")).collect();
            let mut out = Vec::new();
            external_sort(text.as_bytes(), &mut out, mem, &std::env::temp_dir()).unwrap();
            v.sort();
            assert_eq!(String::from_utf8(out).unwrap(), v.iter().map(|l| format!("{l}\n")).collect::<String>());
        }
    }
}
