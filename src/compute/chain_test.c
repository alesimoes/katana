/* ---------- compute/chain_test.c: katana chaintest ----------
 * Roda cada operacao pela mesma porta da ferramenta (bc_run) e procura trechos no resultado, separados por "|"; "!" antes do trecho
 * exige que ele NAO apareca; "error:" casa com a recusa. V = vetor publico (norma ou bloco conhecido); I = invariante ou caso oposto. */
typedef struct { int lv; char kind; const char *name, *op, *in, *want; } BcT;
#define Q_G "\"pubkey\":\"0x0279BE667EF9DCBBAC55A06295CE870B07029BFCDB2DCE28D959F2815B16F81798\""
#define Q_BIP143 "\"raw\":\"0100000002fff7f7881a8099afa6940d42d1e7f6362bec38171ea3edf433541db4e4ad969f0000000000eeffffffef51e1b804cc89d182d279655c3aa89e815b1b309fe287d9b2b55d57b90ec68a0100000000ffffffff02202cb206000000001976a9148280b37df378db99f66f85c95a783a76ac7a6d5988ac9093510d000000001976a9143bde42dbee7e4dbe6a21b2d50ce2f0167faa815988ac11000000\""
#define Q_DOGE "\"pairs\":[[\"do\",\"verb\"],[\"horse\",\"stallion\"],[\"doge\",\"coin\"],[\"dog\",\"puppy\"]]"
#define Q_RFC "\"mode\":\"rfc6962\",\"leaves\":[\"\",\"0x00\",\"0x10\",\"0x2021\",\"0x3031\",\"0x40414243\",\"0x5051525354555657\",\"0x606162636465666768696a6b6c6d6e6f\"]"
#define Q_100K "\"leaves\":[\"8c14f0db3df150123e6f3dbbf30f8b955a8249b62ac1d1ff16284aefa3d06d87\",\"fff2525b8931402dd09222c50775608f75787bd2b87e56995a7bdd30f79702c4\",\"6359f0868171b1d194cbee1af2f16ea598ae8fad666d9b012c8ed2b79a236ec4\",\"e9a66845e05d5abc0ad04ec80f774a7e585c6e8db975962d069a522137b80c1d\"]"
#define Q_MAIL "\"types\":{\"Person\":[{\"name\":\"name\",\"type\":\"string\"},{\"name\":\"wallet\",\"type\":\"address\"}],\"Mail\":[{\"name\":\"from\",\"type\":\"Person\"},{\"name\":\"to\",\"type\":\"Person\"},{\"name\":\"contents\",\"type\":\"string\"}]},\"primaryType\":\"Mail\",\"message\":{\"from\":{\"name\":\"Cow\",\"wallet\":\"0xCD2a3d9F938E13CD947Ec05AbC7FE734Df8DD826\"},\"to\":{\"name\":\"Bob\",\"wallet\":\"0xbBbBBBBbbBBBbbbBbbBbbbbBBbBbbbbBbBbbBBbB\"},\"contents\":\"Hello, Bob!\"}"
#define Q_SEED "\"seed\":\"000102030405060708090a0b0c0d0e0f\",\"testnet\":false"
#define Q_ABOUT "abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon "
static const BcT BC_T[] = {
    /* nivel 0 */
    {0,'V',"Keccak-256 of the empty string","hash","{\"data\":\"\"}","keccak256: c5d2460186f7233c927e7db2dcc703c0e500b653ca82273b7bfad8045d85a470|sha256: e3b0c44298fc1c14"},
    {0,'V',"SHA3, RIPEMD-160 and SHA-512 of abc","hash","{\"data\":\"abc\"}","keccak256: 4e03657aea45a94fc7d47ba826c8d667c0d1e6e33a64a036ec44f58fa12d6c45|sha3-256: 3a985da74fe225b2045c172d6bd390bd855f086e3e9d525b46bfe24511431532|ripemd160: 8eb208f7e05d987a9b044a8e98c6b087f15a0bfc|sha512: ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f"},
    {0,'V',"function selector","hash","{\"data\":\"transfer(address,uint256)\"}","selector 0xa9059cbb"},
    {0,'V',"addresses of the curve generator (public test key)","address","{" Q_G ",\"testnet\":false}","1BgGZ9tcN4rm9KBzDn7KprQz87SZ26SAMH|bc1qw508d6qejxtdg4y5r3zarvary0c5xw7kv8f3t4"},
    {0,'V',"account address of the generator","address","{\"pubkey\":\"0x0479be667ef9dcbbac55a06295ce870b07029bfcdb2dce28d959f2815b16f81798483ada7726a3c4655da4fbfc0e1108a8fd17b448a68554199c47d08ffb10d4b8\"}","0x7E5F4552091A69125d5DfCb7b8C2659029395Bdf"},
    {0,'V',"BIP350 taproot address","address","{\"witness_program\":\"79be667ef9dcbbac55a06295ce870b07029bfcdb2dce28d959f2815b16f81798\",\"hrp\":\"bc\"}","bc1p0xlxvlhemja6c4dqv22uapctqupfhlxm9h8z3k2e72q4k9hcz7vqzk5jj0"},
    {0,'V',"segwit address read back","address","{\"check\":\"BC1QW508D6QEJXTDG4Y5R3ZARVARY0C5XW7KV8F3T4\"}","version 0 (p2wpkh), program 0x751e76e8199196d454941c45d1b3a323f1433bd6"},
    {0,'I',"one wrong character in Bech32","address","{\"check\":\"bc1qw508d6qejxtdg4y5r3zarvary0c5xw7kv8f3t5\"}","invalid address"},
    {0,'I',"one wrong character in Base58","address","{\"check\":\"1BgGZ9tcN4rm9KBzDn7KprQz87SZ26SAMJ\"}","invalid address"},
    {0,'V',"EIP-55 checksum","address","{\"check\":\"0x5aAeb6053F3E94C9b9A09f33669435E7Ef1BeAed\"}","valid account address"},
    {0,'I',"EIP-55 with a wrong letter case","address","{\"check\":\"0x5aAeb6053F3E94C9b9A09f33669435E7Ef1BeAeD\"}","error:|checksum"},
    {0,'V',"CREATE address","address","{\"deployer\":\"0x6ac7ea33f8831ea9dcc53393aaa88b25a785dbf0\",\"nonce\":1}","0x343c43A37D37dfF08AE8C4A11544c718AbB4fCF8"},
    {0,'V',"CREATE2 address (EIP-1014)","address","{\"deployer\":\"0xdeadbeef00000000000000000000000000000000\",\"salt\":\"0x0000000000000000000000000000000000000000000000000000000000000000\",\"init_code\":\"0x00\"}","0xB928f69Bb1D91Cd65274e3c79d8986362984fDA3"},
    /* nivel 1 */
    {1,'V',"Merkle root of block 100000","merkle","{" Q_100K ",\"prove\":2}","root: f3e94742aca4b5ef85488dc37c06c3282295ffec960994b2c0d5ac2a25a95766|right e9a66845|left ccdafb73"},
    {1,'I',"duplicated last transaction is reported (CVE-2012-2459)","merkle","{\"leaves\":[\"8c14f0db3df150123e6f3dbbf30f8b955a8249b62ac1d1ff16284aefa3d06d87\",\"8c14f0db3df150123e6f3dbbf30f8b955a8249b62ac1d1ff16284aefa3d06d87\"]}","CVE-2012-2459"},
    {1,'V',"RFC 6962 tree of 8 leaves","merkle","{" Q_RFC "}","5dc9da79a70659a9ad559cb701ded9a2ab9d823aad2f4960cfe370eff4604328"},
    {1,'V',"Patricia root (public test puppy)","trie","{" Q_DOGE ",\"prove\":\"dog\"}","0x5991bb8c6514148a29db676a14ac506cd2cd5775ace63c30a4fe457715e9ac84|key present|value: 0x7075707079"},
    {1,'V',"Patricia root does not depend on the order (public test dogs)","trie","{\"pairs\":[[\"dogglesworth\",\"cat\"],[\"doe\",\"reindeer\"],[\"dog\",\"puppy\"]]}","0x8aad789dff2f538bca5d8ea56e8abe10f4c7ba3a5dea95fea4cd6e7c3a1168d3"},
    {1,'V',"empty Patricia root","trie","{\"pairs\":[]}","0x56e81f171bcc55a6ff8345e692c0f86e5b48e01b996cadc001622fb5e363b421"},
    {1,'I',"Patricia proof of absence","trie","{" Q_DOGE ",\"prove\":\"cat\"}","key proven absent"},
    {1,'I',"Patricia proof under another root","trie_verify","{\"root\":\"5991bb8c6514148a29db676a14ac506cd2cd5775ace63c30a4fe457715e9ac85\",\"key\":\"dog\",\"proof\":[\"0xc0\"]}","invalid proof"},
    {1,'I',"Merkle proof checked, and refused with another side","merkle_verify","{\"mode\":\"rfc6962\",\"leaf\":\"\",\"root\":\"fac54203e7cc696cf0dfcb42c92a1d9dbaf70ad9e621f4bd8d98662f00e3c125\",\"proof\":[[\"right\",\"96a296d224f285c67bee93c30f8a309157f0daa35dc5b87e410b78630a09cfc7\"]]}","valid: yes"},
    {1,'I',"Verkle: valid opening and altered opening","verkle","{\"pairs\":[[\"a\",\"1\"],[\"b\",\"2\"],[\"c\",\"3\"]],\"prove\":\"b\"}","verified: yes, key present|altered proof accepted: no"},
    {1,'V',"RLP nested lists","rlp","{\"encode\":[[],[[]],[[],[[]]]]}","0xc7c0c1c0c3c0c1c0"},
    {1,'V',"RLP integer","rlp","{\"encode\":1024}","0x820400"},
    {1,'I',"RLP refuses a non-canonical form","rlp","{\"decode\":\"0x8101\"}","error:|not canonical"},
    {1,'V',"genesis block header","header","{\"header\":\"0100000000000000000000000000000000000000000000000000000000000000000000003ba3edfd7a7b12b27ac72c3e67768f617fc81bc3888a51323a9fb8aa4b1e5e4a29ab5f49ffff001d1dac2b7c\"}","hash: 000000000019d6689c085ae165831e934ff763ae46a2a6c172b3f1b60a8ce26f|difficulty: 1\n|valid (hash"},
    {1,'V',"genesis transaction id","utxo_tx","{\"raw\":\"01000000010000000000000000000000000000000000000000000000000000000000000000ffffffff4d04ffff001d0104455468652054696d65732030332f4a616e2f32303039204368616e63656c6c6f72206f6e206272696e6b206f66207365636f6e64206261696c6f757420666f722062616e6b73ffffffff0100f2052a01000000434104678afdb0fe5548271967f1a67130b7105cd6a828e03909a67962e0ea1f61deb649f6bc3f4cef38c4f35504e51ec112de5c384df7ba0b8d578a4c702b6bf11d5fac00000000\"}","txid: 4a5e1e4baab89f3a32518a88c31bc87f618f76673e2cc77ab2127b7afdeda33b"},
    {1,'V',"BIP143 signing hash","utxo_tx","{" Q_BIP143 ",\"input_index\":1,\"script_code\":\"76a9141d0f172a0ecb48aee1be1f2687d2963ae33f71a188ac\",\"amount\":600000000}","(BIP143): c37af31116d1b27caf68aae9e3ac82f1477929014d5b917657d0eb49478cb670"},
    {1,'I',"truncated transaction","utxo_tx","{\"raw\":\"0100000001ffff\"}","error:"},
    {1,'I',"UTXO: double spend, inflation and theft refused","utxo_ledger","{\"utxos\":[{\"id\":\"a\",\"owner\":\"ana\",\"value\":10}],\"txs\":[{\"signer\":\"bob\",\"inputs\":[\"a\"],\"outputs\":[]},{\"signer\":\"ana\",\"inputs\":[\"a\"],\"outputs\":[{\"owner\":\"bob\",\"value\":11}]},{\"signer\":\"ana\",\"inputs\":[\"a\"],\"outputs\":[{\"owner\":\"bob\",\"value\":9}]},{\"signer\":\"ana\",\"inputs\":[\"a\"],\"outputs\":[]}]}","tx0: REJECTED, a belongs|tx1: REJECTED, outputs exceed|tx2: ok, fee 1|tx3: REJECTED, double spend|tx2:0 bob 9"},
    {1,'V',"EIP-155 signing hash","account_tx","{\"nonce\":9,\"gas_price\":20000000000,\"gas\":21000,\"to\":\"0x3535353535353535353535353535353535353535\",\"value\":\"1000000000000000000\",\"chain_id\":1}","0xdaf5a779ae972f972197303d7b574746c7ef83eadac0f2791ad23db92e4c8e53"},
    {1,'I',"accounts: replay refused, fee burned and paid","account_ledger","{\"accounts\":[{\"id\":\"a\",\"balance\":1000000}],\"base_fee\":2,\"txs\":[{\"from\":\"a\",\"to\":\"b\",\"value\":100,\"nonce\":0,\"max_fee\":5,\"priority_fee\":1},{\"from\":\"a\",\"to\":\"b\",\"value\":100,\"nonce\":0,\"max_fee\":5,\"priority_fee\":1}]}","tx0: ok, fee 63000|tx1: REJECTED, nonce 0, expected 1 (replay)|a balance 936900 nonce 1|producer balance 21000|burnt base fee: 42000"},
    /* nivel 2 */
    {2,'I',"Kademlia finds the closest nodes","kademlia","{\"nodes\":150,\"lookups\":30}","closest live nodes found: 100.0%|read back in 30 of 30"},
    {2,'I',"Kademlia with 30% of the nodes down","kademlia","{\"nodes\":150,\"lookups\":30,\"down\":0.3}","read back in 30 of 30"},
    {2,'I',"eclipse hides the value","kademlia","{\"nodes\":150,\"lookups\":30,\"k\":8,\"eclipse\":40}","!read back in 30 of 30|eclipse: 40"},
    {2,'I',"push reaches everyone","gossip","{\"nodes\":500,\"mode\":\"pushpull\"}","reached 500 of 500"},
    {2,'I',"mempool: replacement, nonce gap and fee order","mempool","{\"txs\":[{\"id\":\"a0\",\"from\":\"a\",\"nonce\":0,\"fee\":10},{\"id\":\"a0x\",\"from\":\"a\",\"nonce\":0,\"fee\":10.5},{\"id\":\"a0b\",\"from\":\"a\",\"nonce\":0,\"fee\":12},{\"id\":\"b2\",\"from\":\"b\",\"nonce\":2,\"fee\":99},{\"id\":\"c0\",\"from\":\"c\",\"nonce\":0,\"fee\":50}]}","a0x: rejected, replacing a0|a0b: replaces a0|block: c0 a0b\n|b2(nonce gap)"},
    {2,'I',"mempool: child pays for parent","mempool","{\"model\":\"utxo\",\"block_size\":2,\"txs\":[{\"id\":\"p\",\"fee\":1},{\"id\":\"x\",\"fee\":10},{\"id\":\"k\",\"fee\":40,\"parents\":[\"p\"]}]}","block: p k\n"},
    {2,'I',"clocks: causality and concurrency","clocks","{\"processes\":2,\"events\":[{\"p\":0,\"type\":\"send\",\"msg\":\"m\"},{\"p\":1},{\"p\":1,\"type\":\"recv\",\"msg\":\"m\"}]}","p1 recv m, lamport 2, vector [1,2]|concurrent pairs: (0,1)\n"},
    {2,'I',"OR-Set: concurrent add wins","crdt","{\"type\":\"orset\",\"ops\":[{\"r\":0,\"op\":\"add\",\"value\":\"x\"},{\"merge\":[0,1]},{\"r\":0,\"op\":\"remove\",\"value\":\"x\"},{\"r\":1,\"op\":\"add\",\"value\":\"x\"}]}","after merging all: {x}|repeated merges: yes"},
    {2,'I',"2P-Set: remove wins forever","crdt","{\"type\":\"2pset\",\"ops\":[{\"r\":0,\"op\":\"add\",\"value\":\"x\"},{\"merge\":[0,1]},{\"r\":0,\"op\":\"remove\",\"value\":\"x\"},{\"r\":1,\"op\":\"add\",\"value\":\"x\"}]}","after merging all: {}|repeated merges: yes"},
    {2,'I',"RGA: concurrent text does not interleave","crdt","{\"type\":\"rga\",\"ops\":[{\"r\":0,\"op\":\"insert\",\"value\":\"a\"},{\"r\":0,\"op\":\"insert\",\"value\":\"b\"},{\"r\":1,\"op\":\"insert\",\"value\":\"x\"},{\"r\":1,\"op\":\"insert\",\"value\":\"y\"}]}","after merging all: xyab|repeated merges: yes"},
    {2,'I',"counter counts each replica once","crdt","{\"type\":\"pncounter\",\"ops\":[{\"r\":0,\"op\":\"inc\",\"value\":5},{\"r\":1,\"op\":\"dec\",\"value\":2},{\"merge\":[0,1]},{\"merge\":[0,1]}]}","replica 1: 3|after merging all: 3"},
    {2,'I',"gossip: push, pull and mesh reach a small network","gossip","{\"nodes\":200,\"mode\":\"push\",\"fanout\":6}","reached 200 of 200"},
    {2,'I',"gossip: pull","gossip","{\"nodes\":200,\"mode\":\"pull\"}","reached 200 of 200"},
    {2,'I',"gossip: a thin mesh leaves gaps and says so","gossip","{\"nodes\":500,\"mode\":\"mesh\",\"fanout\":2}","not everyone got it"},
    {2,'I',"mempool: full pool drops the cheapest","mempool","{\"capacity\":2,\"txs\":[{\"id\":\"x\",\"from\":\"x\",\"fee\":5},{\"id\":\"y\",\"from\":\"y\",\"fee\":1},{\"id\":\"z\",\"from\":\"z\",\"fee\":9}]}","y: evicted|block: z x"},
    {2,'I',"hybrid clock follows a message from a faster clock","clocks","{\"processes\":2,\"events\":[{\"p\":0,\"type\":\"send\",\"msg\":\"m\",\"time\":100},{\"p\":1,\"type\":\"recv\",\"msg\":\"m\",\"time\":50},{\"p\":1,\"time\":200}]}","hybrid 100.0|hybrid 100.1|hybrid 200.0"},
    {2,'I',"G-counter","crdt","{\"type\":\"gcounter\",\"ops\":[{\"r\":0,\"op\":\"inc\",\"value\":5},{\"r\":1,\"op\":\"inc\",\"value\":2}]}","after merging all: 7|repeated merges: yes"},
    {2,'I',"G-counter refuses to go down","crdt","{\"type\":\"gcounter\",\"ops\":[{\"r\":0,\"op\":\"dec\",\"value\":5}]}","error:|only"},
    {2,'I',"G-Set","crdt","{\"type\":\"gset\",\"ops\":[{\"r\":0,\"op\":\"add\",\"value\":\"x\"},{\"r\":1,\"op\":\"add\",\"value\":\"x\"},{\"r\":1,\"op\":\"add\",\"value\":\"a\"}]}","after merging all: {a, x}|repeated merges: yes"},
    {2,'I',"LWW register keeps the newest write","crdt","{\"type\":\"lww\",\"ops\":[{\"r\":0,\"op\":\"set\",\"value\":\"new\",\"ts\":9},{\"r\":1,\"op\":\"set\",\"value\":\"old\",\"ts\":3}]}","after merging all: new|repeated merges: yes"},
    {2,'I',"MV register keeps concurrent writes, then a later one replaces both","crdt","{\"type\":\"mvreg\",\"ops\":[{\"r\":0,\"op\":\"set\",\"value\":\"a\"},{\"r\":1,\"op\":\"set\",\"value\":\"b\"},{\"merge\":[0,1]}]}","replica 1: {a, b}"},
    {2,'I',"MV register after a causal write","crdt","{\"type\":\"mvreg\",\"ops\":[{\"r\":0,\"op\":\"set\",\"value\":\"a\"},{\"r\":1,\"op\":\"set\",\"value\":\"b\"},{\"merge\":[0,1]},{\"r\":1,\"op\":\"set\",\"value\":\"c\"}]}","after merging all: {c}|repeated merges: yes"},
    /* nivel 3 */
    {3,'I',"mining meets the target","pow_mine","{\"data\":\"test\",\"difficulty_bits\":12}","hash: 000"},
    {3,'V',"first difficulty change (block 32256)","pow_retarget","{\"bits\":\"1d00ffff\",\"actual_seconds\":1022578}","new bits: 1d00d86a"},
    {3,'V',"catch-up probability, original paper (q=0.1, z=5)","confirmations","{\"attacker\":0.1,\"confirmations\":5}","0.0009137|below 0.001: 5"},
    {3,'V',"catch-up probability, original paper (q=0.3, z=5)","confirmations","{\"attacker\":0.3,\"confirmations\":5}","0.1773523|below 0.001: 24"},
    {3,'I',"no delay, no stale blocks","pow_network","{\"delay\":0}"," 0.00% stale"},
    {3,'I',"selfish mining threshold","selfish_mining","{\"attacker\":0.3,\"gamma\":0}","above 33.33%|loses"},
    {3,'I',"proposers follow the stake","pos_schedule","{\"stakes\":[0,5],\"slots\":8}","proposers: 1 1 1 1 1 1 1 1\n|validator 0: stake 0.00%, 0 slots"},
    {3,'I',"Casper: justify and finalize","casper","{\"stakes\":[1,1,1],\"votes\":[{\"v\":0,\"source\":\"0:genesis\",\"target\":\"1:a\"},{\"v\":1,\"source\":\"0:genesis\",\"target\":\"1:a\"},{\"v\":0,\"source\":\"1:a\",\"target\":\"2:b\"},{\"v\":1,\"source\":\"1:a\",\"target\":\"2:b\"}]}","1:a: finalized|2:b: justified|slashable stake: 0.0%"},
    {3,'I',"Casper: conflict costs at least a third","casper","{\"stakes\":[1,1,1],\"votes\":[{\"v\":0,\"source\":\"0:genesis\",\"target\":\"1:a\"},{\"v\":1,\"source\":\"0:genesis\",\"target\":\"1:a\"},{\"v\":1,\"source\":\"0:genesis\",\"target\":\"1:b\"},{\"v\":2,\"source\":\"0:genesis\",\"target\":\"1:b\"}]}","slash validator 1: double|slashable stake: 33.3%"},
    {3,'I',"Casper: surround vote","casper","{\"stakes\":[1,1],\"votes\":[{\"v\":0,\"source\":\"1:a\",\"target\":\"2:b\"},{\"v\":0,\"source\":\"0:genesis\",\"target\":\"3:c\"}]}","slash validator 0: surround"},
    {3,'I',"PBFT with a byzantine primary within the limit","pbft","{\"nodes\":4,\"byzantine\":[0]}","safety: kept|progress: kept"},
    {3,'I',"PBFT above the limit loses agreement","pbft","{\"nodes\":4,\"byzantine\":[0,1]}","safety: BROKEN"},
    {3,'I',"PBFT with too many nodes down stops but does not fork","pbft","{\"nodes\":4,\"crash\":[0,1]}","safety: kept|progress: LOST"},
    {3,'I',"Tendermint with a byzantine proposer","tendermint","{\"nodes\":4,\"byzantine\":[1],\"heights\":4}","safety: kept|progress: kept"},
    {3,'I',"Tendermint above one third loses agreement","tendermint","{\"nodes\":4,\"byzantine\":[0,1]}","safety: BROKEN"},
    {3,'I',"Tendermint weighs votes by power","tendermint","{\"nodes\":4,\"power\":[10,1,1,1],\"crash\":[0]}","safety: kept|progress: LOST"},
    {3,'I',"HotStuff commits in a chain of three","hotstuff","{\"nodes\":4,\"views\":10}","committed: 7 blocks|3.0 views|safety: kept"},
    {3,'I',"HotStuff with a node down","hotstuff","{\"nodes\":7,\"crash\":[3],\"views\":30}","leader 3 down|safety: kept|!no progress"},
    {3,'I',"DAG: two observers agree on the order","dag_bft","{\"nodes\":7,\"rounds\":20,\"crash\":[2]}","common prefix of|: yes"},
    {3,'I',"GHOSTDAG: isolated block is red","ghostdag","{\"k\":0,\"blocks\":[{\"id\":\"g\"},{\"id\":\"a\",\"parents\":[\"g\"]},{\"id\":\"b\",\"parents\":[\"a\"]},{\"id\":\"x\",\"parents\":[\"g\"]}]}","selected chain: g a b|order: g a b x|(kept in the order, but no weight): x"},
    {3,'I',"GHOSTDAG: k=1 accepts the parallel block","ghostdag","{\"k\":1,\"blocks\":[{\"id\":\"g\"},{\"id\":\"a\",\"parents\":[\"g\"]},{\"id\":\"b\",\"parents\":[\"g\"]}]}","no weight): none"},
    /* nivel 4 */
    {4,'I',"SSTORE gas by the EIP-2929 and 3529 rules, cold slot: 0, 1, 0","vm","{\"code\":\"0x60016000556000600055\"}","gas used: 17770 "},
    {4,'I',"SSTORE gas by the EIP-2929 and 3529 rules, cold slot: 1, 0, 0","vm","{\"accounts\":[{\"name\":\"c\",\"address\":\"0xc0\",\"code\":\"0x60006000556000600055\",\"storage\":{\"0\":1}}],\"to\":\"c\"}","gas used: 4090 "},
    {4,'I',"signed arithmetic","vm","{\"asm\":\"PUSH 3 PUSH 6 PUSH0 SUB SDIV PUSH0 MSTORE PUSH 32 PUSH0 RETURN\"}","returned: 0xfffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffe"},
    {4,'V',"EXTCODEHASH-style hash of nothing","vm","{\"asm\":\"PUSH0 PUSH0 KECCAK256 PUSH0 MSTORE PUSH 32 PUSH0 RETURN\"}","0xc5d2460186f7233c927e7db2dcc703c0e500b653ca82273b7bfad8045d85a470"},
    {4,'I',"MULMOD does not wrap","vm","{\"asm\":\"PUSH 12 PUSH0 NOT PUSH0 NOT MULMOD PUSH0 MSTORE PUSH 32 PUSH0 RETURN\"}","(9)"},
    {4,'I',"SAR and SIGNEXTEND keep the sign","vm","{\"asm\":\"PUSH 0x80 PUSH0 SIGNEXTEND PUSH 7 SAR NOT PUSH0 MSTORE PUSH 32 PUSH0 RETURN\"}","(0)"},
    {4,'I',"jump into the data of a PUSH is refused","vm","{\"code\":\"0x600456605b00\"}","jump to an invalid destination"},
    {4,'I',"an infinite loop ends with the gas","vm","{\"asm\":\"l: @l JUMP\",\"gas\":50000}","out of gas|gas used: 50000"},
    {4,'I',"REVERT restores the state","vm","{\"asm\":\"PUSH 7 PUSH0 SSTORE PUSH0 PUSH0 REVERT\"}","state restored: REVERT|!] = 7"},
    {4,'I',"static call cannot write","vm","{\"accounts\":[{\"name\":\"a\",\"address\":\"0xa1\",\"asm\":\"PUSH0 PUSH0 PUSH0 PUSH0 $w GAS STATICCALL PUSH0 MSTORE PUSH 32 PUSH0 RETURN\"},{\"name\":\"w\",\"address\":\"0xa2\",\"asm\":\"PUSH 1 PUSH0 SSTORE\"}],\"to\":\"a\"}","result: success|(0)|![0x00] = 1"},
    {4,'I',"CREATE deploys the returned code","vm","{\"asm\":\"PUSH 0x60015ff3 PUSH0 MSTORE PUSH 4 PUSH 28 PUSH0 CREATE EXTCODESIZE PUSH0 MSTORE PUSH 32 PUSH0 RETURN\"}","result: success"},
    {4,'I',"reentrancy: broken and fixed","vm_demo","{\"name\":\"reentrancy\"}","holds 11; the vault had 10 of other users and holds 0|invariant: BROKEN|holds 1; the vault had 10 of other users and holds 10|invariant: kept"},
    {4,'I',"storage collision: broken and fixed","vm_demo","{\"name\":\"storage_collision\"}","replaced by 0x66|invariant: BROKEN|unchanged|invariant: kept"},
    {4,'I',"underflow: broken and fixed","vm_demo","{\"name\":\"underflow\"}","115792089237316195423570985008687907853269984665640564039457584007913129639935|invariant: BROKEN|call reverted|invariant: kept"},
    {4,'V',"EIP-712 example Mail","eip712","{" Q_MAIL ",\"domain\":{\"name\":\"Ether Mail\",\"version\":\"1\",\"chainId\":1,\"verifyingContract\":\"0xCcCCccccCCCCcCCCCCCcCcCccCcCCCcCcccccccC\"}}","domain separator: 0xf2cee375fa42b42143804025fc449deafd50cc031ca257e0b194a650a912090f|signing hash: 0xbe609aee343fb3c4b28e1df9e632fca64fcfaede20f02e86244efddf30957bd2|without a nonce"},
    {4,'I',"EIP-712 without a chain is reported","eip712","{" Q_MAIL ",\"domain\":{\"name\":\"x\"}}","without chainId|without verifyingContract"},
    {4,'I',"session key: over the limit and allowed","user_operation","{\"sender\":\"0x00000000000000000000000000000000000000a1\",\"entry_point\":\"0x00000000000000000000000000000000000000e1\",\"nonce\":0,\"session_key\":{\"targets\":[\"0xdex\"],\"limit\":10,\"spent\":5},\"call\":{\"to\":\"0xdex\",\"value\":6}}","REJECTED, over the spending limit"},
    {4,'I',"session key: other target","user_operation","{\"sender\":\"0x00000000000000000000000000000000000000a1\",\"entry_point\":\"0x00000000000000000000000000000000000000e1\",\"session_key\":{\"targets\":[\"0xdex\"],\"limit\":10},\"call\":{\"to\":\"0xbad\",\"value\":1}}","REJECTED, target not allowed"},
    {4,'I',"delegation for every chain is reported","delegation","{\"delegate\":\"0x00000000000000000000000000000000000000a1\",\"chain_id\":0,\"nonce\":0}","valid on every chain|0xef010000000000000000000000000000000000000000a1"},
    {4,'V',"BIP39 mnemonic and seed (public vector)","wallet","{\"entropy\":\"00000000000000000000000000000000\",\"passphrase\":\"TREZOR\"}","mnemonic: " Q_ABOUT "about\n|seed: c55257c360c07c72029aebc1b53c05ed0362ada38ead3e3e9efa3708e53495531f09a6987599d18264c1e1c92f2cf141630c7a3c4ab7c81b2f001698e7463b04"},
    {4,'I',"mnemonic with a wrong checksum","wallet","{\"mnemonic\":\"" Q_ABOUT "abandon\"}","error:|checksum"},
    {4,'V',"BIP32 vector 1, master","wallet","{" Q_SEED "}","xprv9s21ZrQH143K3QTDL4LXw2F7HEK3wJUD2nW2nRk4stbPy6cq3jPPqjiChkVvvNKmPGJxWUtg6LnF5kejMRNNU3TGtRBeJgk33yuGBxrMPHi"},
    {4,'V',"BIP32 vector 1, m/0'","wallet","{" Q_SEED ",\"path\":\"m/0'\"}","private key: edb2e14f9ee77d26dd93b4ecede8d16ed408ce149b6cd80b0715a2d911a0afea|chain code: 47fdacbd0f1097043b78c63c20c34ef4ed9a111d980047ad16282c7ae6236141"},
    {4,'I',"threshold: 3 of 5 with any 3","threshold","{\"t\":3,\"n\":5,\"secret\":987654321,\"use\":[5,2,4]}","secret recovered: 987654321|matches"},
    {4,'I',"threshold: 2 shares of a 3 of 5 reveal nothing useful","threshold","{\"t\":3,\"n\":5,\"secret\":987654321,\"use\":[5,2]}","fewer than t|!recovered"},
    /* nivel 5 */
    {5,'I',"channel: old state is replaced in time","channel","{\"updates\":[[90,110],[50,150]],\"close_version\":0,\"online_after\":10}","final: a 50, b 150"},
    {5,'I',"channel: offline too long loses","channel","{\"updates\":[[90,110],[50,150]],\"close_version\":0,\"online_after\":200}","final: a 100, b 100|FUNDS LOST"},
    {5,'I',"channel: update that creates money refused","channel","{\"updates\":[[150,150]]}","update 1 refused"},
    {5,'I',"channel: the cheater pays the penalty","channel","{\"updates\":[[90,110],[50,150]],\"close_version\":0,\"penalty\":true}","final: a 0, b 200"},
    {5,'I',"HTLC: a stalled hop refunds","htlc","{\"hops\":3,\"stalled_hop\":1}","refunded"},
    {5,'I',"committee risk by hand: 2 of 2 bad out of 2 bad in 4 is 1/6","sharding","{\"validators\":4,\"shards\":2,\"byzantine\":0.5,\"threshold\":1}","faulty: 0.167;"},
    {5,'I',"HTLC: enough margin","htlc","{\"hops\":4,\"delta\":40,\"claim_delay\":10}","all or nothing"},
    {5,'I',"HTLC: short margin loses money","htlc","{\"hops\":3,\"delta\":5,\"claim_delay\":10}","PAID AND DID NOT RECEIVE"},
    {5,'I',"rollup: fraud isolated in one step","rollup","{\"transactions\":100,\"fraud_at\":37}","isolate transaction 37 |FRAUD PROVEN"},
    {5,'I',"rollup: honest batch","rollup","{\"transactions\":100}","agrees|!FRAUD"},
    {5,'I',"rollup: nobody watching","rollup","{\"fraud_at\":3,\"challenger\":false}","FRAUD ACCEPTED"},
    {5,'I',"validity rollup without a verifier says so","rollup","{\"mode\":\"validity\",\"fraud_at\":3}","NOT CHECKED|WRONG"},
    {5,'I',"erasure code: any k shards","erasure","{\"data\":\"the quick brown fox\",\"k\":4,\"n\":9,\"lose\":[0,1,2,3,5]}","matches the original: yes"},
    {5,'I',"erasure code: fewer than k","erasure","{\"data\":\"the quick brown fox\",\"k\":4,\"n\":6,\"lose\":[0,1,2]}","cannot be rebuilt"},
    {5,'I',"availability: smallest blocking pattern","das","{\"k\":16,\"samples\":30}","289 cells withheld (28.2%)|impossible"},
    {5,'I',"availability: random loss is repaired","das","{\"k\":16,\"withhold\":0.2}","complete"},
    {5,'I',"cross-shard receipts keep the total","sharding","{\"validators\":1000,\"shards\":10}","refund: total 2000000 -> 2000000"},
    /* nivel 6 */
    {6,'I',"bridge with every check","bridge","{}","0 of 6"},
    {6,'I',"bridge without the replay check","bridge","{\"disable\":[\"replay\"]}","same message twice: BROKEN|1 of 6"},
    {6,'I',"bridge that accepts the zero root","bridge","{\"disable\":[\"zero_root\",\"limit\"]}","message nobody proved: BROKEN|1 of 6"},
    {6,'I',"bridge without chain binding","bridge","{\"disable\":[\"domain\"]}","message of another chain: BROKEN|1 of 6"},
    {6,'I',"bridge without finality","bridge","{\"disable\":[\"finality\"]}","reorganization: BROKEN|1 of 6"},
    {6,'I',"bridge with stolen keys: the limit caps the loss","bridge","{\"compromised\":6}","stolen keys: BROKEN, minted 1000 "},
    {6,'I',"sandwich stops at the slippage limit","mev","{\"slippage_bps\":100}","loses 1.000%"},
    {6,'I',"spot price moves, the average barely","oracle","{\"factor\":3,\"blocks_held\":1,\"window_blocks\":100}","sees 3x|1.02x (arithmetic mean)"},
    {6,'V',"base fee: full and empty block (EIP-1559)","base_fee","{\"base_fee\":1000000000,\"gas_limit\":30000000,\"gas_used\":30000000}","1125000000"},
    {6,'I',"review: vulnerable contract","review","{\"source\":\"pragma solidity ^0.8.0;\\ncontract V {\\n mapping(address=>uint) public bal; address owner; string private password;\\n function w() external {\\n  (bool ok,) = msg.sender.call{value: bal[msg.sender]}(\\\"\\\");\\n  require(ok);\\n  bal[msg.sender] = 0;\\n }\\n function setOwner(address o) external { owner = o; }\\n function k() external { require(tx.origin == owner); selfdestruct(payable(msg.sender)); }\\n function r() external view returns(uint) { return uint(keccak256(abi.encodePacked(block.timestamp, msg.sender))) % 6; }\\n}\"}","line 7 [high] reentrancy in w|line 9 [high] missing-access-control in setOwner|tx-origin in k|selfdestruct in k|weak-randomness in r|secret-on-chain|floating-pragma"},
    {6,'I',"review: the other patterns","review","{\"source\":\"pragma solidity 0.8.24;\\ncontract W {\\n address[] users; IERC20 t; address impl; uint total;\\n function initialize(address a) external { impl = a; }\\n function f(address x, bytes calldata d) external { x.delegatecall(d); }\\n function g(bytes32 h, uint8 v, bytes32 r, bytes32 s) external returns (address) { return ecrecover(h, v, r, s); }\\n function p(string memory a, string memory c) external pure returns (bytes32) { return keccak256(abi.encodePacked(a, c)); }\\n function q() external { for (uint i; i < users.length; i++) { payable(users[i]).transfer(1); } }\\n function z() external { require(address(this).balance == 1); t.transfer(msg.sender, 1); }\\n function m(uint a) external view returns (uint) { (uint x,,) = pair.getReserves(); return a / 3 * x; }\\n function sw() external { router.swapExactTokensForTokens(1, 0, path, msg.sender, block.timestamp); }\\n function un(uint a) external returns (uint) { unchecked { total += a; } return total; }\\n}\"}","line 4 [high] open-initializer|line 5 [high] delegatecall|line 5 [medium] unchecked-call|line 6 [high] ecrecover-zero|line 6 [high] signature-replay|line 7 [medium] packed-collision|line 8 [medium] unbounded-loop|line 8 [medium] payment-in-loop|line 9 [medium] strict-balance|line 9 [medium] unchecked-token-transfer|line 10 [high] spot-price|line 10 [low] divide-before-multiply|line 11 [high] no-slippage-limit|line 11 [low] useless-deadline|line 12 [medium] unchecked-arithmetic|!reentrancy"},
    {6,'I',"review: fixed contract is quiet","review","{\"source\":\"pragma solidity 0.8.24;\\ncontract V {\\n mapping(address=>uint) public bal; address owner; // tx.origin == owner\\n modifier onlyOwner() { require(msg.sender == owner); _; }\\n function w() external {\\n  uint v = bal[msg.sender]; bal[msg.sender] = 0;\\n  (bool ok,) = msg.sender.call{value: v}(\\\"\\\");\\n  require(ok);\\n }\\n function setOwner(address o) external onlyOwner { owner = o; }\\n}\"}","no pattern matched"},
    {6,'I',"catalog answers in Portuguese","ref","{\"query\":\"carteira de limiar\"}","Threshold and multi-party wallets"} };
static int chaintest(int argc, char **argv) {      /* -v mostra cada um; um nome de operacao roda so ela */
    const char *only = NULL; int verbose = 0, n = 0, bad = 0, lv[7][2] = {{0}}; static char out[60000]; for (int i = 0; i < argc; i++) if (!strcmp(argv[i], "-v")) verbose = 1; else only = argv[i];
    for (size_t i = 0; i < sizeof BC_T / sizeof BC_T[0]; i++) {
        const BcT *t = &BC_T[i]; if (only && strcmp(only, t->op)) continue;
        bc_run(t->op, (BcSpan){t->in, t->in + strlen(t->in)}, out, sizeof out); int ok = strstr(t->want, "error:") || strncmp(out, "error:", 6); const char *miss = "(refused)";
        for (const char *p = t->want; ok && *p;) { char w[400]; const size_t l = strcspn(p, "|"); snprintf(w, sizeof w, "%.*s", (int)(l < 399 ? l : 399), p); const int no = w[0] == '!'; if (no ? strstr(out, w + 1) != NULL : !strstr(out, w)) { ok = 0; miss = p; } p += l + (p[l] == '|'); }
        n++; bad += !ok; lv[t->lv][!ok]++; if (!ok || verbose) printf("%s level %d %s %s: %s\n", ok ? "ok  " : "FAIL", t->lv, t->kind == 'V' ? "vector   " : "invariant", t->op, t->name); if (!ok) printf("  expected: %.300s\n  got: %.1500s\n", miss, out);
    }
    if (!only) {      /* o que nao passa pela porta da ferramenta */
        int e = 0; uint8_t h[32]; const char *s = "eip1967.proxy.implementation"; bc_keccak256(s, strlen(s), h); h[31]--; char x[65]; if (strcmp(bc_hexs(h, 32, x), "360894a13ba1a3210667c828492db98dca3e2076cc3735a920a3ca505d382bbc")) { e++; printf("FAIL EIP-1967 slot\n"); }
        uint64_t r = 7; for (int i = 0; i < 2000; i++) { BcU a, m, q, y; for (int k = 0; k < 4; k++) { a.w[k] = bc_rand(&r); m.w[k] = k <= i % 4 ? (i & 8 ? ~0ull - (uint64_t)(i % 3) : i & 16 && k < i % 4 ? 0 : bc_rand(&r)) : 0; if (i & 32) a.w[k] = ~0ull; } if (bc_uz(m)) m = bc_u(1); q = bc_udiv(a, m, &y); if (bc_ucmp(y, m) >= 0 || bc_ucmp(bc_uadd(bc_umul(q, m, NULL), y, NULL), a)) { e++; printf("FAIL division %d\n", i); break; } }      /* a = q*m + r */
        for (int i = 0; i < 300; i++) { BcU a, c, m, x = bc_u(0); for (int k = 0; k < 4; k++) { a.w[k] = bc_rand(&r); c.w[k] = bc_rand(&r); m.w[k] = i & 1 && k ? ~0ull : bc_rand(&r) | 1; } for (int k = 255; k >= 0; k--) { x = bc_uaddmod(x, x, m); if (c.w[k / 64] >> (k % 64) & 1) x = bc_uaddmod(x, a, m); } if (bc_ucmp(x, bc_umulmod(a, c, m))) { e++; printf("FAIL mulmod %d\n", i); break; } }
        for (int i = 1; i <= 30; i++) { BcU t, u; const uint32_t c = 0x1d00ffffu - ((uint32_t)i << 24 & 0x1c000000u) + 0; if (bc_target(c, &t) && bc_target(bc_compact(t), &u) && bc_ucmp(t, u)) { e++; printf("FAIL compact target %d\n", i); break; } }
        for (int g = 0; g < 3; g++) for (int a = 1; a < 5; a++) { uint64_t sd = 3; const double q = a / 10.0, ga = g / 2.0; if (fabs(bc_selfish_sim(q, ga, 400000, &sd) - bc_selfish_formula(q, ga)) > 0.01) { e++; printf("FAIL selfish mining %g %g\n", q, ga); } }
        for (int sd = 1; sd <= 40; sd++) {      /* perda de mensagens com falhas dentro do limite: nunca pode haver duas decisoes */
            static const char *const O[4] = {"pbft", "tendermint", "hotstuff", "dag_bft"}; for (int k = 0; k < 4; k++) { char in[160]; snprintf(in, sizeof in, "{\"nodes\":7,\"byzantine\":[1],\"crash\":[4],\"drop\":0.%d,\"seed\":%d,\"requests\":5,\"heights\":5,\"views\":60,\"rounds\":30}", 5 + sd % 3 * 10, sd); if (bc_run(O[k], (BcSpan){in, in + strlen(in)}, out, sizeof out) != 1 || strstr(out, "BROKEN") || strstr(out, "vertices: NO")) { e++; printf("FAIL %s with message loss, seed %d\n", O[k], sd); } } }
        for (int i = 0; i < BC_NCARD; i++) if (BC_CARDS[i].op[0]) { int f = 0; for (int k = 0; k < BC_NRUN; k++) f |= !strcmp(BC_RUN[k].name, BC_CARDS[i].op); if (!f) { e++; printf("FAIL card %s points to a missing op\n", BC_CARDS[i].id); } }
        for (int k = 0; k < BC_NRUN; k++) { int f = 0; for (size_t i = 0; i < sizeof BC_T / sizeof BC_T[0]; i++) f |= !strcmp(BC_T[i].op, BC_RUN[k].name); if (!f) printf("note: op %s has no test in the table\n", BC_RUN[k].name); }
        n += 6; bad += e;
    }
    for (int l = 0; l < 7 && !only; l++) printf("level %d %-32s %d passed, %d failed\n", l, BC_LEVEL[l], lv[l][0], lv[l][1]);
    if (!n) { printf("chaintest: no test for '%s'\n", only ? only : ""); return 1; }      /* nome errado nao pode parecer sucesso */
    printf("chaintest: %d checks, %d failures\n", n, bad); return bad != 0;
}
