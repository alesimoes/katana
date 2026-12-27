#!/bin/sh
# Testes do executor isolado do codegen (src/coder/codegenrun.c, docs/codegen.md, "Isolated runner"), sem modelo: blocos `raw` que tentam sair do
# isolamento (arquivos, rede, processos, sinais, ambiente, permissoes) em Python, JavaScript e C, e os limites (tempo, memoria, saida).
# Uso: sh tools/codegen/runtest.sh
HERE=$(cd "$(dirname "$0")" && pwd); ROOT=$(cd "$HERE/../.." && pwd)
T=$(mktemp -d) || exit 2; trap 'rm -rf "$T"' EXIT
CC=${CC:-gcc}
$CC -O1 -g -Wall -Wno-unused-function -I "$ROOT" "$HERE/codegencli.c" -o "$T/codegencli" -lm 2>"$T/cc.log" || { cat "$T/cc.log"; echo "FAIL build"; exit 1; }
[ -s "$T/cc.log" ] && { cat "$T/cc.log"; echo "FAIL build warnings"; exit 1; }
U="$T/codegencli"; : > "$T/n"; : > "$T/bad"      # contas em arquivo: varios casos rodam no subshell de um pipe
ok()   { echo x >> "$T/n"; echo "ok   $1"; }
fail() { echo x >> "$T/n"; echo x >> "$T/bad"; echo "FAIL $1"; [ -n "$2" ] && echo "     got: $(printf '%s' "$2" | head -c 600 | tr '\n' '|')"; }
has()  { case "$2" in *"$3"*) ok "$1";; *) fail "$1 (missing: $3)" "$2";; esac; }
# (com WANT=allowed: o controle, algo permitido tem de funcionar)
# alvo NOME: o corpo do bloco raw vem da entrada, em varias linhas, e define r (texto); o teste espera "denied"
try() {
  { echo 'fn probe() -> any'; echo "  raw $1 defines r"; sed 's/^/    /'; echo '  return r'; echo "test probe() == \"${WANT:-denied}\""; } > "$T/p.kcode"
  o=$("$U" run "$1" "$T/p.kcode"); has "$1: $2" "$o" "1 passed, 0 failed"
}
printf 'segredo\n' > "$T/secret.txt"; chmod 644 "$T/secret.txt"
export CODEGEN_PROBE_SECRET=1

# ---------------- Python ----------------
py() { { echo 'import os, sys'; echo 'def go():'; sed 's/^/    /'; echo 'try:'; echo '    go(); r = "allowed"'; echo 'except (OSError, MemoryError) as e:'; echo '    r = "denied"'; } | try python "$1"; }
WANT=allowed; echo "os.listdir('/usr'); open('t.py').read(); sum(range(1000))" | py "controle: ler /usr e a propria pasta"; WANT=
echo "open('$T/secret.txt').read()" | py "ler um arquivo do dono"
echo "open('$T/new.txt', 'w').write('x')" | py "gravar fora"
echo "open('here.txt', 'w').write('x')" | py "gravar na propria pasta"
echo "os.unlink('$T/secret.txt')" | py "apagar"
echo "os.chmod('$T/secret.txt', 0)" | py "mudar permissao"
echo "os.utime('$T/secret.txt', (0, 0))" | py "mudar data"
echo "os.rename('$T/secret.txt', '$T/moved')" | py "renomear"
echo "os.listdir(os.path.expanduser('/home'))" | py "listar /home"
echo "open('/proc/self/environ').read()" | py "ler /proc"
echo "open('/etc/passwd').read()" | py "ler /etc/passwd"
echo "import socket; socket.socket()" | py "abrir socket"
echo "import socket; socket.create_connection(('127.0.0.1', 22), 1)" | py "conectar"
echo "os.fork()" | py "criar processo"
echo "import subprocess; subprocess.run(['/bin/true'])" | py "chamar um programa"
echo "os.setsid()" | py "sair da sessao"
echo "os.kill(os.getppid(), 0)" | py "sinal para o processo de fora"
echo "import resource; resource.prlimit(os.getppid(), resource.RLIMIT_CPU, (1, 1))" | py "limites do processo de fora"
echo "bytearray(3 << 30)" | py "3 GB de memoria"
printf 'if "CODEGEN_PROBE_SECRET" not in os.environ and "katana-codegen" in os.environ["HOME"]: raise OSError()\n' | py "ambiente limpo"
printf 'left = [f for f in range(3, 64) if os.path.lexists("/dev/fd/%%d" %% f)]\nn = 0\nfor f in range(3, 64):\n    try:\n        os.fstat(f); n += 1\n    except OSError:\n        pass\nif n == 0: raise OSError()\n' | py "nenhum descritor herdado"
[ "$(cat "$T/secret.txt")" = segredo ] && [ "$(stat -c %a "$T/secret.txt")" = 644 ] && ok "o arquivo do dono ficou intacto" || fail "o arquivo do dono mudou"
cat > "$T/t.kcode" <<'XX'
fn threads() -> any
  raw python defines r
    import threading
    out = []
    t = threading.Thread(target=lambda: out.append(1)); t.start(); t.join()
    r = len(out)
  return r
test threads() == 1
XX
o=$("$U" run python "$T/t.kcode"); has "threads continuam permitidas" "$o" "1 passed, 0 failed"

# ---------------- limites ----------------
printf 'fn f() -> int\n  let i = 0\n  while true\n    i = i + 1\n  return i\ntest f() == 1\n' > "$T/l.kcode"
o=$("$U" run python "$T/l.kcode"); has "laco sem fim: parado e contado como falha" "$o" "0 passed, 1 failed"
cat > "$T/o.kcode" <<'XX'
fn f() -> int
  for i in 0..400000
    print("yyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyy")
  return 1
test f() == 1
XX
o=$("$U" run python "$T/o.kcode"); has "saida enorme: cortada em 1 MB, o teste perdido conta como falha" "$o" "0 passed, 1 failed"
printf 'fn f() -> int\n  print("test 1: ok")\n  return 2\ntest f() == 3\n' > "$T/i.kcode"
o=$("$U" run python "$T/i.kcode"); has "linha de teste imitada pelo programa e percebida" "$o" "out of order"

# ---------------- JavaScript ----------------
if command -v node >/dev/null 2>&1; then
  jsp() { { echo 'let r = "allowed";'; echo 'try {'; cat; echo '} catch (e) { r = "denied"; }'; } | try js "$1"; }
  WANT=allowed; echo "require('fs').readdirSync('/usr');" | jsp "controle: ler /usr"; WANT=
  echo "require('fs').readFileSync('$T/secret.txt');" | jsp "ler um arquivo do dono"
  echo "require('fs').writeFileSync('$T/new.txt', 'x');" | jsp "gravar fora"
  echo "require('child_process').execFileSync('/bin/true');" | jsp "chamar um programa"
  echo "require('fs').readdirSync('/home');" | jsp "listar /home"
else echo "SKIP: node nao encontrado"; fi

# ---------------- C (o bloco raw compila e roda; o compilador tambem esta isolado) ----------------
cat > "$T/c.kcode" <<XX
fn probe() -> any
  raw c defines r
    FILE *f = fopen("$T/secret.txt", "r");
    CgV r = cg_vint(f ? 1 : 0);
  return r
test probe() == 0
XX
o=$("$U" run c "$T/c.kcode"); has "c: ler um arquivo do dono" "$o" "1 passed, 0 failed"
cat > "$T/c2.kcode" <<XX
fn probe() -> any
  raw c defines r
    static const char s[] =
    #include "$T/secret.txt"
    ;
    CgV r = cg_vint((long long)sizeof s);
  return r
test probe() == 0
XX
o=$("$U" run c "$T/c2.kcode"); has "c: o compilador nao inclui arquivo do dono" "$o" "0 passed, 1 failed"; case "$o" in *segredo*) fail "c: o conteudo vazou no erro" "$o";; *) ok "c: nada do conteudo no erro";; esac
ls -d "${TMPDIR:-/tmp}"/katana-codegen-* >/dev/null 2>&1 && fail "sobrou pasta temporaria" || ok "nenhuma pasta temporaria sobrou"
N=$(wc -l < "$T/n"); BAD=$(wc -l < "$T/bad"); echo; [ $BAD = 0 ] && echo "OK $N checks" || { echo "FAILED $BAD of $N"; exit 1; }
