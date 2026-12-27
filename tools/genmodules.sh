#!/bin/sh
# Gera src/modules/all.inc: os modulos desta compilacao (um arquivo por modulo em src/modules/), cada um depois dos modulos de que
# depende (.needs). KATANA_WITHOUT="render game" deixa esses de fora, e com eles quem depende deles. Chamado por build.sh.
cd "$(dirname "$0")/.." || exit 1
OUT=${1:-src/modules/all.inc}
T="$OUT.$$"
trap 'rm -f "$T"' EXIT
for f in src/modules/*.c; do
  [ -f "$f" ] || continue
  n=$(basename "$f" .c)
  grep -q "^static const Module MOD_$n = {" "$f" || { echo "! $n"; continue; }
  printf '%s %s\n' "$n" "$(sed -n 's/.*\.needs = "\([^"]*\)".*/\1/p' "$f" | tr ',' ' ')"
done | LC_ALL=C sort | awk -v without="$(echo "$KATANA_WITHOUT" | tr ',' ' ')" '
  $1 == "!" { print "genmodules: src/modules/" $2 ".c must define: static const Module MOD_" $2 " = {" > "/dev/stderr"; bad = 1; next }
  { name[++n] = $1; has[$1] = 1; for (i = 2; i <= NF; i++) need[$1] = need[$1] " " $i }
  function err(m) { print "genmodules: " m > "/dev/stderr"; bad = 1 }
  END {
    k = split(without, w, " ")
    for (i = 1; i <= k; i++) if (w[i] in has) out[w[i]] = 1; else err("KATANA_WITHOUT: no module is named " w[i])
    for (i = 1; i <= n; i++) { k = split(need[name[i]], d, " "); for (j = 1; j <= k; j++) if (!(d[j] in has)) err("module " name[i] " needs " d[j] ", which does not exist") }
    do { more = 0; for (i = 1; i <= n; i++) if (!(name[i] in out)) { k = split(need[name[i]], d, " "); for (j = 1; j <= k; j++) if (d[j] in out) { out[name[i]] = 1; more = 1; print "genmodules: " name[i] " is left out too (it needs " d[j] ")" > "/dev/stderr"; break } } } while (more)
    print "/* gerado por tools/genmodules.sh (nao editar): os modulos desta compilacao */"
    do {
      more = 0; left = 0
      for (i = 1; i <= n; i++) { m = name[i]; if ((m in out) || (m in done)) continue
        ok = 1; k = split(need[m], d, " "); for (j = 1; j <= k; j++) if (!(d[j] in done)) ok = 0
        if (ok) { done[m] = 1; more = 1; print "#include \"modules/" m ".c\"" } else left = left " " m }
    } while (more)
    if (left) err("modules that need each other in a circle:" left)
    print "static const Module *const MOD_ALL[] = {"
    for (i = 1; i <= n; i++) if (name[i] in done) print "    &MOD_" name[i] ","
    print "    NULL };\nstatic const char *const MOD_OUT[] = {"
    for (i = 1; i <= n; i++) if (name[i] in out) print "    \"" name[i] "\","
    print "    NULL };"
    exit bad
  }' > "$T" || exit 1
cmp -s "$T" "$OUT" || cp "$T" "$OUT"
