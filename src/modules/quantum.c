/* ---------- modulo quantum: simulador de circuitos, fisica quantica e criptografia pos-quantica ---------- */
#include "compute/pq_hash.c"           /* pos-quantica: Keccak (SHA-3, SHAKE) e SHA-2 com prefixo pq_ */
#include "compute/pq_mlkem.c"          /* ML-KEM (FIPS 203) */
#include "compute/pq_mldsa.c"          /* ML-DSA (FIPS 204) */
#include "compute/pq_slhdsa.c"         /* SLH-DSA (FIPS 205) */
#include "compute/qmath.c"             /* complexos, matrizes, autovalores hermitianos, avaliador de expressoes de operadores */
#include "compute/qsim.c"              /* simulador de circuitos: vetor de estado, matriz densidade, ruido, emaranhamento, linguagem de circuitos, codigos */
#include "compute/qalgo.c"             /* Deutsch-Jozsa, Bernstein-Vazirani, Simon, Grover, QFT, estimacao de fase, Shor, teleporte, correcao de erros */
#include "compute/qphys.c"             /* constantes, Schrodinger 1D (estacionaria e no tempo), evolucao, sistemas padrao */
#include "compute/qkd.c"               /* distribuicao quantica de chaves simulada: BB84, seis estados, B92, E91, BBM92 e pos-processamento */
#include "compute/quantum_tool.c"      /* ferramentas Quantum, QuantumPhysics e PostQuantum */
#include "compute/qselftest.c"         /* autotestes das tres, contra resultados analiticos e respostas conhecidas */

static const CtTool MOD_QUANTUM_TOOLS[] = {
    {"Quantum", ct_quantum, 1, CT_QUANTUM_DESC, CT_QUANTUM_PROPS, CT_QUANTUM_REQ},
    {"QuantumPhysics", ct_quantumphysics, 1, CT_QUANTUMPHYSICS_DESC, CT_QUANTUMPHYSICS_PROPS, CT_QUANTUMPHYSICS_REQ},
    {"PostQuantum", ct_postquantum, 0, CT_POSTQUANTUM_DESC, CT_POSTQUANTUM_PROPS, CT_POSTQUANTUM_REQ},
};
static const Module MOD_quantum = {
    .name = "quantum",
    .desc = "quantum circuit simulator, quantum physics and post-quantum cryptography",
    MOD_LIST(tools, MOD_QUANTUM_TOOLS),
};
