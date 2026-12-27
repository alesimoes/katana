# Quantum: simulator, physics, key distribution and post-quantum cryptography (`src/compute/`)

Three tools of the agent, compiled into the binary, with no third-party library:

| Tool | What it does | Files |
|---|---|---|
| `Quantum` | quantum circuit simulator, the textbook algorithms, error-correcting codes, simulated quantum key distribution | `qsim.c`, `qalgo.c`, `qkd.c` |
| `QuantumPhysics` | operator algebra over complex matrices, Hermitian eigenproblems, time evolution, the Schrodinger equation in one dimension, closed-form standard systems, physical constants | `qmath.c`, `qphys.c` |
| `PostQuantum` | ML-KEM (FIPS 203), ML-DSA (FIPS 204), SLH-DSA (FIPS 205) | `pq_hash.c`, `pq_mlkem.c`, `pq_mldsa.c`, `pq_slhdsa.c` |

`quantum_tool.c` holds the three tool entries and `qselftest.c` their self-tests. They are called by name by the model and from
the command line (`katana tool Quantum '{"op":"selftest"}'`). They are on by default; `KATANA_QUANTUM=0` turns the three off.

## What is real and what is simulated

- **The quantum part is a simulation on a classical computer.** A state of n qubits is stored as 2^n complex amplitudes (state
  vector, up to 22 qubits, 64 MB) or 4^n (density matrix, up to 11 qubits). The results are what an ideal quantum computer would
  give, but the cost here grows exponentially with the number of qubits, so nothing is sped up. Every result of `Quantum` starts
  with a line that says so.
- **Quantum key distribution is simulated too.** Real QKD needs quantum hardware (single photons or entangled pairs, detectors) and
  an authenticated classical channel. Here every photon is a simulated one- or two-qubit state and the random numbers come from a
  seeded pseudo-random generator, so the key printed at the end is **not secret**. It is there to study the protocols: sifting, the
  error rate an eavesdropper causes, error correction, privacy amplification.
- **Post-quantum cryptography is real.** ML-KEM, ML-DSA and SLH-DSA are ordinary algorithms that run on ordinary computers and are
  designed to resist attacks by quantum computers. The code here reproduces the official NIST test vectors (see "Checks"), but it
  **has not been audited**, is **not constant-time** (the lattice arithmetic uses `%`, table look-ups depend on data) and does not
  wipe secrets from memory. Use it to learn, to interoperate in tests and to prototype; do not protect valuable secrets with it.
- **`QuantumPhysics` is ordinary numerical computing** (linear algebra, finite differences); the word quantum is about the subject.

## Levels: what is implemented, what is only listed, what is out

Status: **done** = implemented and covered by a test with a known analytic or official answer; **catalogue** = named here so
the gap is visible, not implemented; **out** = will not be in this module. Variational algorithms (VQE, QAOA), the surface code and
many-body methods belong to another module and are not listed below.

### Level 1: mathematics

| Item | Status | Where / how it is checked |
|---|---|---|
| Complex numbers, complex matrices (product, adjoint, trace, Kronecker product, determinant, inverse) | done | `qmath.c`; `A inv(A) = I`, `det(kron(X,Z)) = 1` |
| Expression language over matrices (`comm(X,Y) - 2*i*Z`), named operators, literals | done | `q_eval`; Pauli and Clifford identities to 1e-14 |
| Commutators, anticommutators, projectors, expectation values | done | `[X,Y] = 2iZ`, `{X,Y} = 0`, `<+|X|+> = 1` |
| Hermitian eigenvalues and eigenvectors (complex cyclic Jacobi) | done | known 2x2 spectrum; random 8x8 rebuilt from `V L V^dag` to 1e-12 |
| Matrix exponential (scaling and squaring) and `exp(-iHt)` by spectral decomposition | done | `exp(i pi X) = -I`; unitarity to 1e-12 |
| Ladder operators of the truncated oscillator, angular momentum matrices for any j | done | `[Jx,Jy] = iJz`, `J^2 = j(j+1)`, `[a,a^dag] = 1` below the cut |
| Partial trace, von Neumann entropy, purity, Wootters concurrence | done | Bell state: entropy 1 bit, concurrence 1; product state: 0 |
| Non-Hermitian eigenproblems, singular value decomposition, Schmidt decomposition as its own operation | catalogue | |
| Symbolic algebra (operators kept as symbols), Lie algebra tools, Clebsch-Gordan coefficients | catalogue | |
| Tensor networks (matrix product states) | catalogue | |

### Level 2: physics

| Item | Status | Where / how it is checked |
|---|---|---|
| Physical constants (CODATA 2022, 32 entries) | done | seven consistency relations between them hold to 2e-9 (the table itself was typed from memory, see "Not checked") |
| Time evolution of a state under a Hamiltonian matrix, observables in time | done | Rabi oscillation `sin^2(Omega t/2)` to 1e-12 |
| Time-independent Schrodinger equation in 1D, any potential written as an expression (finite differences, Sturm bisection, inverse iteration) | done | harmonic oscillator `n + 1/2` and infinite well `n^2 pi^2/2` to 1e-4 |
| Time-dependent Schrodinger equation in 1D (Crank-Nicolson), wave packets, transmission through a barrier | done | norm conserved to 1e-9; free packet centre and width against the closed form |
| Closed-form systems: hydrogen-like atom, harmonic oscillator, infinite well, rectangular barrier, de Broglie, photon, Rabi, Compton, black body, uncertainty, Larmor | done | Balmer-alpha wavelength from `R_inf`; barrier `1/(1 + sinh^2)` |
| Open systems as channels (bit flip, phase flip, depolarizing, amplitude damping, phase damping) | done | in the simulator, see level 3 |
| Lindblad master equation in continuous time | catalogue | |
| Schrodinger equation in 2D and 3D, radial equation, scattering phase shifts, WKB | catalogue | |
| Perturbation theory, variational method for a trial wave function, Hartree-Fock | catalogue | |
| Relativistic equations (Klein-Gordon, Dirac), field theory, path integrals | catalogue | |

### Level 3: gates and circuits

| Item | Status | Where / how it is checked |
|---|---|---|
| State-vector simulator up to 22 qubits | done | Bell, GHZ, Toffoli, rotation probabilities |
| Density-matrix simulator up to 11 qubits (exact mixed states) | done | equals `|psi><psi|` of the state vector on a 9-gate circuit to 1e-12 |
| Gate set: Paulis, H, S, T and inverses, sqrt(X), rotations, U(theta,phi,lambda), controlled versions, Toffoli, multi-controlled X/Z/phase, swap, iswap, Fredkin, XX/YY/ZZ rotations | done | identities such as `H.CZ.H = CNOT` |
| Circuit language in text, with parameters as expressions (`rz(pi/4) 1`) | done | `tools/tooltest/quantum.sh` |
| Measurement (collapse in the state vector, non-selective in the density matrix), reset, classically conditioned gates | done | 4000 shots against `P = 1/4`; half a Bell pair measured leaves purity 1/2 |
| Sampling with a seed, counts, Pauli-string expectation values | done | Bell `<ZZ> = <XX> = 1`, `<YY> = -1` |
| Noise: Kraus channels, exact in the density matrix and as quantum trajectories in the state vector; noise after every gate | done | `P(1) = p/2`, `1 - gamma`, coherence `sqrt(1 - lambda)/2` |
| Entanglement of any subset of qubits (entropy, purity, concurrence) | done | level 1 |
| Stabilizer (Clifford) simulator for thousands of qubits | catalogue | |
| OpenQASM import and export, transpilation to a hardware gate set, circuit optimization | catalogue | |
| Pulse-level control, hardware noise models (T1/T2 per gate time, crosstalk, readout error) | catalogue | |
| Running on real quantum hardware | out | a cloud service is a third-party program: it would be an optional plugin, not part of the binary |

### Level 4: algorithms

| Item | Status | Where / how it is checked |
|---|---|---|
| Deutsch-Jozsa | done | `P(all zeros)` 1 for constant, 0 for balanced |
| Bernstein-Vazirani | done | secret recovered with probability 1 |
| Simon | done | period recovered from sampled equations over GF(2) |
| Grover search, any number of marked states, gate level | done | `sin^2((2k+1) theta)` to 1e-10; optimal iteration count |
| Quantum Fourier transform and its inverse, gate level | done | equals the discrete Fourier transform to 1e-12 |
| Quantum phase estimation for a unitary up to 16x16 | done | phase 5/16 exact with 5 qubits; T gate gives 1/8 |
| Shor factoring, N up to 127 (order finding with the inverse QFT, continued fractions) | done | 15 = 3 x 5, 21 = 3 x 7 |
| Teleportation, with optional noise on the shared pair | done | fidelity 1, and `1 - p/2` with depolarizing p |
| Superdense coding | done | 4 of 4 messages decoded |
| Bell test (CHSH) | done | inside E91: S = -2 sqrt(2) |
| Quantum counting, amplitude estimation, amplitude amplification with arbitrary oracles given as circuits | catalogue | |
| HHL (linear systems), quantum walks, hidden subgroup beyond Simon and Shor, discrete logarithm | catalogue | |
| Hamiltonian simulation by Trotter steps as its own operation | catalogue | |

In Shor the modular exponentiation enters as the permutation of basis states that it is (the state `sum |x>|a^x mod N>` is written
directly); the inverse QFT is applied gate by gate and the measurement is sampled. The continued-fraction step tests the denominator
and at most four multiples of it, it does not search for the period classically.

### Level 5: error correction

| Item | Status | Where / how it is checked |
|---|---|---|
| Stabilizer formalism: generators, syndrome extraction, look-up decoding | done | `qsim.c` (`QCode`) |
| 3-qubit bit-flip and phase-flip repetition codes | done | all single errors corrected; two errors not; failure `3p^2 - 2p^3` by sampling |
| [[5,1,3]] perfect code | done | 15 of 15 single-qubit Pauli errors corrected |
| [[7,1,3]] Steane code | done | 21 of 21 |
| [[9,1,3]] Shor code | done | 27 of 27 |
| Logical failure rate under independent errors (Monte Carlo) | done | repetition code against the closed form |
| Encoding circuits and ancilla-based syndrome measurement gate by gate (here the code states come from projectors and the syndrome from expectation values) | catalogue | |
| Concatenated codes, threshold estimates, fault-tolerant gadgets, magic-state distillation | catalogue | |
| Bosonic codes (cat, GKP), LDPC quantum codes | catalogue | |

### Level 6: quantum cryptography (simulated)

| Item | Status | Where / how it is checked |
|---|---|---|
| BB84 (prepare and measure, two bases) | done | error rate 0 without Eve, 1/4 with full intercept-resend, p/2 with depolarizing noise |
| Six-state protocol (three bases) | done | error rate 1/3 with full intercept-resend |
| B92 (two non-orthogonal states) | done | 0 without Eve; f/(2+f) with intercept fraction f, 1/3 at f = 1 |
| E91 (entangled pairs, CHSH test) | done | S = -2 sqrt(2); no Bell violation with Eve, key discarded |
| BBM92 (entangled version of BB84) | done | error rate 1/4 with full intercept-resend |
| Channel model: depolarizing noise, loss, intercept-resend eavesdropper on a fraction of the qubits | done | above |
| Sifting, parameter estimation on a revealed sample, abort threshold | done | abort with Eve |
| Error correction: block-parity passes with binary search (Cascade style, without back-tracking), 64-bit confirmation | done | keys equal after correction at 2-4 % error; parity leak reported next to the Shannon limit |
| Privacy amplification with a Toeplitz hash; key length from the asymptotic bound (`1 - h(Q)` for BB84-type, the six-state formula) minus the parity leak and a 1e-9 margin | done | hash is linear and matches its definition |
| Decoy-state BB84, SARG04, photon-number-splitting attack, detector efficiency and dark counts | catalogue | |
| Finite-key security analysis, LDPC reconciliation, full Cascade with back-tracking, authentication of the classical channel (Wegman-Carter) | catalogue | |
| Measurement-device-independent, twin-field, continuous-variable and device-independent QKD | catalogue | |
| Quantum random number generation, quantum money, quantum digital signatures, blind computation | catalogue | |
| Real key distribution | out | needs quantum hardware |

### Level 7: post-quantum cryptography (real, not audited)

| Item | Status | Where / how it is checked |
|---|---|---|
| SHA-3 and SHAKE (FIPS 202), SHA-2 family, HMAC, MGF1 (private copies with the `pq_` prefix) | done | published digests; exercised by every vector below |
| ML-KEM-512/768/1024 (FIPS 203): key generation, encapsulation, decapsulation with implicit rejection, input checks | done | NIST ACVP: 240 of 240 |
| ML-DSA-44/65/87 (FIPS 204): key generation, hedged and deterministic signing, verification, context, pre-hash (HashML-DSA, 12 hash functions), external mu | done | NIST ACVP: 615 of 615 |
| SLH-DSA, all 12 parameter sets (FIPS 205): key generation, hedged and deterministic signing, verification, context, pre-hash | done | NIST ACVP: see "Checks" for the counts |
| FN-DSA (Falcon, FIPS 206 draft), HQC, Classic McEliece, BIKE, FrodoKEM | catalogue | |
| Stateful hash signatures (LMS, XMSS, SP 800-208) | catalogue | |
| Hybrid key exchange (a classical curve plus ML-KEM), TLS and certificate encodings (ASN.1, PEM) | catalogue | depends on the classical cryptography module |
| Constant-time arithmetic, secret wiping, fault checks, an independent audit | catalogue | required before any production use |
| FIPS 140 validation | out | a certification process, not code |

## Using the tools

```
katana tool Quantum '{"op":"circuit","circuit":"h 0; cx 0 1; measure 0 1","shots":1000,"seed":7}'
katana tool Quantum '{"op":"circuit","circuit":"h 0; cx 0 1","mode":"density","noise":"depolarize","p":"0.05","entropy_of":"0,1"}'
katana tool Quantum '{"op":"grover","n":6,"marked":"101101"}'
katana tool Quantum '{"op":"shor","N":35}'
katana tool Quantum '{"op":"phase_estimation","unitary":"[[1,0],[0,exp(2*pi*i/3)]]","precision":8}'
katana tool Quantum '{"op":"error_correction","code":"steane7","error":"Y3"}'
katana tool Quantum '{"op":"qkd","protocol":"bb84","n":20000,"eve":0.2,"noise":0.01}'
katana tool QuantumPhysics '{"op":"eval","expr":"comm(jx(1),jy(1)) - i*jz(1)"}'
katana tool QuantumPhysics '{"op":"eigen","matrix":"kron(Z,Z) + 0.5*(kron(X,I) + kron(I,X))"}'
katana tool QuantumPhysics '{"op":"schrodinger","potential":"(x^2-4)^2/8","levels":6}'
katana tool QuantumPhysics '{"op":"wavepacket","potential":"3*step(x)*step(1-x)","xmin":-40,"xmax":40,"x0":-8,"t":6,"split":1}'
katana tool QuantumPhysics '{"op":"system","system":"hydrogen","params":"n1=2, n2=3"}'
katana tool PostQuantum '{"op":"keygen","algorithm":"ML-KEM-768","out":"/tmp/alice"}'
katana tool PostQuantum '{"op":"encaps","algorithm":"ML-KEM-768","public_key":"file:/tmp/alice.pub","out":"/tmp/alice"}'
katana tool PostQuantum '{"op":"decaps","algorithm":"ML-KEM-768","secret_key":"file:/tmp/alice.key","ciphertext":"file:/tmp/alice.ct"}'
katana tool PostQuantum '{"op":"sign","algorithm":"ML-DSA-65","secret_key":"file:/tmp/s.key","message":"hello","out":"/tmp/s"}'
```

Conventions of the simulator: qubit 0 is the least significant bit, so kets are printed `|q(n-1) ... q1 q0>` and `x 0` on two
qubits gives `|01>`. A Pauli string given as `observable` reads the same way (first letter = highest qubit). In `error_correction`
position i of the error string acts on qubit i. In density mode a measurement is not selected (the state is the average over the
outcomes) and `if cK gate` becomes a gate controlled by qubit K, which is the same thing as long as that qubit is not changed after
it was measured. `seed` makes any run repeatable.

`PostQuantum` takes keys, ciphertexts and signatures as hexadecimal text or as `file:PATH` (raw bytes). With `out` the results go
to files (`.pub`, `.key` with mode 600, `.ct`, `.sig`) instead of the answer; without it a secret key is printed, and the tool says
that it is then in the conversation and its log.

## Checks

- `sh tools/tooltest/quantum.sh ./katana`: the three self-tests and the interface (light, a few seconds, no model, no network).
  Self-tests: `Quantum` 59 checks, `QuantumPhysics` 36, `PostQuantum` 44; each line compares a computed value with a known one.
- `sh tools/tooltest/pqc_kat.sh [folder] [filter] [slow cases per set]`: downloads the official vectors (the
  `internalProjection.json` files of the public NIST `usnistgov/ACVP-Server` repository, about 86 MB, kept out of git), converts
  them with `pqc_vectors.py` and runs `pqc_kat.c`, a separate program that includes only the `pq_*.c` files.

Result of the official vectors (2026-12-27, files as downloaded that day):

| Vector file | Cases | Passed |
|---|---|---|
| ML-KEM keyGen (FIPS 203) | 75 | 75 |
| ML-KEM encapDecap: encapsulation, decapsulation, key checks | 165 | 165 |
| ML-DSA keyGen (FIPS 204) | 75 | 75 |
| ML-DSA sigGen: internal, external, pre-hash, external mu, hedged and deterministic | 360 | 360 |
| ML-DSA sigVer | 180 | 180 |
| SLH-DSA sigVer (FIPS 205), all 12 sets | 504 | 504 |
| SLH-DSA keyGen | 120 | 66 run (the 60 of the f sets and one of each s set), 66 passed; the other 54 not run yet |
| SLH-DSA sigGen | 624 | not finished when this was written |

The `PostQuantum` self-test also keeps regression digests (SHA3-256 of the outputs for a fixed seed) taken from the build that
passed these vectors, so a later change that breaks an algorithm is caught without the download.

## Not checked

- No independent audit, no side-channel analysis, no test on a big-endian machine or with a compiler other than gcc on x86-64.
- The table of physical constants was typed from memory of the CODATA 2022 values and not compared with the published table; the
  self-test only proves that the entries are consistent with one another to 2e-9.
- The secret-key length in the QKD simulation uses asymptotic formulas; for B92 the BB84 bound is used as an illustration.
- Nothing here was tried with the language model in the loop (no session where the model calls the tools).
