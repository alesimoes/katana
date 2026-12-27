#!/bin/sh
# Testa `katana targets`, os modelos de projeto, as skills build-*, as dicas de compilacao e o Rust no indice de codigo, sem modelo:
#   sh tools/tooltest/targets.sh /caminho/do/katana
# O que depende de um programa que a maquina nao tem (mingw, Rust, Mac, ssh) usa programas FALSOS: isso confere o caminho do script e do
# detector, nao que o codigo compila para aquele sistema. Os alvos com compilador de verdade sao compilados de verdade (targets try).
K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
REPO=$(cd "$(dirname "$0")/../.." && pwd)
[ -x "$K" ] || { echo "uso: $0 <binario katana>"; exit 2; }
REAL_HOME=$HOME
SDK=${ANDROID_HOME:-$REAL_HOME/Android/Sdk}
T=$(mktemp -d) || exit 2
trap 'rm -rf "${T:?}"' EXIT
HOME=$T/home; export HOME; mkdir -p "$HOME" "$T/w"
KATANA_LOG=$T/log; export KATANA_LOG
unset MAC_HOST ANDROID_NDK_HOME ANDROID_NDK_ROOT ANDROID_HOME ANDROID_SDK_ROOT ANDROID_API CC
cd "$T/w" || exit 2
N=0; BAD=0; out=
ok()   { N=$((N+1)); echo "ok   $1"; }
fail() { N=$((N+1)); BAD=$((BAD+1)); echo "FAIL $1"; echo "     got: $(printf '%s' "$out" | head -c 900 | tr '\n' '|')"; }
has()  { case "$out" in *"$2"*) ok "$1";; *) fail "$1 (missing: $2)";; esac; }
hasnt(){ case "$out" in *"$2"*) fail "$1 (unexpected: $2)";; *) ok "$1";; esac; }
tool() { out=$("$K" tool "$1" "$2" 2>/dev/null); }
fake() { mkdir -p "$1"; cat > "$1/$2"; chmod +x "$1/$2"; }
have() { command -v "$1" >/dev/null 2>&1; }

if have python3; then out=$(python3 "$REPO/tools/targets/embed.py" --check); has "modelos embutidos em dia" "ok"; fi
# ---------------- estado, com e sem as ferramentas ----------------
tool Targets '{}'; has "status: tabela" "windows-x86_64"; has "status: diz que nao compilou" "nothing was compiled"; has "status: skills" "build-android"
hasnt "status: sem NDK nesta HOME" "NDK /"
if [ "$(uname -s)" = Linux ]; then has "status: Apple exige Mac" "run only on a Mac"; has "status: ios" "a Mac with Xcode"; fi
tool Targets '{"action":"show"}'; has "show sem alvo" "error: show needs target"
tool Targets '{"action":"show","target":"amiga"}'; has "alvo desconhecido" "error: unknown target"
tool Targets '{"action":"dance"}'; has "acao desconhecida" "error: unknown action"
fake "$T/win" x86_64-w64-mingw32-gcc <<'XX'
#!/bin/sh
exec gcc $(for a in "$@"; do case "$a" in -static) ;; *) printf '%s ' "$a";; esac; done)
XX
out=$(PATH="$T/win:$PATH" "$K" targets show windows-x86_64); has "mingw achado" "C: ready"; has "mingw: comando" "x86_64-w64-mingw32-gcc -O2 -Wall -static -o app.exe main.c"
mkdir -p "$HOME/Android/Sdk/ndk/9.1.2/toolchains/llvm/prebuilt/x/bin" "$HOME/Android/Sdk/ndk/27.0.1/toolchains/llvm/prebuilt/x/bin"
printf '#!/bin/sh\n' | tee "$HOME/Android/Sdk/ndk/27.0.1/toolchains/llvm/prebuilt/x/bin/aarch64-linux-android24-clang" > /dev/null; chmod +x "$HOME/Android/Sdk/ndk/27.0.1/toolchains/llvm/prebuilt/x/bin/aarch64-linux-android24-clang"
tool Targets '{"action":"status","target":"android"}'; has "NDK: a versao maior, nao a ultima em ordem alfabetica" "ndk/27.0.1"; has "NDK: sem o compilador da API" "no compiler for API 24"; has "apk: faltam as build-tools" "build-tools;"
rm -rf "$HOME/Android"
# Rust falso: rustc com um sysroot que so tem dois alvos; cargo que "compila" com o ligador que recebeu
SR=$T/sysroot; mkdir -p "$SR/lib/rustlib/x86_64-unknown-linux-gnu/lib" "$SR/lib/rustlib/aarch64-unknown-linux-gnu/lib"
fake "$T/rust" rustc <<XX
#!/bin/sh
case "\$*" in *sysroot*) echo "$SR";; *) echo "rustc 1.99.0 (fake)";; esac
XX
fake "$T/rust" rustup <<'XX'
#!/bin/sh
echo x86_64-unknown-linux-gnu; echo aarch64-unknown-linux-gnu
XX
fake "$T/rust" cargo <<'XX'
#!/bin/sh
while [ $# -gt 0 ]; do [ "$1" = --target ] && t=$2; shift; done
v=CARGO_TARGET_$(echo "$t" | tr 'a-z-' 'A-Z_')_LINKER; eval "cc=\${$v:?no linker for $t}"
mkdir -p "target/$t/release"; printf '#include <stdio.h>\nint main(void){puts("hello from fake cargo");return 0;}\n' > target/x.c
exec "$cc" -o "target/$t/release/hello" target/x.c
XX
if [ "$(uname -sm)" = "Linux x86_64" ] && have gcc; then
  out=$(PATH="$T/rust:$PATH" "$K" targets show linux-x86_64); has "rust: pronto" "CARGO_TARGET_X86_64_UNKNOWN_LINUX_GNU_LINKER="
  out=$(PATH="$T/rust:$T/win:$PATH" "$K" targets show windows-x86_64); has "rust: falta o alvo" "rustup target add x86_64-pc-windows-gnu"
  out=$(PATH="$T/rust:$PATH" "$K" targets try linux-x86_64 rust); has "rust falso: o build.sh passa o ligador do alvo" "ok   Rust linux-x86_64"
fi
# ---------------- projeto minimo ----------------
tool Targets '{"action":"new","path":"p1"}'; has "new sem lang" "error: new needs lang"
tool Targets '{"action":"new","lang":"c","path":"Bad Name"}'; has "new: nome invalido" "cannot be the program name"
tool Targets '{"action":"new","lang":"rust","path":"test"}'; has "new: nome reservado" "cannot be the program name"
tool Targets '{"action":"new","lang":"c","path":"my-app"}'; has "new c" "Project my-app (C) written"; has "new c: diz como testar" "make test"
[ -f my-app/src/main.c ] && [ -f my-app/.gitignore ] && [ ! -f my-app/Cargo.toml ] && ok "new c: arquivos" || fail "new c: arquivos"
out=$(grep -rn '@NAME@\|@IDENT@\|@LANG@' my-app); [ -z "$out" ] && ok "new: nada por trocar" || fail "new: nada por trocar"
out=$(cat my-app/android/AndroidManifest.xml); has "new: id do pacote sem traco" 'package="com.example.myapp"'
echo mine > my-app/src/main.c
tool Targets '{"action":"new","lang":"rust","path":"my-app","name":"other"}'; has "new nao sobrescreve" "already exists and nothing was written"
[ "$(cat my-app/src/main.c)" = mine ] && [ ! -f my-app/Cargo.toml ] && ok "new: a pasta ficou como estava" || fail "new: a pasta ficou como estava"
tool Targets '{"action":"new","lang":"rust","path":"r1"}'; has "new rust" "Project r1 (Rust) written"; has "new rust: cargo test" "cargo test"
tool Targets '{"action":"ci","path":"."}'; has "ci sem build.sh" "has no build.sh"
tool Targets '{"action":"ci","path":"r1"}'; has "ci" "Nothing runs until the user pushes"; [ -f r1/.github/workflows/build.yml ] && ok "ci: arquivo" || fail "ci: arquivo"
if have python3 && python3 -c 'import yaml' 2>/dev/null; then out=$(python3 -c 'import yaml,sys; print(sorted(yaml.safe_load(open("r1/.github/workflows/build.yml"))["jobs"]))' 2>&1); has "ci: yaml valido" "['apple', 'linux-windows-android']"; fi
if have python3; then out=$(python3 -c 'import tomllib; d=tomllib.load(open("r1/Cargo.toml","rb")); print(d["package"]["name"], d["bin"][0]["path"])' 2>&1); has "Cargo.toml valido" "r1 src/main.rs"; fi
# ---------------- compilar de verdade ----------------
if have make && have cc; then
  tool Targets '{"action":"try","target":"native","lang":"c"}'; has "try nativo: roda" "; it ran"; has "try nativo: sem falha" "1 compiled, 0 failed"
  tool Targets '{"action":"new","lang":"c","path":"hello"}'; cd hello || exit 2
  out=$(make test 2>&1); has "modelo c: testes" "ok   a buffer that is too small returns 0"; hasnt "modelo c: sem avisos" "warning"
  out=$(sh build.sh plan9 2>&1); has "build.sh: alvo desconhecido" "unknown target plan9"
  if have aarch64-linux-gnu-gcc; then
    out=$(sh build.sh linux-arm64 2>&1); "$K" targets inspect dist/linux-arm64/hello > "$T/i"; out=$(cat "$T/i"); has "arm64: formato" "ELF, Linux arm64 program"
    if have qemu-aarch64 && [ -d /usr/aarch64-linux-gnu/lib ]; then out=$(sh build.sh linux-arm64 run 2>&1); has "arm64: roda no qemu" "hello from linux arm64"; fi
    out=$("$K" tool Bash '{"command":"./dist/linux-arm64/hello"}' 2>/dev/null); [ -e /proc/sys/fs/binfmt_misc/qemu-aarch64 ] || has "dica: programa de outro processador" "built for another system or processor"
  fi
  if [ "$(uname -s)" = Linux ]; then
    out=$(sh build.sh macos-arm64 2>&1); has "macos sem Mac: diz como" "MAC_HOST=user@mac"
    # Mac falso: uname diz Darwin, xcrun chama o gcc sem as opcoes da Apple
    fake "$T/mac" uname <<'XX'
#!/bin/sh
case "$1" in -m) echo arm64;; *) echo Darwin;; esac
XX
    fake "$T/mac" xcrun <<'XX'
#!/bin/sh
[ "$3" = --show-sdk-path ] && { echo /sdk; exit 0; }
shift 3; o=; while [ $# -gt 0 ]; do case "$1" in -arch|-framework) shift;; -m*-version-min=*|-fobjc-arc) ;; *.m) ;; *) o="$o $1";; esac; shift; done
case "$o" in *.app/*) exec gcc -shared -fPIC $o;; esac
exec gcc $o
XX
    fake "$T/mac" codesign <<'XX'
#!/bin/sh
exit 0
XX
    fake "$T/ssh" ssh <<XX
#!/bin/sh
echo "\$1" > "$T/sshhost"; mkdir -p "$T/machome"; cd "$T/machome" && HOME=$T/machome PATH="$T/mac:\$PATH" exec sh -c "\$2"
XX
    out=$(PATH="$T/ssh:$PATH" MAC_HOST=me@mac sh build.sh macos-arm64 2>&1); has "macos por ssh (falso): volta" "built on me@mac: dist/macos-arm64"
    [ -x dist/macos-arm64/hello ] && [ -f "$T/machome/katana-build/hello/src/main.c" ] && [ ! -e "$T/machome/katana-build/hello/dist/linux-arm64" ] && ok "macos por ssh (falso): arquivos" || fail "macos por ssh (falso): arquivos"
    out=$(PATH="$T/ssh:$PATH" MAC_HOST=me@mac sh build.sh ios-sim-arm64 2>&1); has "ios por ssh (falso)" "xcrun simctl install booted"; [ -f dist/ios-sim-arm64/hello.app/Info.plist ] && ok "ios (falso): Info.plist" || fail "ios (falso): Info.plist"
    out=$(PATH="$T/mac:$PATH" sh build.sh ios-arm64 2>&1); has "ios de aparelho: diz que nao esta assinado" "NOT signed"
    printf '#!/bin/sh\nexit 1\n' > "$T/ssh/ssh"; out=$(PATH="$T/ssh:$PATH" MAC_HOST=me@mac sh build.sh macos-arm64 2>&1); has "ssh que falha: erro claro" "the build on me@mac failed"; [ ! -e dist/macos-arm64 ] && ok "ssh que falha: sem resultado velho" || fail "ssh que falha: sem resultado velho"
  fi
  cd ..
fi
if [ -d "$SDK/ndk" ]; then
  out=$(ANDROID_HOME=$SDK "$K" targets try android c); has "android de verdade" "ok   C    android-arm64   ELF, Android arm64 program"; has "android: sem falha" ", 0 failed"
  if [ -d "$SDK/build-tools" ] && have java; then has "apk de verdade" "APK, Android package, signed, native code for arm64-v8a"; fi
else echo "(sem NDK em $SDK: Android nao foi compilado)"; fi
out=$(ls -d "${TMPDIR:-/tmp}"/katana-targets-* 2>/dev/null); [ -z "$out" ] && ok "try: pasta temporaria removida" || fail "try: pasta temporaria removida"
# ---------------- inspect ----------------
if have python3; then
  python3 - <<'XX'
import struct
pe = bytearray(512); pe[:2] = b"MZ"; pe[60:64] = struct.pack("<I", 128); pe[128:132] = b"PE\0\0"; pe[132:134] = struct.pack("<H", 0x8664); pe[128+24+68:128+24+70] = struct.pack("<H", 3)
open("a.exe", "wb").write(pe)
def macho(plat): return struct.pack("<8I", 0xFEEDFACF, 0x0100000C, 0, 2, 1, 24, 0, 0) + struct.pack("<6I", 0x32, 24, plat, 0, 0, 0) + bytes(64)
open("mac", "wb").write(macho(1)); open("ios", "wb").write(macho(2)); open("sim", "wb").write(macho(7))
open("cut", "wb").write(b"\x7fELF" + b"\xff" * 80); open("java.class", "wb").write(bytes.fromhex("cafebabe00000041") + bytes(80))
XX
  out=$("$K" targets inspect a.exe); has "inspect PE" "PE, Windows x86_64 console program"
  out=$("$K" targets inspect mac); has "inspect macOS" "Mach-O, macOS arm64 program"
  out=$("$K" targets inspect ios); has "inspect iOS" "iOS device arm64"
  out=$("$K" targets inspect sim); has "inspect simulador" "iOS simulator arm64"
  out=$("$K" targets inspect cut; echo "rc $?"); has "inspect ELF estragado nao quebra" "rc 0"
  out=$("$K" targets inspect java.class); has "inspect .class nao e Mach-O" "not a program"
fi
out=$("$K" targets inspect nada 2>&1); has "inspect sem arquivo" "error: cannot open"
# ---------------- skills ----------------
for s in linux windows macos android ios; do tool Skill "{\"skill\":\"build-$s\"}"; has "skill build-$s: plano" "Plan written from the skill"; has "skill build-$s: fim" "fail: "; done
tool Skill '{}'; has "skill: na lista" "- build-ios: Compile a C or Rust app for iPhone"
mkdir -p .katana/skills/build-ios; printf 'MY OWN STEPS\n' > .katana/skills/build-ios/SKILL.md
tool Skill '{"skill":"build-ios"}'; has "skill do usuario vence a embutida" "MY OWN STEPS"
tool Skill '{}'; out=$(printf '%s\n' "$out" | grep -c '^- build-ios'); has "skill: uma vez na lista" "1"
# ---------------- dicas ----------------
hint() { printf '%s\n' "$2" > msg; tool Bash "{\"command\":\"cat msg; ${4:-exit 1}\"}"; has "dica: $1" "$3"; }
if have gcc; then
  printf '#include <math.h>\n#include <stdio.h>\nint main(int c, char **v) { (void)v; printf("%%f", pow(c, 0.3)); return 0; }\n' > m.c
  tool Bash '{"command":"gcc m.c -o m"}'; has "dica gcc: -lm" "add -lm at the END"
  printf 'int f(void); int main(void) { return f(); }\n' > f.c; tool Bash '{"command":"gcc f.c -o f"}'; has "dica gcc: funcao do projeto" "f is used but no linked file defines it"
  printf 'int f(void) { return 0; }\n' > g.c; tool Bash '{"command":"gcc g.c -o g"}'; has "dica gcc: sem main" "no main function"
  tool Bash '{"command":"gcc f.c g.c g.c -o f"}'; has "dica gcc: definicao dupla" "f is defined in more than one file"
  printf '#include <windows.h>\nint main(void) { return 0; }\n' > w.c; tool Bash '{"command":"gcc w.c"}'; has "dica gcc: windows.h" "exists only on Windows"
  printf '#include <nao_existe_x.h>\n' > h.c; tool Bash '{"command":"gcc -c h.c"}'; has "dica gcc: cabecalho" "did not find the header nao_existe_x.h"
  printf 'int main(void) { uint32_t x = 0; return x; }\n' > u.c; tool Bash '{"command":"gcc u.c"}'; has "dica gcc: tipo" "comes from <stdint.h>"
  printf '#include <string.h>\nint main(void) { return strdup("a") == 0; }\n' > d.c; tool Bash '{"command":"gcc -std=c11 -Werror=implicit-function-declaration d.c"}'; has "dica gcc: strdup com c11" "-std=gnu11"
  tool Bash '{"command":"gcc g.c f.c -lbib_que_nao_ha"}'; has "dica ld: biblioteca" "did not find libbib_que_nao_ha"
  printf 'all:\n    echo x\n' > Makefile; tool Bash '{"command":"make"}'; has "dica make: tab" "must start with one TAB"
  printf 'all:\n\tx86_64-w64-mingw32-nada a.c\n' > Makefile; tool Bash '{"command":"make"}'; has "dica make: compilador que falta" "compiles for Windows and is not installed"
  tool Bash '{"command":"gcc f.c g.c -o f && ./f && echo passou"}'; hasnt "sem dica quando da certo" "[hint"
fi
have clang && { tool Bash '{"command":"clang -c h.c"}'; has "dica clang: cabecalho" "did not find the header nao_existe_x.h"; }
have cargo || { tool Bash '{"command":"cargo build"}'; has "dica: sem cargo" "Rust is not installed"; }
[ "$(uname -s)" = Darwin ] || { tool Bash '{"command":"xcrun clang a.c"}'; has "dica: xcrun fora do Mac" "exists only on a Mac"; }
hint "rust sem o alvo" "error[E0463]: can't find crate for \`std\`
  = note: the \`aarch64-linux-android\` target may not be installed" "rustup target add aarch64-linux-android"
hint "rust sem ligador" "error: linker \`x86_64-w64-mingw32-gcc\` not found" "needs the linker x86_64-w64-mingw32-gcc"
hint "rust com o ligador errado" "error: linking with \`cc\` failed: exit status: 1
  /usr/bin/ld: x.o: Relocations in generic ELF (EM: 183)
  x.o: file in wrong format" "CARGO_TARGET_"
hint "rust E0382" "error[E0382]: borrow of moved value: \`s\`
error[E0308]: mismatched types" "first error E0382"
hint "rust codigo sem frase propria" "error[E0072]: recursive type" "rustc --explain E0072"
hint "rust com erro de ligacao do C" "error: linking with \`cc\` failed: exit status: 1
  undefined reference to \`sqlite3_open'" "-lsqlite3"
hint "cargo fora da pasta" "error: could not find \`Cargo.toml\` in \`/tmp\` or any parent directory" "no Cargo.toml"
hint "lld: simbolo" "ld.lld: error: undefined symbol: __android_log_print
clang: error: linker command failed with exit code 1" "add -llog"
hint "Apple: simbolo" "Undefined symbols for architecture arm64:
  \"_deflate\", referenced from:
ld: symbol(s) not found" "add -lz"
hint "mingw: sockets" "x86_64-w64-mingw32-ld: a.o: undefined reference to \`__imp_WSAStartup'" "-lws2_32"
hint "mingw: cabecalho POSIX" "x86_64-w64-mingw32-gcc -c a.c
a.c:1:10: fatal error: sys/mman.h: No such file or directory" "does not exist on Windows"
hint "android: sem libpthread" "aarch64-linux-android24-clang a.c -lpthread
ld.lld: error: unable to find library -lpthread" "Remove -lpthread"
hint "cabecalho de biblioteca" "a.c:1:10: fatal error: curl/curl.h: No such file or directory" "libcurl4-openssl-dev"
hint "caminho comum continua com a dica antiga" "cat: x: No such file or directory" "a path in this command does not exist"
# ---------------- Rust no indice e no Edit ----------------
mkdir -p rs/src && cd rs || exit 2
printf '[package]\nname = "demo"\nversion = "0.1.0"\nedition = "2021"\n' > Cargo.toml
cat > src/shape.rs <<'XX'
pub trait Area {
    fn area(&self) -> f64;
}

pub struct Circle {
    pub r: f64,
    pub tag: u8,
}

pub enum Kind {
    Round,
    Flat(u8),
    Odd,
}

impl Circle {
    pub fn new(r: f64) -> Self {
        Circle { r, tag: 0 }
    }
}

impl Area for Circle {
    fn area(&self) -> f64 {
        twice!(self.r) * 3.14
    }
}

#[macro_export]
macro_rules! twice {
    ($e:expr) => {
        $e + $e
    };
}
XX
cat > src/main.rs <<'XX'
mod shape;
use shape::{Area, Circle};

fn show(c: &Circle) {
    println!("{}", c.area());
}

fn main() {
    show(&Circle::new(2.0));
}
XX
tool Symbols '{"action":"refs","name":"twice"}'; has "rust: macro do projeto tem referencia" "shape.rs:24"
tool Symbols '{"action":"refs","name":"Circle"}'; has "rust: tipo importado, na assinatura" "main.rs:4"; has "rust: tipo importado, Tipo::novo" "main.rs:9"
tool Symbols '{"action":"callees","name":"show"}'; has "rust: macro da biblioteca continua externa" "println!"
tool Symbols '{"action":"def","name":"Circle"}'; has "rust: def" "struct Circle"
tool Edit '{"file_path":"src/shape.rs","symbol":"Flat","where":"delete"}'; out="$out$(sed -n '/enum Kind/,/^}/p' src/shape.rs | tr '\n' '~')"; has "rust: apagar variante leva a virgula" "pub enum Kind {~    Round,~    Odd,~}~"
tool Edit '{"file_path":"src/shape.rs","symbol":"Circle","new_string":"pub struct Circle {\n    pub r: f64,\n    pub tag: u16,\n}"}'; has "rust: o nome do tipo e o struct, nao o impl" "Edited struct \`Circle\`"
tool Edit '{"file_path":"src/shape.rs","symbol":"Circle::new","where":"body","new_string":"Circle { r, tag: 1 }"}'; has "rust: metodo do impl" "Edited method \`new\`"
tool Edit '{"file_path":"src/shape.rs","symbol":"tag","where":"delete"}'; out="$out$(sed -n '/struct Circle/,/^}/p' src/shape.rs | tr '\n' '~')"; has "rust: apagar campo leva a virgula" "pub struct Circle {~    pub r: f64,~}~"
tool Write '{"file_path":"src/bad.rs","content":"fn a() {\n    let x = vec![1, 2;\n}\n"}'; has "rust: Write acusa o erro" "syntax check FAILED"
if have rustfmt; then G="syntax check: ok"; else G="File created"; fi
tool Write '{"file_path":"src/good.rs","content":"mod x;\nfn a<'"'"'a>(s: &'"'"'a str) -> (char, &'"'"'a str) {\n    /* { /* aninhado */ */\n    let _t = r#\"} \" {\"#;\n    ('"'"'{'"'"', s)\n}\n"}'; has "rust: Write certo" "$G"; hasnt "rust: Write certo sem alarme" "FAILED"
cd ..
printf 'enum K {\n    A,\n    B = 2,\n    C\n};\n' > e.c; tool Edit '{"file_path":"e.c","symbol":"B","where":"delete"}'; out="$out$(tr '\n' '~' < e.c)"; has "c: apagar constante de enum leva a virgula" "enum K {~    A,~    C~};~"
echo; [ $BAD -eq 0 ] && echo "OK $N checks" || echo "FAILED $BAD of $N"
[ $BAD -eq 0 ]
