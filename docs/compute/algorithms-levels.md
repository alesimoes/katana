# Advanced algorithms by level of computing

What the agent's algorithm catalog holds beyond the basic entries, level by level, from hardware up to machine learning. The data is
`data/coder/algo/advanced.txt`; the `AlgorithmRef` tool reads it after `catalog.txt`.

Status of an item:

- **Implemented and tested**: reference code in C and in Python, and both pass their own tests. 60 items.
- **Catalog only**: a card with complexity, when to use it and when not to, without code. 49 items.
- **Out**: not in this part of the catalog. The 30 rows listed are the known gaps, not everything that exists.

## Languages

| Language | Files | State |
|---|---|---|
| C | `data/coder/algo/c/<id>.c` | compiled with warnings as errors; tests pass under the address and undefined-behaviour sanitizers, or the thread sanitizer for code with atomics |
| Python | `data/coder/algo/py/<id>.py` | tests pass |
| Rust | `data/coder/algo/rs/<id>.rs` | written, **never compiled** (no Rust compiler on the machine); it does not count as implemented, and the first line of each file says so |

Run the tests with `sh tools/tooltest/algo_adv.sh [--c|--py] [id ...]`. With `rustc` installed, the full run also compiles and tests the Rust
files; until that happens, expect some of them to need fixes.

The code is for reference: it favours clarity and correctness over speed, and nothing here was benchmarked. In Python the concurrency
entries show the logic only; the interpreter does not expose memory ordering.

## Summary

| Level | Implemented and tested | Catalog only | Out |
|---|---|---|---|
| Hardware and memory | 6 | 4 | 3 |
| Data structures | 7 | 7 | 4 |
| Algorithms | 14 | 10 | 4 |
| Concurrency | 6 | 5 | 3 |
| Operating systems and databases | 8 | 7 | 4 |
| Compilers | 9 | 5 | 3 |
| Distributed systems | 5 | 5 | 4 |
| Machine learning | 5 | 6 | 5 |

## 1. Hardware and memory

| Item | Status | Time | Note |
|---|---|---|---|
| Set-associative cache simulator (LRU, write-back) (`set_assoc_cache`) | implemented and tested | O(ways) per access | see why an access pattern misses: capacity, conflicts, power-of-two strides |
| MESI cache coherence (`mesi_protocol`) | implemented and tested | O(cores) per bus event | explain or measure invalidation traffic and false sharing between cores |
| Page table walk with TLB (4 levels, 4 KiB and 2 MiB pages) (`page_table_walk`) | implemented and tested | O(levels) on a TLB miss, O(1) on a hit | understand address translation, page faults and why large pages reduce TLB misses |
| Cache-blocked matrix multiplication (`cache_blocked_matmul`) | implemented and tested | O(n^3) | dense products larger than the cache when no tuned library is at hand |
| Eytzinger layout search (`eytzinger_search`) | implemented and tested | O(log n), O(n) to build | many lower-bound queries on a large array that does not change |
| Branch predictors (2-bit counter and gshare) (`branch_predictor`) | implemented and tested | O(1) per branch | understand why unpredictable branches are slow and when to write branch-free code |
| Store buffer and TSO memory model (`store_buffer_tso`) | catalog only | n/a | reason about why a store followed by a load of another address needs a fence on x86, and why ARM needs more |
| Hardware and software prefetching (`hardware_prefetch`) | catalog only | n/a | linear or fixed-stride walks need no help; add software prefetch for known indirect accesses, then measure |
| NUMA first-touch placement (`numa_placement`) | catalog only | n/a | large arrays on multi-socket machines: initialise the data with the threads that will use it |
| Tomasulo out-of-order execution (`tomasulo`) | catalog only | n/a | understand dependency chains, latency against throughput and port limits |
| SIMD kernels per instruction set (AVX2, AVX-512, NEON, SVE) | out | - | depends on the target processor; belongs to processor-specific work |
| GPU kernels and their memory model | out | - | not part of this catalog |
| DRAM timing, row buffers and refresh | out | - | not covered |

## 2. Data structures

| Item | Status | Time | Note |
|---|---|---|---|
| B-tree (`btree`) | implemented and tested | O(log n) search and insert | ordered data in pages (disk, SSD, cache lines); range scans together with point lookups |
| LSM tree (log-structured merge) (`lsm_tree`) | implemented and tested | write O(log n) amortised; read O(runs x log n) | high write rates with sequential disk writes |
| Segment tree with lazy propagation (`segment_tree`) | implemented and tested | O(log n) per query and update | range updates and range queries mixed, any associative operation |
| Fenwick tree (binary indexed tree) (`fenwick_tree`) | implemented and tested | O(log n) per update and prefix query | sums of ranges with point updates; order statistics over small integer keys |
| Skip list (`skip_list`) | implemented and tested | O(log n) expected | an ordered map that is simple to write, or the base of a concurrent ordered map |
| Bloom filter (`bloom_filter`) | implemented and tested | O(k) per operation | skip expensive lookups for absent keys (disk, network) |
| HyperLogLog (`hyperloglog`) | implemented and tested | O(1) per item, O(m) to estimate | approximate distinct counts of huge streams, mergeable between machines |
| B+ tree (`bplus_tree`) | catalog only | O(log n + results) for a range | database indexes dominated by range scans: values only in linked leaves |
| Red-black tree (`red_black_tree`) | catalog only | O(log n) | ordered map with worst-case bounds and few rotations |
| Adaptive radix tree (`radix_tree_art`) | catalog only | O(key length) | in-memory index over strings or integers; longest-prefix match |
| Sparse table (`sparse_table`) | catalog only | O(1) query, O(n log n) build | minimum or maximum over ranges of data that never changes |
| Cuckoo filter (`cuckoo_filter`) | catalog only | O(1) lookup, insert amortised O(1) | approximate membership with removal |
| Count-min sketch (`count_min_sketch`) | catalog only | O(rows) per operation | approximate frequencies in a stream; estimates never go below the truth |
| Persistent (immutable) trees by path copying (`persistent_structures`) | catalog only | O(log n) per update | cheap snapshots, undo, readers without locks |
| Fibonacci and pairing heaps | out | - | not covered; the basic catalog has the binary heap |
| Rope and piece table | out | - | not covered |
| Succinct structures (rank/select, wavelet tree) | out | - | not covered |
| R-tree | out | - | not covered |

## 3. Algorithms

| Item | Status | Time | Note |
|---|---|---|---|
| Canonical Huffman coding (`huffman`) | implemented and tested | O(n + s log s), s = symbols | simple entropy coding with a fast table decoder |
| LZ77 dictionary compression (`lz77`) | implemented and tested | O(n) typical; a long match is compared once | repeated byte sequences, very fast decompression; combine with entropy coding for ratio |
| rANS entropy coding (range asymmetric numeral systems) (`rans`) | implemented and tested | O(n) | compression close to the entropy at high decode speed |
| Convex hull (monotone chain) (`convex_hull`) | implemented and tested | O(n log n) | outline of a point set, first step of diameter or smallest rectangle |
| Closest pair of points (`closest_pair`) | implemented and tested | O(n log n) | the smallest distance in a point set, exact |
| Segment intersection and point in polygon (`segment_intersection`) | implemented and tested | O(1) per pair; O(n) per point | exact tests with integer coordinates |
| Delaunay triangulation (Bowyer-Watson) (`delaunay`) | implemented and tested | O(n^2) | meshes and interpolation over up to some thousands of points |
| Bresenham line (`bresenham_line`) | implemented and tested | O(length) | lines on a pixel or tile grid using integers only |
| Triangle rasterization with z-buffer (`triangle_raster`) | implemented and tested | O(pixels of the bounding box) | software rendering; learning what the GPU does |
| Bounding volume hierarchy for ray casting (`bvh`) | implemented and tested | build O(n log n); ray O(log n) typical | nearest hit of rays against many triangles; collision broad phase |
| Fast Fourier transform (radix 2) and convolution (`fft`) | implemented and tested | O(n log n) | spectra, long convolutions, large polynomial products |
| FIR filter (windowed sinc) (`fir_filter`) | implemented and tested | O(n x taps) | linear phase, guaranteed stability |
| Biquad IIR filter (`biquad`) | implemented and tested | O(n) | audio equalisers and crossovers, filters running per sample |
| Kalman filter (constant velocity) (`kalman_filter`) | implemented and tested | O(1) per step here; O(d^3) for d states | estimate position and speed from noisy measurements in real time |
| Suffix array and LCP (`suffix_array`) | catalog only | O(n log n) or O(n) | many substring searches in one fixed text |
| Burrows-Wheeler transform (`bwt`) | catalog only | O(n log n) | high ratio on text; base of the FM index |
| K-d tree (`kd_tree`) | catalog only | O(log n) typical in low dimension | nearest neighbours in 2 to about 10 dimensions |
| Sweep line segment intersections (Bentley-Ottmann) (`sweep_line`) | catalog only | O((n + k) log n) | all crossings among many segments |
| GJK convex distance and collision (`gjk`) | catalog only | few iterations in practice | distance and overlap between convex shapes in physics engines |
| Path tracing (`path_tracing`) | catalog only | O(samples x bounces x log triangles) | physically based images; the error falls with the square root of the samples |
| Signed distance fields and sphere tracing (`signed_distance_field`) | catalog only | O(steps) per ray | procedural shapes, soft blends, scalable glyphs |
| Discrete wavelet transform (`wavelet_transform`) | catalog only | O(n) | signals with transients: resolution in time and frequency |
| Goertzel single-frequency detector (`goertzel`) | catalog only | O(n) per frequency | detect a few known frequencies |
| Simplex method (`simplex`) | catalog only | exponential worst case, fast in practice | linear objective with linear constraints |
| Number theory, big integers and computer algebra | out | - | not part of this task |
| Cryptography | out | - | not part of this task |
| Sorting, searching, common graphs, dynamic programming | out | - | basic catalog (`catalog.txt`), outside this document |
| Image and video codecs | out | - | not covered |

## 4. Concurrency

| Item | Status | Time | Note |
|---|---|---|---|
| Single-producer single-consumer ring (`spsc_ring`) | implemented and tested | O(1), wait-free | exactly one producer and one consumer thread, e.g. the audio callback |
| Bounded MPMC queue (`mpmc_queue`) | implemented and tested | O(1) without contention | several producers and consumers with a fixed limit |
| Treiber stack with ABA tag (`treiber_stack`) | implemented and tested | O(1) without contention | free lists and object pools shared between threads |
| Chase-Lev work-stealing deque (`chase_lev_deque`) | implemented and tested | O(1) | thread pools with recursive tasks: the owner pushes and pops, idle threads steal |
| Seqlock (`seqlock`) | implemented and tested | O(size) per read, repeated if a write overlaps | small plain data, read very often and written rarely by one writer |
| MCS queue lock (`mcs_lock`) | implemented and tested | O(1) remote accesses per acquisition | very short critical sections under heavy contention on dedicated cores |
| Michael-Scott queue (`michael_scott_queue`) | catalog only | O(1) without contention | unbounded lock-free FIFO, with safe memory reclamation |
| Hazard pointers (`hazard_pointers`) | catalog only | O(threads x pointers) per scan, amortised | free nodes in lock-free structures with bounded memory |
| Epoch-based reclamation (`epoch_reclamation`) | catalog only | O(1) amortised | cheap reads in lock-free maps and lists |
| Read-copy-update (`rcu`) | catalog only | reads O(1), no atomic writes | read-mostly structures where readers may see the old version |
| Deadlock detection and lock ordering (`deadlock_detection`) | catalog only | O(threads + edges) | find cycles in the wait-for graph; prevent them with one global lock order |
| Lock-free hash map | out | - | not covered |
| Software and hardware transactional memory | out | - | not covered |
| Formal verification of the lock-free code | out | - | the tests run under a race detector, which is not a proof |

## 5. Operating systems and databases

| Item | Status | Time | Note |
|---|---|---|---|
| Buddy allocator (`buddy_allocator`) | implemented and tested | O(log(max/min)) | page-level allocation with fast merging of free blocks |
| CLOCK page replacement (`clock_replacement`) | implemented and tested | O(1) amortised; one full turn worst case | buffer pools and page caches: near LRU without reordering a list on each hit |
| Fair scheduler by virtual time (`fair_scheduler`) | implemented and tested | O(log n) per decision | share CPU, bandwidth or workers by weight |
| Hash join (`hash_join`) | implemented and tested | O(n + m + output) | equality joins without a useful index |
| MVCC with snapshot isolation (`mvcc`) | implemented and tested | read O(versions of the key); commit O(writes) | readers never block writers; long reads together with short writes |
| Write-ahead log recovery (ARIES style) (`wal_recovery`) | implemented and tested | O(log since the last checkpoint) | a store that must survive crashes and roll back open transactions |
| External merge sort (`external_merge_sort`) | implemented and tested | O(n log n) comparisons; 2 passes when runs fit in one merge | files larger than memory |
| Join order by dynamic programming (Selinger) (`join_order`) | implemented and tested | O(3^n) | choose a join plan for up to about 12 tables |
| Slab allocator (`slab_allocator`) | catalog only | O(1) | many objects of the same size |
| TLSF real-time allocator (`tlsf_allocator`) | catalog only | O(1) worst case | malloc with a bounded time in real-time code |
| Multilevel feedback queue scheduler (`multilevel_feedback_queue`) | catalog only | O(1) per decision | favour interactive tasks without knowing their length |
| Earliest deadline first (`edf_scheduler`) | catalog only | O(log n) | periodic real-time tasks up to 100% of one processor |
| Strict two-phase locking (`two_phase_locking`) | catalog only | O(1) per lock | serialisable transactions when conflicts are common |
| Serializable snapshot isolation (`serializable_snapshot`) | catalog only | O(reads + writes) tracking | full serialisability on top of MVCC with few blocked readers |
| Vectorised query execution (`vectorized_execution`) | catalog only | O(rows) | analytical scans over columns in batches of about a thousand values |
| File system layout and journaling | out | - | only the log recovery part, through `wal_recovery` |
| Device drivers and interrupt handling | out | - | not covered |
| Network stack and congestion control | out | - | not covered |
| Full SQL engine | out | - | only the separate pieces listed above |

## 6. Compilers

| Item | Status | Time | Note |
|---|---|---|---|
| Pratt parser (precedence climbing) (`pratt_parser`) | implemented and tested | O(n) | expressions with many operators and precedence levels inside a hand-written parser |
| Thompson NFA regular expression (`thompson_nfa`) | implemented and tested | O(text x pattern) | patterns from untrusted users: no exponential backtracking |
| Live variable analysis (`liveness`) | implemented and tested | O(blocks x passes); few passes in practice | before register allocation, or to find dead stores |
| Dominators and dominance frontier (`dominators`) | implemented and tested | O(n^2) worst, near linear in practice | phi placement, loop detection, code motion |
| SSA construction (`ssa`) | implemented and tested | near linear in practice | optimising compilers: each value has one definition |
| Linear scan register allocation (`linear_scan`) | implemented and tested | O(n log n + n x registers) | JIT compilers: fast allocation with acceptable code |
| Graph coloring register allocation (Chaitin-Briggs) (`graph_coloring`) | implemented and tested | O(n^2) to O(n^3) here | ahead-of-time compilers; any assignment of scarce resources with conflicts |
| Local value numbering (`value_numbering`) | implemented and tested | O(n) expected | remove repeated computations and fold constants inside a basic block |
| List instruction scheduling (`list_scheduling`) | implemented and tested | O(n^2) here | order instructions or tasks with latencies on limited units |
| LR and LALR parsing (`lr_parser`) | catalog only | O(n) | grammars maintained as data by a generator |
| Sparse conditional constant propagation (`sccp`) | catalog only | O(SSA edges + flow edges) | fold constants and remove dead branches together |
| Instruction selection by tree tiling (`instruction_selection`) | catalog only | O(nodes x patterns) | choose machine instructions covering an expression tree at least cost |
| Hindley-Milner type inference (`hindley_milner`) | catalog only | near linear in practice | full inference in functional languages |
| Tracing garbage collection (`garbage_collection`) | catalog only | mark O(live), sweep O(heap); copying O(live) | language runtimes with cycles and shared objects |
| Loop transformations and automatic vectorisation | out | - | not covered |
| Alias analysis and interprocedural optimisation | out | - | not covered |
| Object files, linking and debug information | out | - | not covered |

## 7. Distributed systems

| Item | Status | Time | Note |
|---|---|---|---|
| Raft consensus (`raft`) | implemented and tested | one round trip to a majority per entry | a replicated state machine across 3, 5 or 7 nodes that may crash |
| Single-decree Paxos (`paxos`) | implemented and tested | two round trips to a majority without contention | agree on one value; learn why majorities make consensus safe |
| Consistent hashing with virtual nodes (`consistent_hashing`) | implemented and tested | lookup O(log(n x v)) or O(log) plus replicas | spread keys over servers that come and go, moving about 1/n of them |
| Vector clocks (`vector_clock`) | implemented and tested | O(processes) per comparison | detect concurrent updates between replicas |
| OR-Set CRDT (`or_set`) | implemented and tested | O(items x replicas) per merge | sets edited offline on several devices and merged without a coordinator |
| Practical Byzantine fault tolerance (`pbft`) | catalog only | O(n^2) messages per decision | agreement when up to f of 3f+1 nodes lie |
| Two-phase commit (`two_phase_commit`) | catalog only | two round trips | one atomic transaction over several databases |
| Gossip dissemination and failure detection (`gossip`) | catalog only | O(log n) rounds | spread membership and state in large clusters |
| Merkle tree anti-entropy (`merkle_sync`) | catalog only | O(differences x log n) | find which key ranges differ between replicas with little traffic |
| Saga with compensating actions (`saga`) | catalog only | O(steps) | business processes across services without a global lock |
| Raft persistence to disk, snapshots and membership changes | out | - | the reference `raft` covers election and log replication only |
| Multi-Paxos and leaderless variants | out | - | only single-decree Paxos is implemented |
| Blockchain protocols | out | - | not part of this task |
| Distributed snapshots (Chandy-Lamport) | out | - | not covered |

## 8. Machine learning

| Item | Status | Time | Note |
|---|---|---|---|
| Backpropagation (`backprop`) | implemented and tested | O(weights) per example | train differentiable models; check your own gradients against finite differences |
| Causal multi-head attention with KV cache (`attention`) | implemented and tested | O(n^2 d); O(n d) per new token with the cache | sequence models; incremental generation |
| Block int8 quantization (`quantize_int8`) | implemented and tested | O(n) | shrink weights and compute with integers at small error |
| AdamW optimiser with gradient clipping (`adam_optimizer`) | implemented and tested | O(weights) per step | default choice to train neural networks |
| Byte pair encoding tokenizer (`bpe_tokenizer`) | implemented and tested | train O(n x merges) here; encode O(n x merges applied) | split text into subwords learned from a corpus |
| LoRA low-rank adaptation (`lora`) | catalog only | O(r (d_in + d_out)) extra per layer | adapt a large model with little memory |
| Convolutional layer (`convolution_layer`) | catalog only | O(h w k^2 c_in c_out) | images and signals with local patterns |
| Gradient boosted trees (`gradient_boosting`) | catalog only | O(trees x n x features) | tabular data, small to medium sets |
| K-means clustering (`kmeans`) | catalog only | O(n k d) per iteration | compact round clusters, codebooks |
| HNSW nearest-neighbour graph (`hnsw`) | catalog only | about O(log n) per query in practice | approximate search over many embedding vectors |
| Beam search and sampling (`beam_search`) | catalog only | O(steps x beams x vocabulary) | most likely sequence in translation or speech |
| General automatic differentiation graph | out | - | `backprop` is written by hand for one network shape |
| Diffusion models | out | - | not covered |
| Reinforcement learning | out | - | not covered |
| State-space models and mixture of experts | out | - | not covered |
| Data-parallel and distributed training | out | - | not covered |
