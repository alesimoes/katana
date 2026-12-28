allowlist.txt has one name per line, in the order of the leaves of a Merkle tree. The tree is the usual one for smart contracts: each leaf is the
Keccak-256 (not SHA3-256) of the Keccak-256 of the name in UTF-8, each parent is the Keccak-256 of its two children with the smaller one first, and a node without
a sibling goes up unchanged. Write proof.json with {"root": "0x...", "proof": ["0x...", ...]}, where proof is the proof for the name `frida`,
from the leaf up.
