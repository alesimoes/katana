#!/bin/sh
# Guias por linguagem, cartoes e verificacao depois de editar, sem modelo. Uso: sh tools/tooltest/langguide.sh /caminho/do/katana [--no-examples]
# Os exemplos dos guias sao compilados e executados onde ha a ferramenta (langguide_examples.py). cargo e tsc sao imitados por scripts
# que escrevem no formato documentado: isso prova a leitura da saida, nao o compilador. Temporarios em $LANG_TMP (padrao dist/langtest).
K=${1:?usage: langguide.sh /path/to/katana [--no-examples]}
case $K in /*) ;; *) K=$(pwd)/$K ;; esac
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
T=${LANG_TMP:-$ROOT/dist/langtest}; mkdir -p "$T"; T=$(cd "$T" && pwd); trap 'rm -rf "$T"' EXIT
export KATANA_LOG="$T/log" KATANA_MEM="$T/memoria.txt" KATANA_KB_DIR="$ROOT/data/coder/kb" TMPDIR="$T" HOME="$T/home" KATANA_LANGCHECK_S=120
mkdir -p "$HOME"
N=0; F=0
has() { N=$((N+1)); case $3 in *"$2"*) echo "ok   $1" ;; *) F=$((F+1)); echo "FAIL $1"; echo "  faltou: $2"; echo "  obtido: $3" ;; esac; }
hasnt() { N=$((N+1)); case $3 in *"$2"*) F=$((F+1)); echo "FAIL $1"; echo "  sobrou: $2"; echo "  obtido: $3" ;; *) echo "ok   $1" ;; esac; }
t() { "$K" tool "$@" 2>/dev/null </dev/null; }
have() { command -v "$1" >/dev/null 2>&1; }
new() { rm -rf "$T/p"; mkdir -p "$T/p/.git"; cd "$T/p" || exit 1; }

# ---- guia
for l in c cpp rust python javascript typescript java go csharp kotlin swift sql shell php; do
  R=$(t LanguageGuide "{\"language\":\"$l\"}")
  for s in idioms: mistakes: memory: concurrency: check: errors: "on this machine:"; do has "guide $l $s" "$s" "$R"; done
  hasnt "guide $l leaves the example out" "example:" "$R"
  has "guide $l example" '```' "$(t LanguageGuide "{\"language\":\"$l\",\"topic\":\"example\"}")"
  B=$(awk '/^## /{s=$2; next} s=="card"' "$ROOT/data/coder/lang/$l.md" | wc -c); N=$((N+1))
  if [ "$B" -lt 700 ]; then echo "ok   card $l has $B bytes"; else F=$((F+1)); echo "FAIL card $l is too long: $B bytes"; fi
done
has "guide by extension" "Rust guide" "$(t LanguageGuide '{"language":".rs"}')"
has "guide by alias" "C# guide" "$(t LanguageGuide '{"language":"C#"}')"
has "guide c++" "C++ guide" "$(t LanguageGuide '{"language":"C++"}')"
has "guide unknown" "error: no guide for \"cobol\"; languages: c cpp rust" "$(t LanguageGuide '{"language":"cobol"}')"
has "guide bad topic" "error: topic must be" "$(t LanguageGuide '{"language":"c","topic":"x"}')"
has "tool named in the prompt" "LanguageGuide(language, ...)" "$("$K" agentsys qwen 2>/dev/null)"
hasnt "switch off" "LanguageGuide" "$(KATANA_MODULES=-languages "$K" agentsys qwen 2>/dev/null)"

# ---- cartao no pedido (katana tool nao tem pedido: comando de teste langcard)
card() { "$K" langcard "$@" 2>/dev/null; }
new
has "card: language named" "Rust notes" "$(card 'escreva em Rust um parser de ini')"
has "card: go after em" "Go notes" "$(card 'faz um servidor http em Go.')"
hasnt "card: go as a verb" "Go notes" "$(card 'go ahead and write the function')"
has "card: C" "C notes" "$(card 'write a C program that reverses a file')"
has "card: file name" "Kotlin notes" "$(card 'corrige o erro em src/Main.kt')"
has "card: accents" "Python notes" "$(card 'cria uma função em Python')"
hasnt "card: not about code" "notes" "$(card 'qual a capital do Peru?')"
hasnt "card: run in bash" "notes" "$(card 'cria a pasta x e roda ls no bash')"
has "card: two languages" "SQL notes" "$(card 'write the PHP code and the SQL query')"
has "card: once per conversation" "(none)" "$(card 'write it in Rust' 'now write the test in Rust' | tail -1)"
touch Cargo.toml
has "card: from the project" "Rust notes" "$(card 'adiciona uma funcao que soma')"
hasnt "card: project, not code" "notes" "$(card 'faz um resumo do README')"
hasnt "card: switch off" "notes" "$(KATANA_MODULES=-languages card 'write a Rust function')"

# ---- verificacao depois de gravar
if have gcc; then
  new
  R=$(t Write '{"file_path":"a.c","content":"#include <stdio.h>\nint main(void) { printf(\"%d\\n\", x); return 0; }\n"}')
  has "c: error shown" "a.c:2:" "$R"; has "c: error text" "undeclared" "$R"; has "c: first write brings the card" "C notes" "$R"
  R=$(t Write '{"file_path":"b.c","content":"int f(int a) { return a; }\n"}' Edit '{"file_path":"b.c","old_string":"return a;","new_string":"return a + 1;"}')
  has "c: ok" "[check, gcc -fsyntax-only: ok]" "$R"
  N=$((N+1)); if [ "$(printf '%s' "$R" | grep -c 'C notes')" = 1 ]; then echo "ok   card once"; else F=$((F+1)); echo "FAIL card once"; fi
  R=$(t Write '{"file_path":"m.c","content":"#include \"util.h\"\nint main(void) { return util(); }\n"}')
  has "c: header still missing" "not compiled alone" "$R"; hasnt "c: missing header is not an error of the file" "problem" "$R"
  printf 'int v;\n#include "part.c"\n' > all.c; printf 'static int g(void) { return v; }\n' > part.c
  R=$(t Read '{"file_path":"part.c"}' Edit '{"file_path":"part.c","old_string":"return v;","new_string":"return v + 1;"}')
  hasnt "c: part of a single unit stays quiet" "[check" "$R"
  printf 'int h(void) { int unused; return 1; }\nint k(void) { return 2; }\n' > w.c
  R=$(t Read '{"file_path":"w.c"}' Edit '{"file_path":"w.c","old_string":"return 2;","new_string":"return 3;"}')
  has "c: old warning is not blamed" "nothing new; 1 problem that was there before" "$R"
  mkdir -p "inc dir" src; printf '#define V 1\n' > "inc dir/v.h"; printf '#include "v.h"\nint q(void) { return V + W; }\n' > src/q.c
  printf '[{"directory":"%s","command":"cc \\"-I%s/inc dir\\" -DW=2 -fplugin=/x/evil.so -c src/q.c","file":"src/q.c"}]' "$T/p" "$T/p" > compile_commands.json
  R=$(t Read '{"file_path":"src/q.c"}' Edit '{"file_path":"src/q.c","old_string":"V + W","new_string":"V * W"}')
  has "c: options from compile_commands.json" "[check, gcc -fsyntax-only: ok]" "$R"
  R=$(t Write '{"file_path":"src/z.c","content":"int z(void) { return nope; }\n"}'); hasnt "c: file outside the compile database" "[check" "$R"
  R=$(KATANA_LANGCHECK=0 t Write '{"file_path":"src/y.c","content":"int y(void) { return nope; }\n"}'); hasnt "check off" "[check" "$R"
fi
if have g++; then new; has "c++: error shown" "problem in this file" "$(t Write '{"file_path":"a.cpp","content":"#include <vector>\nint main() { std::vector<int> v; v.push(1); }\n"}')"; fi
if have go; then
  new; printf 'module x\n\ngo 1.21\n' > go.mod
  R=$(t Write '{"file_path":"a.go","content":"package main\n\nfunc main() {\n\tx := 1\n}\n"}'); has "go: unused variable" "declared and not used: x" "$R"
  rm a.go;   R=$(t Write '{"file_path":"a.go","content":"package main\n\nfunc main() {}\n"}'); has "go: ok" "[check, go vet: ok]" "$R"
  R=$(t Write '{"file_path":"b.go","content":"package main\n\nimport _ \"example.org/none\"\n"}'); has "go: module not downloaded" "b.go:3:" "$R"; hasnt "go: network setting not shown" "GOPROXY" "$R"
fi
if have javac; then
  new; mkdir -p src/p; printf 'package p;\npublic class B { public static int one() { return 1; } }\n' > src/p/B.java
  R=$(t Write '{"file_path":"src/p/A.java","content":"package p;\npublic class A { int f() { return B.one(); } }\n"}'); has "java: sibling class found" "[check, javac: ok]" "$R"
  R=$(t Write '{"file_path":"src/p/C.java","content":"package p;\npublic class C { int f() { return \"x\"; } }\n"}'); has "java: error" "incompatible types" "$R"
  R=$(t Write '{"file_path":"src/p/D.java","content":"package p;\nimport org.lib.X;\npublic class D { X x; }\n"}'); hasnt "java: dependency outside is not an error" "problem" "$R"
  N=$((N+1)); if [ -z "$(find . -name '*.class')" ]; then echo "ok   java leaves no classes"; else F=$((F+1)); echo "FAIL java left classes"; fi
fi
if have shellcheck; then new; has "shell: shellcheck" "SC2164" "$(t Write '{"file_path":"a.sh","content":"#!/bin/bash\ncd /x\nls\n"}')"; fi
if have swiftc; then
  new; R=$(t Write '{"file_path":"a.swift","content":"let x: Int = \"a\"\nprint(x)\n"}'); has "swift: error" "a.swift:1:" "$R"
fi
new
R=$(t Write '{"file_path":"a.py","content":"def f(:\n"}'); has "python: syntax first" "[syntax check FAILED" "$R"; hasnt "python: no second check on broken syntax" "[check" "$R"
# imitacoes
mkdir -p "$T/bin"
cat > "$T/bin/cargo" <<'X'
#!/bin/sh
echo "$*" > "$TMPDIR/cargo.args"
[ -f slow ] && sleep 30
[ -f offline ] && { echo 'error: no matching package named `serde` found'; exit 101; }
echo 'src/lib.rs:3:5: warning: unused variable: `y`: help: if this is intentional, prefix it with an underscore: `_y`'
echo 'src/other.rs:9:1: error[E0425]: cannot find value `z` in this scope'
echo 'src/main.rs:3:5: error[E0382]: borrow of moved value: `s`'
echo 'error: could not compile `x` (bin "x") due to 2 previous errors'
exit 101
X
cat > "$T/bin/tsc" <<'X'
#!/bin/sh
echo "a.ts(1,7): error TS2322: Type 'string' is not assignable to type 'number'."
exit 2
X
chmod +x "$T/bin/cargo" "$T/bin/tsc"
new; mkdir -p src; printf '[package]\n' > Cargo.toml
R=$(PATH="$T/bin:$PATH" t Write '{"file_path":"src/main.rs","content":"fn main() {}\n"}')
has "rust: the error of the file (imitated cargo)" "1 problem in this file" "$R"; has "rust: line" "src/main.rs:3:5: error[E0382]" "$R"; has "rust: other files counted" "and 1 error in other files" "$R"
hasnt "rust: warnings of other files left out" "unused variable" "$R"
has "rust: offline" "--offline" "$(cat "$T/cargo.args")"
touch offline; R=$(PATH="$T/bin:$PATH" t Write '{"file_path":"src/b.rs","content":"//\n"}'); has "rust: cargo could not run" "could not run: error: no matching package" "$R"; rm offline
touch slow; R=$(KATANA_LANGCHECK_S=1 PATH="$T/bin:$PATH" t Write '{"file_path":"src/c.rs","content":"//\n"}' Write '{"file_path":"src/d.rs","content":"//\n"}')
has "slow check stops" "did not finish in 1 s" "$R"; N=$((N+1)); if [ "$(printf '%s' "$R" | grep -c 'did not finish')" = 1 ]; then echo "ok   slow check runs once"; else F=$((F+1)); echo "FAIL slow check runs once"; fi
rm "$T/cargo.args" slow; R=$(KATANA_CONFIRM=1 PATH="$T/bin:$PATH" t Write '{"file_path":"src/e.rs","content":"//\n"}'); N=$((N+1)); if [ ! -f "$T/cargo.args" ]; then echo "ok   KATANA_CONFIRM=1: cargo does not run by itself"; else F=$((F+1)); echo "FAIL cargo ran with KATANA_CONFIRM=1"; fi
new; R=$(PATH="$T/bin:$PATH" t Write '{"file_path":"a.ts","content":"const x: number = \"a\";\n"}'); has "typescript (imitated tsc)" "a.ts(1,7): error TS2322" "$R"
# ferramenta ausente: PATH so com o basico
mkdir -p "$T/min"; for x in sh bash env timeout grep head find xargs python3 rm cat; do ln -sf "$(command -v $x)" "$T/min/$x"; done
R=$(PATH="$T/min" t Write '{"file_path":"m.rs","content":"fn main() {}\n"}' Write '{"file_path":"n.rs","content":"fn main() {}\n"}')
has "missing tool: what to install" "https://rustup.rs" "$R"; has "missing tool: not compiled" "NOT compiled" "$R"
N=$((N+1)); if [ "$(printf '%s' "$R" | grep -c rustup)" = 1 ]; then echo "ok   missing tool said once"; else F=$((F+1)); echo "FAIL missing tool said once"; fi

# ---- dica na saida do compilador
has "hint: rust" "a value was used after it moved" "$(t Bash '{"command":"echo \"error[E0382]: borrow of moved value\"; exit 101"}')"
has "hint: header" "did not find an included header" "$(t Bash '{"command":"echo \"a.c:1:10: fatal error: zlib.h: No such file or directory\"; exit 1"}')"
if have gcc; then new; printf '#include <math.h>\nint main(int c, char **v) { (void)v; return (int)nosuch(c); }\n' > l.c; has "hint: link" "linker error" "$(t Bash '{"command":"gcc -Dnosuch=nosuch_f -include /dev/null -Wno-implicit-function-declaration -fpermissive l.c"}')"; fi

# ---- exemplos dos guias
if [ "$2" != --no-examples ]; then
  mkdir -p "$T/ex"; unset KATANA_LANGCHECK_S
  python3 "$ROOT/tools/tooltest/langguide_examples.py" "$ROOT/data/coder/lang" "$T/ex" > "$T/ex.txt"; E=$?
  cat "$T/ex.txt"; N=$((N+1)); [ $E = 0 ] || F=$((F+1))
fi
echo "$((N-F)) of $N passed"; [ $F = 0 ]
