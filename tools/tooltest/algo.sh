#!/bin/sh
# RunAlgorithm e AlgorithmRef sem modelo: cada algoritmo, conferencia contra forca bruta (algo_check.py), e cada arquivo do
# catalogo compilado/rodado em C, Python e JavaScript. Uso: sh tools/tooltest/algo.sh /caminho/do/katana
# Os temporarios ficam em $ALGO_TMP (padrao: dist/algotest, dentro do repositorio).
K=${1:?usage: algo.sh /path/to/katana}
case $K in /*) ;; *) K=$(pwd)/$K ;; esac
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
T=${ALGO_TMP:-$ROOT/dist/algotest}; mkdir -p "$T"; T=$(cd "$T" && pwd); trap 'rm -rf "$T"' EXIT
export KATANA_LOG="$T/log" KATANA_MEM="$T/memoria.txt" KATANA_KB_DIR="$ROOT/data/coder/kb"
N=0; F=0
has() { N=$((N+1)); case $3 in *"$2"*) echo "ok   $1" ;; *) F=$((F+1)); echo "FAIL $1"; echo "  faltou: $2"; echo "  obtido: $3" ;; esac; }
hasnt() { N=$((N+1)); case $3 in *"$2"*) F=$((F+1)); echo "FAIL $1"; echo "  sobrou: $2"; echo "  obtido: $3" ;; *) echo "ok   $1" ;; esac; }
t() { "$K" tool "$@" 2>/dev/null </dev/null; }
run() { t RunAlgorithm "{\"algorithm\":\"$1\",\"input\":$2}"; }

has "list" "shortest_path - " "$(t RunAlgorithm '{"algorithm":"list"}')"
has "unknown name" "error: unknown algorithm 'bogus'" "$(t RunAlgorithm '{"algorithm":"bogus"}')"
has "no input shows the shape" "input: {edges:" "$(t RunAlgorithm '{"algorithm":"max_flow"}')"
has "sort numbers" "[-2, 1.5, 3, 10]" "$(run sort '{"values":[10,3,-2,1.5]}')"
has "sort desc unique" '["b", "a"]' "$(run sort '{"values":["a","b","a"],"desc":true,"unique":true}')"
has "sort big integers exactly" "[9007199254740992, 9007199254740993]" "$(run sort '{"values":[9007199254740993,9007199254740992]}')"
has "sort records" '{"n":"b","age":30}
{"n":"a","age":20}
{"n":"c","age":20}' "$(run sort '{"records":[{"n":"c","age":20},{"n":"b","age":30},{"n":"a","age":20}],"by":["-age","n"]}')"
has "fields beside algorithm" "[1, 2]" "$(t RunAlgorithm '{"algorithm":"sort","values":[2,1]}')"
hasnt "no ignored-argument note" "was ignored" "$(t RunAlgorithm '{"algorithm":"sort","values":[2,1]}')"
has "input as text (XML call formats)" "[1, 2]" "$(t RunAlgorithm '{"algorithm":"sort","input":"{\"values\":[2,1]}"}')"
has "too many decimals refused" "cannot be kept exactly" "$(run sort '{"values":[0.1234567891]}')"
has "missing field" "error: missing input.target" "$(run search '{"values":[1]}')"
R=$(run search '{"values":[1,2,2,5],"target":2}')
has "search positions" "count: 2
first index: 1
last index: 2" "$R"
has "search bounds" "upper bound (first > target): 3" "$R"
has "kth" "2-th largest value: 7" "$(run kth '{"values":[5,9,7,1],"k":2,"largest":true}')"
has "count" '"b": 3' "$(run count '{"values":["a","b","b","b"]}')"
R=$(run shortest_path '{"edges":[["A","B",0.1],["B","C",0.2],["A","C",0.4]],"from":"A","to":"C"}')
has "exact decimal sum" "distance: 0.3
path: \"A\" -> \"B\" -> \"C\"" "$R"
has "negative weights" "distance: 2" "$(run shortest_path '{"directed":true,"edges":[[1,2,4],[1,3,5],[3,2,-3]],"from":1,"to":2}')"
has "negative cycle" "negative cycle" "$(run shortest_path '{"directed":true,"edges":[[1,2,1],[2,1,-2]],"from":1}')"
has "unreachable" "no path from 2 to 1" "$(run shortest_path '{"directed":true,"edges":[[1,2,1]],"from":2,"to":1}')"
has "unknown node" "no node 9" "$(run shortest_path '{"edges":[[1,2,1]],"from":9}')"
R=$(run topological_sort '{"edges":[["b","c"],["a","c"],["c","d"]]}')
has "toposort" '["a", "b", "c", "d"]' "$R"
has "toposort levels" '0: "a" "b"' "$R"
has "toposort cycle" 'cycle: "b" -> "c" -> "a" -> "b"' "$(run topological_sort '{"edges":[["a","b"],["b","c"],["c","a"],["c","d"]]}')"
R=$(run max_flow '{"edges":[["s","a",10],["s","b",5],["a","b",15],["a","t",5],["b","t",10]],"source":"s","sink":"t"}')
has "max flow" "maximum flow: 15" "$R"
has "min cut" 'minimum cut edges: "s"->"a" (cap 10) "s"->"b" (cap 5)' "$R"
has "mst" "total weight: 19" "$(run mst '{"edges":[[0,1,10],[0,2,6],[0,3,5],[1,3,15],[2,3,4]]}')"
has "forest" "FOREST" "$(run mst '{"edges":[[0,1,1]],"nodes":[2]}')"
R=$(run components '{"directed":true,"edges":[[1,2],[2,1],[2,3]]}')
has "scc" "strongly connected components: 2
[1, 2]
[3]" "$R"
R=$(run knapsack '{"items":[{"name":"x","weight":5,"value":10},{"weight":4,"value":40},{"weight":6,"value":30},{"weight":3,"value":50}],"capacity":10}')
has "knapsack" "best value: 90" "$R"
has "knapsack choice" "chosen (index): 1, 3" "$R"
has "knapsack unbounded" "best value: 150" "$(run knapsack '{"items":[[3,50],[4,40]],"capacity":10,"unbounded":true}')"
R=$(run coin_change '{"coins":[1,3,4],"amount":6}')
has "coins" "minimum number of coins: 2" "$R"
has "coin ways" "ways (order ignored): 4" "$R"
has "coins impossible" "no combination" "$(run coin_change '{"coins":[2],"amount":3}')"
has "lis" "length 4" "$(run longest_increasing_subsequence '{"values":[10,9,2,5,3,7,101,18]}')"
has "intervals" "best total weight: 250" "$(run interval_scheduling '{"intervals":[[1,3,50],[2,4,10],[3,5,40],[3,6,70],[6,9,130]]}')"
has "lcs strings" "length 4" "$(run lcs '{"a":"ABCBDAB","b":"BDCABA"}')"
has "lcs arrays" 'values: ["x", "z"]' "$(run lcs '{"a":["x","y","z"],"b":["x","z"]}')"
R=$(run edit_distance '{"a":"kitten","b":"sitting"}')
has "edit distance" "edit distance: 3" "$R"
has "edit operations" "replace at 0: 'k' -> 's'" "$R"
has "find in characters, not bytes" "[1, 4]" "$(run find '{"text":"ção ã","pattern":"ã"}')"
has "find overlapping" "[0, 1, 2]" "$(run find '{"text":"aaaa","pattern":"aa"}')"
has "common substring" 'text: "abcd"' "$(run common_substring '{"a":"xxabcdyy","b":"zabcdz"}')"
has "palindrome" 'text: "anana"' "$(run palindrome '{"text":"bananas"}')"
has "word frequency" '"the": 2' "$(run word_frequency '{"text":"The cat, the dog."}')"
has "anagrams" '["amor", "roma"]' "$(run anagrams '{"words":["amor","casa","roma"]}')"
printf '3\n1\n2\n' > "$T/n.txt"
has "plain text file" "[1, 2, 3]" "$(t RunAlgorithm "{\"algorithm\":\"sort\",\"file_path\":\"$T/n.txt\"}")"
printf '{"values":[5,4]}' > "$T/n.json"
has "json file" "[4, 5]" "$(t RunAlgorithm "{\"algorithm\":\"sort\",\"file_path\":\"$T/n.json\"}")"
has "missing file" "cannot read the file" "$(t RunAlgorithm "{\"algorithm\":\"sort\",\"file_path\":\"$T/nao\"}")"
has "pages" "[items 1..2 of 4" "$(t RunAlgorithm '{"algorithm":"sort","values":[4,3,2,1],"offset":1,"limit":2}')"

# forca bruta com entradas aleatorias
R=$(nice -n 19 python3 "$ROOT/tools/tooltest/algo_check.py" "$K" 2>&1)
has "random cross-check against brute force" "cross-check ok" "$R"

# catalogo
has "ref list" "binary_search - Binary search" "$(t AlgorithmRef '{"query":"list"}')"
R=$(t AlgorithmRef '{"query":"binary search","language":"python"}')
has "ref by name" "time: O(log n)" "$R"
has "ref code" "def lower_bound" "$R"
hasnt "ref hides the tests" "assert" "$R"
has "ref in portuguese" "def dijkstra" "$(t AlgorithmRef '{"query":"caminho minimo em grafo ponderado","language":"py"}')"
has "ref by problem" "topological_sort" "$(t AlgorithmRef '{"query":"ordem de dependencias"}')"
has "ref asks for a language" "call AlgorithmRef again with language" "$(t AlgorithmRef '{"query":"union_find"}')"
has "ref missing language" "no rs code for this entry; available: c, python, javascript" "$(t AlgorithmRef '{"query":"union_find","language":"rust"}')"
has "ref nothing" "nothing in the catalog" "$(t AlgorithmRef '{"query":"zzzz qqqq"}')"
has "ref bad language" "error: language must be" "$(t AlgorithmRef '{"query":"lcs","language":"cobol"}')"
has "switch off hides from the prompt" "0" "$(KATANA_MODULES=-algorithms "$K" agentsys qwen 2>/dev/null | grep -c AlgorithmRef)"
has "listed by name in the prompt" "RunAlgorithm(algorithm, ...)" "$("$K" agentsys qwen 2>/dev/null)"

# cada entrada do catalogo, nas tres linguagens, com os proprios testes
D="$ROOT/data/coder/algo"
for id in $(sed -n 's/^algo //p' "$D/catalog.txt"); do
  has "catalog $id has code" "reference implementation (c)" "$(t AlgorithmRef "{\"query\":\"$id\",\"language\":\"c\"}")"
  if command -v gcc >/dev/null; then
    R=$(nice -n 19 gcc -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover "$D/c/$id.c" -o "$T/a" 2>&1 && nice -n 19 "$T/a" 2>&1)
    has "c $id" "ok" "$R"
  fi
  command -v python3 >/dev/null && has "python $id" "ok" "$(nice -n 19 python3 -B "$D/py/$id.py" 2>&1)"
  command -v node >/dev/null && has "javascript $id" "ok" "$(nice -n 19 node "$D/js/$id.js" 2>&1)"
done
echo "$N checks, $F failed"
[ "$F" = 0 ]
