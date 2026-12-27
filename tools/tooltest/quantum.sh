#!/bin/sh
# Teste das ferramentas Quantum, QuantumPhysics e PostQuantum (src/compute/, docs/compute/quantum.md), sem modelo.
# Os tres autotestes comparam com resultados analiticos e respostas conhecidas; o resto confere a interface.
# Leve (poucos segundos). Os vetores oficiais da criptografia pos-quantica ficam em pqc_kat.sh (precisa de rede).
# Uso: sh tools/tooltest/quantum.sh /caminho/do/katana
K=${1:?usage: quantum.sh /path/to/katana}
case $K in /*) ;; *) K=$(pwd)/$K ;; esac
T=$(mktemp -d "${TMPDIR:-/tmp}/katana-quantum.XXXXXX")
export KATANA_LOG="$T/agente.log"     # as chamadas destes testes nao vao para o ~/.katana/agente.log do dono
trap 'rm -rf "$T"' EXIT
N=0; F=0
has() { N=$((N+1)); case $3 in *"$2"*) echo "ok   $1" ;; *) F=$((F+1)); echo "FAIL $1"; echo "  faltou: $2"; echo "  obtido: $(printf '%s' "$3" | head -c 600)" ;; esac; }
hasnt() { N=$((N+1)); case $3 in *"$2"*) F=$((F+1)); echo "FAIL $1"; echo "  nao devia ter: $2" ;; *) echo "ok   $1" ;; esac; }
t() { "$K" tool "$@" 2>/dev/null </dev/null; }

# autotestes: cada linha e uma comparacao com um valor conhecido
R=$(t Quantum '{"op":"selftest"}');        has "Quantum selftest sem falhas" ", 0 failed" "$R";        hasnt "Quantum selftest sem FAIL" "FAIL" "$R"
R=$(t QuantumPhysics '{"op":"selftest"}'); has "QuantumPhysics selftest sem falhas" ", 0 failed" "$R"; hasnt "QuantumPhysics selftest sem FAIL" "FAIL" "$R"
R=$(t PostQuantum '{"op":"selftest"}');    has "PostQuantum selftest sem falhas" ", 0 failed" "$R";    hasnt "PostQuantum selftest sem FAIL" "FAIL" "$R"

# Quantum: circuito
R=$(t Quantum '{"op":"circuit","circuit":"h 0; cx 0 1"}')
has "circuito de Bell: avisa que e simulacao" "SIMULATION" "$R"
has "circuito de Bell: amplitude de |11>" "|11> 0.7071067812" "$R"
R=$(t Quantum '{"op":"circuit","circuit":"h 0; cx 0 1; measure 0 1","shots":400,"seed":7}')
has "contagens com semente" "counts over 400 shots" "$R"
hasnt "par de Bell nunca da 01" " 01:" "$R"
has "semente repete o resultado" "$R" "$(t Quantum '{"op":"circuit","circuit":"h 0; cx 0 1; measure 0 1","shots":400,"seed":7}')"
R=$(t Quantum '{"op":"circuit","circuit":"h 0; cx 0 1","mode":"density","entropy_of":"0"}')
has "matriz densidade: entropia de emaranhamento 1 bit" "von Neumann entropy 1 bits" "$R"
R=$(t Quantum '{"op":"circuit","circuit":"x 0; ampdamp(0.25) 0","mode":"density"}')
has "ruido: amortecimento de amplitude" "|1> p = 0.75" "$R"
R=$(t Quantum '{"op":"circuit","circuit":"h 0; cx 0 1; cx 1 2","observable":"ZZI"}')
has "valor esperado de Pauli" "<ZZI> = 1" "$R"
has "porta desconhecida explica" "error: unknown gate \"foo\"" "$(t Quantum '{"op":"circuit","circuit":"foo 0"}')"
has "qubits demais recusa" "above the limit" "$(t Quantum '{"op":"circuit","circuit":"h 0","qubits":40}')"
has "circuito vazio pede o texto" "error: missing circuit" "$(t Quantum '{"op":"circuit"}')"
has "op desconhecida lista as ops" "error: unknown op" "$(t Quantum '{"op":"nada"}')"

# Quantum: algoritmos
has "Grover" "iteration 3: P(marked) = 0.9613189697" "$(t Quantum '{"op":"grover","marked":"1011"}')"
has "Deutsch-Jozsa balanceada" "f is balanced" "$(t Quantum '{"op":"deutsch_jozsa","n":3,"oracle":"balanced"}')"
has "Bernstein-Vazirani" "measured 1101 with probability 1" "$(t Quantum '{"op":"bernstein_vazirani","secret":"1101"}')"
has "QFT de |01>" "|11> -0.5i" "$(t Quantum '{"op":"qft","state":"[0,1,0,0]"}')"
has "estimacao de fase 1/4" "outcome 16/64: phase = 0.25, probability 1.000000" "$(t Quantum '{"op":"phase_estimation","unitary":"S"}')"
has "Shor 15" "15 = " "$(t Quantum '{"op":"shor","N":15,"a":7,"seed":1,"shots":20}')"
has "Shor recusa numero grande" "error: N must be from 4 to 127" "$(t Quantum '{"op":"shor","N":4097}')"
has "teleporte" "fidelity <psi|rho|psi> = 1 " "$(t Quantum '{"op":"teleport","theta":"pi/3","phi":"pi/7"}')"
has "codigo de Steane corrige Y" "(recovered)" "$(t Quantum '{"op":"error_correction","code":"steane7","error":"Y3"}')"
has "repeticao nao corrige dois erros" "NOT recovered" "$(t Quantum '{"op":"error_correction","code":"bitflip3","error":"XXI"}')"

# Quantum: distribuicao de chaves (simulada)
R=$(t Quantum '{"op":"qkd","protocol":"bb84","n":8000,"seed":3}')
has "BB84: avisa que precisa de hardware" "needs quantum hardware" "$R"
has "BB84 sem espia: chaves iguais" "Alice and Bob agree" "$R"
has "BB84: avisa que a chave nao e secreta" "NOT secret" "$R"
has "BB84 com espia aborta" "ABORT" "$(t Quantum '{"op":"qkd","protocol":"bb84","n":8000,"eve":1,"seed":3}')"
has "E91 com espia: sem violacao de Bell" "no Bell violation" "$(t Quantum '{"op":"qkd","protocol":"e91","n":12000,"eve":1,"seed":3}')"
has "protocolo desconhecido" "error: unknown protocol" "$(t Quantum '{"op":"qkd","protocol":"xyz"}')"

# QuantumPhysics
has "comutador de Pauli" "[[0, 0]," "$(t QuantumPhysics '{"op":"eval","expr":"comm(X,Y) - 2*i*Z"}')"
has "expressao com matriz em JSON" "Hermitian, unitary" "$(t QuantumPhysics '{"op":"eval","expr":[[0,1],[1,0]]}')"
has "erro de expressao explica" "error: expr: unknown function" "$(t QuantumPhysics '{"op":"eval","expr":"zzz(1)"}')"
has "autovalores" "eigenvalues (ascending): 1 4" "$(t QuantumPhysics '{"op":"eigen","matrix":"[[2,1-i],[1+i,3]]"}')"
has "eigen recusa nao hermitiana" "not Hermitian" "$(t QuantumPhysics '{"op":"eigen","matrix":"[[0,1],[0,0]]"}')"
has "evolucao: precessao" "<O> = -1" "$(t QuantumPhysics '{"op":"evolve","H":"Z","psi0":"ketp","times":"pi/2","observable":"X"}')"
R=$(t QuantumPhysics '{"op":"schrodinger","potential":"harmonic","levels":3}')
has "oscilador: nivel fundamental" "0   0.49999" "$R"
has "poco infinito" "analytic: E_n = n^2 pi^2" "$(t QuantumPhysics '{"op":"schrodinger","potential":"infinite_well","xmin":0,"xmax":1}')"
has "pacote livre: norma" "norm = 1," "$(t QuantumPhysics '{"op":"wavepacket","potential":"free","xmin":-40,"xmax":40,"points":2000,"steps":1000}')"
has "hidrogenio: Lyman alfa" "wavelength 121.56" "$(t QuantumPhysics '{"op":"system","system":"hydrogen","params":"n1=1, n2=2"}')"
has "constantes" "6.62607015e-34 J s (exact)" "$(t QuantumPhysics '{"op":"constants","name":"h"}')"

# PostQuantum
has "info lista os tamanhos" "ML-KEM-768             1184        2400        1088" "$(t PostQuantum '{"op":"info"}')"
has "avisa que nao foi auditado" "NOT audited" "$(t PostQuantum '{"op":"info"}')"
R=$(t PostQuantum "{\"op\":\"keygen\",\"algorithm\":\"ML-KEM-768\",\"out\":\"$T/k\"}")
has "ML-KEM keygen grava os arquivos" "2400 bytes written to $T/k.key" "$R"
N=$((N+1)); if [ "$(stat -c %a "$T/k.key" 2>/dev/null)" = 600 ]; then echo "ok   chave secreta com modo 600"; else F=$((F+1)); echo "FAIL chave secreta com modo 600"; fi
R=$(t PostQuantum "{\"op\":\"encaps\",\"algorithm\":\"ML-KEM-768\",\"public_key\":\"file:$T/k.pub\",\"out\":\"$T/k\"}")
S1=$(printf '%s\n' "$R" | sed -n 's/^shared_secret (32 bytes): //p')
R=$(t PostQuantum "{\"op\":\"decaps\",\"algorithm\":\"ML-KEM-768\",\"secret_key\":\"file:$T/k.key\",\"ciphertext\":\"file:$T/k.ct\"}")
S2=$(printf '%s\n' "$R" | sed -n 's/^shared_secret (32 bytes): //p')
N=$((N+1)); if [ -n "$S1" ] && [ "$S1" = "$S2" ]; then echo "ok   ML-KEM: os dois lados chegam ao mesmo segredo"; else F=$((F+1)); echo "FAIL ML-KEM: segredos diferentes ($S1 / $S2)"; fi
for A in ML-DSA-65 SLH-DSA-SHAKE-128f; do
  t PostQuantum "{\"op\":\"keygen\",\"algorithm\":\"$A\",\"out\":\"$T/s\"}" >/dev/null
  has "$A assina" "written to $T/s.sig" "$(t PostQuantum "{\"op\":\"sign\",\"algorithm\":\"$A\",\"secret_key\":\"file:$T/s.key\",\"message\":\"ola\",\"context\":\"katana\",\"out\":\"$T/s\"}")"
  has "$A verifica" "VALID" "$(t PostQuantum "{\"op\":\"verify\",\"algorithm\":\"$A\",\"public_key\":\"file:$T/s.pub\",\"message\":\"ola\",\"context\":\"katana\",\"signature\":\"file:$T/s.sig\"}")"
  has "$A recusa mensagem trocada" "INVALID" "$(t PostQuantum "{\"op\":\"verify\",\"algorithm\":\"$A\",\"public_key\":\"file:$T/s.pub\",\"message\":\"olb\",\"context\":\"katana\",\"signature\":\"file:$T/s.sig\"}")"
  has "$A recusa contexto trocado" "INVALID" "$(t PostQuantum "{\"op\":\"verify\",\"algorithm\":\"$A\",\"public_key\":\"file:$T/s.pub\",\"message\":\"ola\",\"signature\":\"file:$T/s.sig\"}")"
done
has "semente fixa: chave publica conhecida (ML-DSA-44)" "public_key (1312 bytes): d7b2b47254aae0db45e7930d4a98d2c97d8f1397d1789dafa17024b316e9bec9" "$(t PostQuantum '{"op":"keygen","algorithm":"ML-DSA-44","seed":"000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f"}')"
has "assinar com ML-KEM explica" "key-encapsulation algorithm" "$(t PostQuantum '{"op":"sign","algorithm":"ML-KEM-512","message":"x","secret_key":"00"}')"
has "algoritmo desconhecido" "error: unknown algorithm" "$(t PostQuantum '{"op":"keygen","algorithm":"RSA-2048"}')"
has "hex invalido explica" "is not hexadecimal" "$(t PostQuantum '{"op":"encaps","algorithm":"ML-KEM-512","public_key":"zz"}')"
has "chave publica de tamanho errado" "not a valid ML-KEM-512 encapsulation key" "$(t PostQuantum '{"op":"encaps","algorithm":"ML-KEM-512","public_key":"00ff"}')"

# interruptor
has "KATANA_QUANTUM=0 desliga" "turned off" "$(KATANA_QUANTUM=0 "$K" tool Quantum '{"op":"selftest"}' 2>/dev/null </dev/null)"

echo "$N testes, $F falhas"
exit $F
