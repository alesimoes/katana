/* ---------- compute/chain_run.c: ferramenta ChainLab ----------
 * Uma ferramenta com varias operacoes, fora da lista enxuta do prompt (chamada direta pelo nome). So calcula sobre a entrada: nao abre
 * conexao, nao assina, nao gera chave e nao grava arquivo. KATANA_CHAIN=0 tira a ferramenta do prompt. */
typedef struct { int lv; const char *name; int (*fn)(Bc *, BcSpan); const char *input, *what; } BcOpT;
static const BcOpT BC_RUN[] = {
    {0, "ref", bc_op_ref, "{query: subject, or \"list\"}", "catalog: how it works, when to use it, known failures"},
    {0, "hash", bc_op_hash, "{data: text or 0x..}", "Keccak-256, SHA3-256, SHA-256, double SHA-256, RIPEMD-160, HASH160, SHA-512"},
    {0, "address", bc_op_address, "{pubkey, testnet?} | {check: address} | {deployer, nonce} | {deployer, salt, init_code | init_code_hash} | {witness_program, version?, hrp?}", "derive or check addresses, contract addresses (CREATE, CREATE2)"},
    {1, "merkle", bc_op_merkle, "{leaves:[..], mode?: bitcoin|sorted_keccak|rfc6962, prove?: index}", "Merkle root and proof"},
    {1, "merkle_verify", bc_op_merkle_verify, "{leaf, proof:[[\"left\"|\"right\", hash],..], root, mode?}", "check a Merkle proof"},
    {1, "trie", bc_op_trie, "{pairs:[[key,value],..], secure?, prove?: key}", "Merkle Patricia root, proof of presence or absence"},
    {1, "trie_verify", bc_op_trie_verify, "{root, key, proof:[node,..], secure?}", "check a Patricia proof"},
    {1, "verkle", bc_op_verkle, "{pairs:[[key,value],..], prove?: key}", "didactic Verkle tree with inner-product openings"},
    {1, "rlp", bc_op_rlp, "{encode: value} | {decode: 0x..}", "RLP"},
    {1, "header", bc_op_header, "{header: 80 bytes in hex}", "read a proof-of-work block header and check it"},
    {1, "utxo_tx", bc_op_utxo_tx, "{raw, script_code?, input_index?, amount?}", "read a UTXO transaction: txid, weight, signing hashes"},
    {1, "utxo_ledger", bc_op_utxo_ledger, "{utxos:[{id,owner,value}], txs:[{id?,signer,inputs:[id],outputs:[{owner,value}]}]}", "apply UTXO transactions, refuse double spends"},
    {1, "account_tx", bc_op_account_tx, "{nonce, to, value, gas, gas_price | max_fee_per_gas + max_priority_fee_per_gas, chain_id, data?}", "signing hash of an account transaction"},
    {1, "account_ledger", bc_op_account_ledger, "{accounts:[{id,balance,nonce?}], txs:[{from,to,value,nonce,max_fee,priority_fee}], base_fee?, producer?}", "apply account transactions with nonces and fees"},
    {2, "kademlia", bc_op_kademlia, "{nodes?, k?, alpha?, down?, lookups?, key?, eclipse?, seed?}", "DHT lookups, failures and eclipse attack"},
    {2, "gossip", bc_op_gossip, "{nodes?, fanout?, mode?: push|pull|pushpull|mesh, loss?, down?, seed?}", "message propagation"},
    {2, "mempool", bc_op_mempool, "{txs:[{id, from, nonce, fee, size} | {id, fee, size, parents:[id]}], model?: account|utxo, nonces?:{from:n}, capacity?, bump_percent?, block_size?, base_fee?}", "replacement, eviction and block building"},
    {2, "clocks", bc_op_clocks, "{processes, events:[{p, type: local|send|recv, msg?, time?}]}", "Lamport, vector and hybrid clocks, concurrent events"},
    {2, "crdt", bc_op_crdt, "{type: gcounter|pncounter|gset|2pset|orset|lww|mvreg|rga, replicas, ops:[{r, op, value, index?, ts?} | {merge:[from,to]}]}", "replicas that converge; op: inc dec add remove set insert delete"},
    {3, "pow_mine", bc_op_pow_mine, "{data, previous?, difficulty_bits? (max 22), time?}", "mine one block"},
    {3, "pow_retarget", bc_op_pow_retarget, "{bits, actual_seconds, expected_seconds?}", "difficulty adjustment"},
    {3, "confirmations", bc_op_confirmations, "{attacker: share, confirmations?, risk?}", "chance of reverting a payment"},
    {3, "pow_network", bc_op_pow_network, "{power?:[..], delay?, blocks?, seed?}", "forks and stale blocks by network delay"},
    {3, "selfish_mining", bc_op_selfish_mining, "{attacker: share, gamma?, blocks?, seed?}", "gain from withholding blocks"},
    {3, "pos_schedule", bc_op_pos_schedule, "{stakes:[..], slots?, seed?}", "proposers drawn by stake"},
    {3, "casper", bc_op_casper, "{stakes:[..], votes:[{v, source:\"0:genesis\", target:\"1:a\"}]}", "justified and finalized checkpoints, slashing"},
    {3, "pbft", bc_op_pbft, "{nodes?, crash?:[..], byzantine?:[..], requests?, drop?, seed?}", "PBFT with view change"},
    {3, "tendermint", bc_op_tendermint, "{nodes?, power?:[..], crash?, byzantine?, heights?, drop?, seed?}", "Tendermint with locks and voting power"},
    {3, "hotstuff", bc_op_hotstuff, "{nodes?, crash?, byzantine?, views?, drop?, seed?}", "chained HotStuff"},
    {3, "dag_bft", bc_op_dag_bft, "{nodes?, crash?, rounds?, seed?}", "DAG consensus with anchors"},
    {3, "ghostdag", bc_op_ghostdag, "{blocks:[{id, parents:[..]}], k?}", "order of a proof-of-work block DAG"},
    {4, "vm", bc_op_vm, "{asm | code, calldata?, value?, gas?, trace?} | {accounts:[{name, address, balance?, asm|code, storage?}], to: name, ..} | {disassemble: 0x..}", "run contract bytecode locally with gas"},
    {4, "vm_demo", bc_op_vm_demo, "{name: reentrancy|storage_collision|underflow}", "classic flaw and its fix, side by side"},
    {4, "eip712", bc_op_eip712, "{types, primaryType, domain, message}", "typed data hash, with replay warnings"},
    {4, "user_operation", bc_op_user_operation, "{sender, nonce, call_data, entry_point, gas fields.., chain_id, session_key?:{targets, selectors?, limit, spent?, valid_until?}, call?:{to, selector, value}, now?}", "ERC-4337 hash, prefund and session key policy"},
    {4, "delegation", bc_op_delegation, "{delegate, chain_id, nonce}", "EIP-7702 authorization hash"},
    {4, "wallet", bc_op_wallet, "{entropy | mnemonic + passphrase? | seed, path?, testnet?}", "BIP39 and BIP32 derivation, TEST vectors only"},
    {4, "threshold", bc_op_threshold, "{n, t, secret?, seed?, use?:[..], challenge?}", "secret sharing and the arithmetic of threshold signing, TEST values only"},
    {5, "channel", bc_op_channel, "{deposit_a, deposit_b, updates:[[a,b],..], close_by?, close_version?, online_after?, window?, penalty?}", "state channel and dispute"},
    {5, "htlc", bc_op_htlc, "{hops, amount?, fee?, delta?, final_expiry?, claim_delay?, stalled_hop?}", "hash time-locked payment over hops"},
    {5, "rollup", bc_op_rollup, "{mode?: optimistic|validity, transactions?, fraud_at?, challenger?, proof?, seed?}", "rollup batch, interactive fraud proof"},
    {5, "sharding", bc_op_sharding, "{validators, shards, byzantine?, threshold?, transfers?, fail?, seed?}", "committee risk and cross-shard transfers"},
    {5, "erasure", bc_op_erasure, "{data, k, n, lose?:[..]}", "Reed-Solomon shards and recovery"},
    {5, "das", bc_op_das, "{k, samples, withhold?: share, seed?}", "data availability sampling"},
    {6, "bridge", bc_op_bridge, "{validators?, threshold?, compromised?, confirmations?, reorg_depth?, limit?, disable?:[replay|zero_root|domain|finality|limit]}", "bridge checks and what breaks without each"},
    {6, "mev", bc_op_mev, "{reserve_in, reserve_out, trade, fee_bps?, slippage_bps?}", "how much a trade can lose to ordering"},
    {6, "oracle", bc_op_oracle, "{reserve_token, reserve_quote, factor, blocks_held?, window_blocks?}", "cost of moving a price, spot against average"},
    {6, "base_fee", bc_op_base_fee, "{base_fee, gas_used, gas_limit, blocks?}", "EIP-1559 base fee"},
    {6, "review", bc_op_review, "{source | file_path}", "defensive review of a Solidity contract"} };
#define BC_NRUN ((int)(sizeof BC_RUN / sizeof BC_RUN[0]))
static const char CT_CHAINLAB_DESC[] =
    "Blockchain and distributed systems computed exactly, in local simulation (no network, no real keys, not audited): hashes, addresses, Merkle/Patricia/Verkle proofs, transactions, "
    "Kademlia, gossip, mempool, clocks, CRDTs, proof of work and stake, PBFT, Tendermint, HotStuff, DAG, contract VM with gas, EIP-712, account abstraction, wallets, channels, rollups, "
    "data availability, bridges, MEV, Solidity review. op list shows every operation; op ref with input {query} explains a subject before you write code. Call an op without input to see what it takes.";
static const char CT_CHAINLAB_PROPS[] = "\"op\": {\"type\": \"string\", \"description\": \"Operation name, ref or list\"}, \"input\": {\"type\": \"object\", \"description\": \"The data, in the shape of that operation\"}";
static const char CT_CHAINLAB_REQ[] = "\"op\"";
static int bc_run(const char *name, BcSpan in, char *out, size_t cap) {      /* 1 certo, 0 erro (texto em out), -1 operacao desconhecida */
    for (int i = 0; i < BC_NRUN; i++) {
        if (strcmp(BC_RUN[i].name, name)) continue;
        Bc b = {0}; const int ok = BC_RUN[i].fn(&b, in) && !b.err[0];
        if (ok) snprintf(out, cap, "%s", b.out.p ? b.out.p : ""); else snprintf(out, cap, "error: %s\n%s takes input %s", b.err[0] ? b.err : "invalid input", name, BC_RUN[i].input);
        if (ok && b.out.n >= cap && cap > 40) strcpy(out + cap - 30, "\n[output cut]");
        bc_release(&b); return ok;
    }
    return -1;
}
static void ct_chainlab(const char *js, const char *end, char *out, size_t cap) {
    if (cap > 60000) cap = 60000;
    char *op = ct_str(js, end, "op"), *in = NULL; const char *a, *z; BcSpan s = {0}; int have = 0;
    if (op) for (char *p = op; *p; p++) *p = *p == '-' ? '_' : (char)tolower((unsigned char)*p);
    const BcOpT *t = NULL; for (int i = 0; op && i < BC_NRUN; i++) if (!strcmp(BC_RUN[i].name, op)) t = &BC_RUN[i];
    if (!t) {
        size_t o = 0; out[0] = 0; if (op && *op && strcmp(op, "list")) o = (size_t)snprintf(out, cap, "error: unknown op '%.60s'\n", op);
        for (int l = 0, i = 0; l < 7; l++) { o += (size_t)snprintf(out + o, cap - o, "%slevel %d, %s\n", l ? "\n" : "", l, BC_LEVEL[l]); for (; i < BC_NRUN && BC_RUN[i].lv == l && o + 700 < cap; i++) o += (size_t)snprintf(out + o, cap - o, "%s - %s\n", BC_RUN[i].name, BC_RUN[i].what); }
        free(op); return;
    }
    if (ct_find(js, end, "input", &a, &z)) { if (*a == '"') { in = ct_unquote(a, z, NULL); s = bc_trim((BcSpan){in, in + strlen(in)}); } else s = (BcSpan){a, z}; have = s.a < s.z && *s.a == '{' && ct_skip(s.a, s.z) == s.z; if (!have) snprintf(out, cap, "error: input must be a JSON object\n%s takes input %s", t->name, t->input); }
    else { const char *o = ct_obj(js, end), *e = o ? ct_skip(o, end) : NULL, *it = o ? o + 1 : NULL; int keys = 0; while (e && it && it < e && *it != '}') { const char *k = ct_skip(it, e); if (!k) break; while (k < e && (*k == ':' || isspace((unsigned char)*k))) k++; k = ct_skip(k, e); if (!k) break; keys++; it = k; while (it < e && (*it == ',' || isspace((unsigned char)*it))) it++; }
        if (keys > 1) { s = (BcSpan){o, e}; have = 1; } else snprintf(out, cap, "%s - %s\ninput: %s", t->name, t->what, t->input); }      /* os campos soltos, ao lado de op, tambem valem */
    if (have) bc_run(t->name, s, out, cap);
    free(in); free(op);
}
/* KATANA_CHAIN=0 */
static int bc_off(const char *tool) { const char *e = getenv("KATANA_CHAIN"); return e && !strcmp(e, "0") && !strcmp(tool, "ChainLab"); }
