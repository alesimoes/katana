/* ---------- modulo blockchain: blockchain e sistemas distribuidos, calculados aqui (docs/compute/blockchain.md) ---------- */
#include "compute/chain_base.c"        /* ChainLab (docs/compute/blockchain.md): bytes, hashes, 256 bits, RLP, Base58, Bech32 */
#include "compute/chain_data.c"        /* Merkle, Patricia, cabecalho, codigos de apagamento, disponibilidade de dados */
#include "compute/chain_verkle.c"      /* arvore Verkle didatica */
#include "compute/chain_tx.c"          /* enderecos, transacoes UTXO e de conta, EIP-712, abstracao de conta, carteiras */
#include "compute/chain_net.c"         /* Kademlia, boato, mempool, relogios, CRDTs */
#include "compute/chain_cons.c"        /* prova de trabalho e de participacao, PBFT, Tendermint, HotStuff, DAG, sharding */
#include "compute/chain_vm.c"          /* maquina virtual de contrato e demonstracoes de falhas */
#include "compute/chain_scale.c"       /* canais, HTLC, rollups */
#include "compute/chain_econ.c"        /* pontes, MEV, oraculo, revisao de Solidity */
#include "compute/chain_ref.c"         /* catalogo por nivel */
#include "compute/chain_run.c"         /* ferramenta ChainLab */
#include "compute/chain_test.c"        /* katana chaintest */

static const CtTool MOD_BLOCKCHAIN_TOOLS[] = {
    {"ChainLab", ct_chainlab, 1, CT_CHAINLAB_DESC, CT_CHAINLAB_PROPS, CT_CHAINLAB_REQ, 0, "input!"},
};
static const ModCmd MOD_BLOCKCHAIN_CMDS[] = {
    {"chaintest", chaintest, NULL},
};
static const Module MOD_blockchain = {
    .name = "blockchain",
    .desc = "blockchain and distributed systems, computed locally (no network, no keys)",
    MOD_LIST(tools, MOD_BLOCKCHAIN_TOOLS),
    MOD_LIST(cmds, MOD_BLOCKCHAIN_CMDS),
};
