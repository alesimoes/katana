#!/bin/sh
# teste de src/forensic: casos com resposta conhecida e entradas mutadas sob os sanitizadores. run.sh [rodadas de fuzz]
cd "$(dirname "$0")" || exit 1
W=$(mktemp -d "${TMPDIR:-/tmp}/forensic.XXXXXX") || exit 1
trap 'rm -rf "$W"' EXIT
export TMPDIR="$W"
sh build.sh >/dev/null 2>&1 && sh build.sh asan >/dev/null 2>&1 || { echo "FALHOU: compilacao"; exit 1; }
F=./forensictest-asan; n=0; bad=0
t() {      # t "nome" "trecho esperado" argumentos...
    name=$1; want=$2; shift 2; n=$((n + 1))
    out=$("$F" "$@" 2>&1)
    case $out in *"$want"*) ;; *) bad=$((bad + 1)); echo "FALHOU: $name"; echo "$out" | head -12 ;; esac
}
printf 'int helper(int x){return x*3;}\nint main(int c,char**v){(void)v;return helper(c);}\n' > "$W/a.c"
cc -O0 -o "$W/exe" "$W/a.c" && cc -O0 -c -o "$W/a.o" "$W/a.c" || exit 1
(cd "$W" && zip -q z.zip a.c && tar cf t.tar a.c && gzip -kc a.c > g.gz)
printf '\363\017\036\372\017\001\301\017\256\360\220' > "$W/raw.bin"
printf 'ABCD\002\000\000\000\001\000\002\000' > "$W/s.bin"
t elf "ELF 64-bit" identify "$W/exe"
t campos "entry" dissect "$W/exe"
t simbolo "<helper>:" disasm "$W/exe" symbol=helper
t chamada "<helper>" disasm "$W/exe" symbol=main
t objeto "<helper>:" disasm "$W/a.o" symbol=helper
t semnome "similar: helper" disasm "$W/exe" symbol=help
t cru_endbr "endbr64" disasm "$W/raw.bin" arch=x86-64
t cru_modrm "mfence" disasm "$W/raw.bin" arch=x86-64
t semarch "needs arch" disasm "$W/raw.bin"
t zip "ZIP" identify "$W/z.zip"
t membro "helper" hex "$W/z.zip" member=a.c size=64 limit=20
t gzip "helper" strings "$W/g.gz" member=a.c
t tar "a.c" dissect "$W/t.tar"
t achar "00000000" find "$W/exe" "pattern=7f 45 4c 46"
t estrutura "items" struct "$W/s.bin" "spec=struct h { magic: bytes[4] n: u32 items: u16[n] }"
t diff "" diff "$W/exe" "other=$W/a.o"
t ausente "cannot open" identify "$W/nao-existe"
t pasta "is a folder" identify "$W"
echo "casos: $n, falhas: $bad"
[ "$bad" = 0 ] || exit 1
ASAN_OPTIONS=detect_leaks=1 nice -n 19 $F fuzz "${1:-200}" 7 "$W/exe" "$W/a.o" "$W/z.zip" "$W/t.tar" "$W/g.gz" 2>"$W/fz.err" || { echo "FALHOU: fuzz"; grep -E "ERROR|runtime error|SUMMARY" "$W/fz.err" | head; exit 1; }
