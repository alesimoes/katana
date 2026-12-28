# Blockchain and distributed systems (`src/compute/chain_*.c`)

The agent has one tool for this subject, `ChainLab`: it computes exact results (hashes, proofs, transactions, consensus runs, contract
execution, attack exposure) and holds a catalog to consult before writing code. Everything is written from scratch in C, with no third-party code.

**Limits that matter.** Didactic code, **not audited** and not constant time. Everything runs in local simulation: no connection is opened, no key is
generated, nothing is signed, no money is involved. Do not use it to protect value, and never type a real mnemonic, seed or key: tool calls stay in
the session file. "Tested" below means that `katana chaintest` checks it; it does not mean that it was reviewed by a specialist.

## Use

```
katana tool ChainLab '{"op":"list"}'                                             # every operation, by level
katana tool ChainLab '{"op":"ref","input":{"query":"rollup"}}'                   # catalog: how it works, when to use it, known failures
katana tool ChainLab '{"op":"trie"}'                                             # an op without input answers with the shape it takes
katana tool ChainLab '{"op":"vm_demo","input":{"name":"reentrancy"}}'            # the flaw and the fix, side by side
katana tool ChainLab '{"op":"review","input":{"file_path":"Vault.sol"}}'         # defensive review of a contract
katana chaintest [-v] [op]                                                       # vectors and invariants, no model
sh tools/tooltest/chain.sh ./katana                                              # the same, plus the tool interface
```

The tool is on by default, listed in the prompt by name only (like the other less common tools) and allowed in plan mode, because it changes
nothing. `KATANA_MODULES=-blockchain` hides it from the prompt. The catalog is inside the binary (`chain_ref.c`); the code search also knows the vocabulary
(`data/coder/kb/concepts/blockchain.kb`).

## Matrix: level x item x state

- **tested**: implemented and checked by `katana chaintest`. *V* = at least one public vector (a standard or a known block); *I* = invariants and
  opposite cases only (there is no public vector for a simulation, or none was used).
- **catalog**: only a card in `ref`; nothing to run.
- **out**: not here; the last column says where it belongs.

| Level | Item | State | Operation, or where it is |
|---|---|---|---|
| 0 primitives | Keccak-256, SHA3-256, SHA-256d, RIPEMD-160, HASH160, SHA-512 | tested V | `hash` |
| 0 | Base58Check, Bech32, Bech32m, EIP-55, CREATE, CREATE2 | tested V | `address` |
| 0 | 256-bit arithmetic (add, mul, div, mod) | tested I | inside `vm`, `wallet`, `verkle` |
| 0 | HMAC-SHA512, PBKDF2 | tested V | through `wallet` (BIP39, BIP32 vectors) |
| 0 | Quantum risk for chains, VRF and beacons | catalog | `ref post-quantum`, `ref vrf` |
| 0 | ECDSA, Schnorr, BLS, secp256k1 | out | signature module; hooks `g_bc_sig_verify`, `g_bc_pubkey` |
| 0 | SNARK, STARK, KZG | out | proofs module; hook `g_bc_proof_verify` (didactic Groth16, STARK and KZG exist in `katana advcrypto`, not wired to ChainLab) |
| 1 data structures | Merkle: Bitcoin, sorted Keccak, RFC 6962; proofs | tested V | `merkle`, `merkle_verify` (sorted Keccak mode: used by `bridge`, no vector) |
| 1 | Merkle Patricia trie, presence and absence proofs | tested V | `trie`, `trie_verify` |
| 1 | Verkle tree, width 16, inner-product openings | tested I | `verkle`; didactic group modulo a 256-bit prime, no aggregated proof, a slot taken by another key is not opened |
| 1 | RLP, strict decoding | tested V | `rlp` |
| 1 | Block header, compact target | tested V | `header` |
| 1 | UTXO transaction: txid, BIP143 hash | tested V | `utxo_tx`; the legacy signing hash is implemented without a vector |
| 1 | UTXO ledger | tested I | `utxo_ledger` |
| 1 | Account transaction: EIP-155 | tested V | `account_tx`; the EIP-1559 hash is implemented without a vector |
| 1 | Account ledger with nonces and fees | tested I | `account_ledger` |
| 1 | Sparse Merkle, mountain range, Utreexo | catalog | `ref accumulators` |
| 1 | Script interpreter, Taproot tweak, SSZ | out | not done (the tweak needs the curve) |
| 2 network | Kademlia: join, lookup, failures, eclipse | tested I | `kademlia` |
| 2 | Gossip: push, pull, push-pull, mesh | tested I | `gossip` |
| 2 | Mempool: replacement, nonce gap, package selection | tested I | `mempool` |
| 2 | Lamport, vector and hybrid clocks | tested I | `clocks` |
| 2 | CRDTs | tested I | `crdt`: G-counter, PN-counter, G-Set, 2P-Set, OR-Set, LWW and MV registers, RGA |
| 2 | Transport encryption, peer scoring, NAT traversal | catalog | `ref p2p-security` |
| 3 consensus | Mining, retarget, catch-up probability | tested V | `pow_mine` (invariant only), `pow_retarget`, `confirmations` |
| 3 | Forks by delay, selfish mining | tested I | `pow_network`, `selfish_mining` (simulation against the closed formula) |
| 3 | Proposer draw by stake, Casper FFG and slashing | tested I | `pos_schedule`, `casper` |
| 3 | PBFT with view change | tested I | `pbft` |
| 3 | Tendermint with locks and voting power | tested I | `tendermint` |
| 3 | HotStuff, chained, three-chain commit | tested I | `hotstuff` |
| 3 | DAG with anchors, GHOSTDAG | tested I | `dag_bft`, `ghostdag` |
| 3 | LMD-GHOST fork choice, asynchronous consensus | catalog | `ref proof-of-stake`, `ref async-bft` |
| 3 | Raft, Paxos | out | distributed module |
| 4 execution | Contract VM: opcodes, memory, storage, calls, CREATE, gas | tested I | `vm`; gas asserted for storage writes by the EIP-2929 and EIP-3529 rules; no official state tests were run |
| 4 | Reentrancy, storage collision, underflow: flaw and fix | tested I | `vm_demo` |
| 4 | EIP-712 typed data | tested V | `eip712` |
| 4 | ERC-4337: hash (EntryPoint v0.6), prefund, session keys | tested I | `user_operation`; the policy is asserted, the hash has no vector |
| 4 | EIP-7702 authorization | tested I | `delegation`; the hash has no vector |
| 4 | BIP39, BIP32 (hardened steps) | tested V | `wallet` |
| 4 | BIP44 to the last two steps, xpub, addresses from a path | out | needs the curve: hook `g_bc_pubkey` |
| 4 | Threshold: Shamir, linear part of threshold signing | tested I | `threshold` |
| 4 | FROST, distributed key generation, threshold ECDSA | out | signature module |
| 4 | Precompiled contracts, parallel execution, other VMs, state expiry | catalog | `ref parallel-execution`, `ref other-vms`, `ref state-growth` |
| 5 scaling | State channel with dispute and penalty | tested I | `channel` |
| 5 | Hash time-locked payments over hops | tested I | `htlc` |
| 5 | Optimistic rollup: bisection and one-step fraud proof with Merkle witnesses | tested I | `rollup` |
| 5 | Validity rollup: public inputs and re-execution | tested I | `rollup` with `mode: validity`; the proof itself is out (proofs module) |
| 5 | Sharding: committee risk, receipts | tested I | `sharding` |
| 5 | Reed-Solomon erasure code, 2D availability sampling | tested I | `erasure`, `das` |
| 5 | Light clients, shared sequencing | catalog | `ref light-client`, `ref sequencing` |
| 6 economics and attacks | Bridge: replay, zero root, chain binding, finality, stolen keys, limit | tested I | `bridge` |
| 6 | MEV: sandwich exposure by slippage limit | tested I | `mev` |
| 6 | Price oracle: spot against average | tested I | `oracle` |
| 6 | EIP-1559 base fee | tested V | `base_fee` |
| 6 | Solidity review, 22 patterns | tested I | `review`; each pattern asserted on a small vulnerable contract, and silence on a fixed one |
| 6 | Vault inflation, governance, staking economics, stablecoins | catalog | `ref vault-inflation` and others |

## How it is built

`chain_base.c` (JSON input, bytes, hashes, 256-bit integers, RLP, Base58, Bech32), `chain_data.c`, `chain_verkle.c`, `chain_tx.c`, `chain_net.c`, `chain_cons.c`,
`chain_vm.c`, `chain_scale.c`, `chain_econ.c`, `chain_ref.c` (cards), `chain_run.c` (operation table and tool), `chain_test.c`. All names start with `bc_`.

- **An operation** is `static int bc_op_x(Bc *b, BcSpan in)`: it reads the JSON object `in`, writes with `bc_p`, and returns `bc_fail(b, ...)` on bad input. Memory comes from
  `bc_alloc` and is released at the end. Add one line to `BC_RUN`, one or more to `BC_T`, and a card.
- **Simulations are deterministic**: the same `seed` gives the same run. The generator has no cryptographic value.
- **Faults in the BFT simulations**: `crash` nodes are silent; `byzantine` nodes send two proposals and confirm to each honest node what it wants to hear. That is a
  strong but fixed strategy, not every possible attack: a run that keeps safety is not a proof. `chaintest` also runs the four protocols
  with 7 nodes, one byzantine, one down and 5% to 25% of the messages lost, over 40 seeds, and requires that no two honest nodes disagree. In `dag_bft` a byzantine node is only
  silent and `drop` has no effect: reliable broadcast is assumed.
- **The review is textual**: no compiler, no data flow across contracts. It misses logic flaws and can be wrong; each finding has a line to be confirmed.

## Connection points

| Pointer (`chain_base.c`) | Signature | Used by |
|---|---|---|
| `g_bc_sig_verify` | scheme, public key, 32-byte hash, signature -> valid | `account_tx`, `eip712` (fields `signature`, `public_key`) |
| `g_bc_pubkey` | private key -> 33-byte secp256k1 public key | `wallet`: non-hardened steps, parent fingerprint, extended keys below the master |
| `g_bc_proof_verify` | proof, root before, root after, batch hash -> valid | `rollup` with `mode: validity` |

While a pointer is `NULL` the result says that the check was not made. Keccak, SHA-512 and SHA3 also exist here because this part has to work alone; when the
cryptography module is merged, one copy can go.
