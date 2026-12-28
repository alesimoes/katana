#!/bin/sh
# teste da ferramenta Physics pelo caminho do agente (argumentos, erros, desligar); as contas sao conferidas em katana physics selftest
# uso: sh tools/tooltest/physics.sh ./katana [selftest]
K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
export KATANA_LOG=${KATANA_LOG:-$(mktemp)}
N=0; F=0
has() { N=$((N+1)); if printf '%s' "$2" | grep -qF -- "$3"; then echo "ok   $1"; else echo "FAIL $1: wanted [$3] in:"; printf '%s\n' "$2" | head -20 | sed 's/^/     /'; F=$((F+1)); fi; }
hasnt() { N=$((N+1)); if printf '%s' "$2" | grep -qF -- "$3"; then echo "FAIL $1: unexpected [$3]"; F=$((F+1)); else echo "ok   $1"; fi; }
run() { "$K" tool Physics "$1" 2>/dev/null; }

o=$(run '{"problem":"list"}'); has "list shows the groups" "$o" "[many bodies]"; has "list shows a problem" "$o" "surface_code - "
o=$(run '{"problem":"warp_drive"}'); has "unknown problem" "$o" "error: unknown problem 'warp_drive'"; has "unknown problem lists the known ones" "$o" "vqe - "
o=$(run '{"problem":"hhl"}'); has "no input: the shape" "$o" "input: {matrix:"; hasnt "no input is not an error" "$o" "error:"
o=$(run '{"problem":"lorentz","input":{"beta":0.6}}'); has "input object" "$o" "gamma: 1.25"
o=$(run '{"problem":"lorentz","input":"{\"beta\":0.6}"}'); has "input as text (XML call formats)" "$o" "gamma: 1.25"
o=$(run '{"problem":"lorentz","beta":0.6}'); has "data beside problem" "$o" "gamma: 1.25"; hasnt "data beside problem is not reported as ignored" "$o" "ignored"
o=$(run '{"problem":"angular_momentum","input":{"kind":"rotation","j":"1/2","beta":"pi/2"}}'); has "numbers as expressions" "$o" "0.7071067812"
o=$(run '{"problem":"vqe","input":{"hamiltonian":{"ZQ":1}}}'); has "error says what is wrong" "$o" "is not a Pauli string"; has "error shows the shape" "$o" "vqe takes input {hamiltonian"
o=$(run '{"problem":"schrodinger","input":{"potential":"x^2/("}}'); has "broken expression" "$o" "cannot read the expression"
o=$(run '{"problem":"spin_model","input":{"model":"heisenberg","sites":40,"periodic":true}}'); has "limit explained" "$o" "exact diagonalization goes to 18"
o=$(run '{"problem":"surface_code","seconds":2,"input":{"distance":21,"p":0.09,"shots":100000000}}'); has "time limit" "$o" "limited by time"
a=$(run '{"problem":"surface_code","seed":3,"input":{"distance":3,"p":0.1,"shots":500}}' | grep '^0.1'); b=$(run '{"problem":"surface_code","seed":3,"input":{"distance":3,"p":0.1,"shots":500}}' | grep '^0.1'); N=$((N+1)); if [ -n "$a" ] && [ "$a" = "$b" ]; then echo "ok   same seed, same result"; else echo "FAIL same seed: [$a] [$b]"; F=$((F+1)); fi
o=$("$K" tool ToolSearch '{"query":"quantum physics simulation"}' 2>/dev/null); has "ToolSearch finds it" "$o" "Physics"
o=$(KATANA_MODULES=-physics "$K" tool ToolSearch '{"query":"quantum physics simulation"}' 2>/dev/null); hasnt "KATANA_MODULES=-physics hides it" "$o" '"name": "Physics"'
if [ "$2" = selftest ]; then "$K" physics selftest || F=$((F+1)); N=$((N+1)); fi
echo "$N checks, $F failed"; [ "$F" = 0 ]
