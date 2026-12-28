# Mathematics in katana: depth by level

How far `AdvancedMath` (`src/math/`, [`docs/math.md`](../math.md)) goes in each area, at three levels:

- **base**: what a textbook course covers and every system has;
- **upper**: graduate-level algorithms, what a serious computer algebra system has;
- **research**: the best known algorithms, or frontier topics.

Status:

- **tested**: implemented and covered by at least one known-answer case in `katana mathtest` (the case was checked
  against a value from a source that does not depend on this code: a closed form, a hand computation, a brute-force count
  or an independent program). Implemented without a test does not count as tested.
- **catalog**: listed here as the next step; not implemented.
- **out**: not planned in this module (belongs in another module, or not worth it here).

The numeric layer (floating-point linear algebra, FFT, numeric ODE/PDE, statistics, local optimization) is in
`src/compute/`, on another branch, and is not counted here.

## Number theory

| Level | Item | Status | Notes |
|---|---|---|---|
| base | gcd, lcm, Bezout, modular inverse, modular power | tested | `gcd`, `invmod`, `powmod` |
| base | CRT (non-coprime moduli too) | tested | `crt` |
| base | Euler phi, Carmichael lambda, Mobius, divisors | tested | `totient`, `divisors` |
| base | sieve, next/previous prime, n-th prime | tested | `primes`, `next_prime`, `prev_prime`, `nth_prime` |
| base | Jacobi/Legendre symbol, continued fractions | tested | `jacobi`, `continued_fraction` (periodic for sqrt(d)) |
| upper | deterministic primality below 2^64, BPSW above | tested | `isprime` |
| upper | primality proofs: Lucas-Lehmer, Pocklington | tested | `isprime` on 2^p-1 and n-1 smooth |
| upper | Pollard rho, p-1, ECM (two stages) | tested | `factor` (2^67-1, F6 and F7 split); partial result on timeout checked in `tools/tooltest/advancedmath.sh` |
| upper | modular square roots (Tonelli-Shanks, Hensel, CRT) | tested | `sqrtmod` |
| upper | discrete log (Pohlig-Hellman + baby-step giant-step) | tested | `dlog` |
| upper | multiplicative order, primitive roots, (Z/n)^* structure | tested | `order`, `primitive_root`, `unit_group` |
| upper | Pell equation | tested | `pell` (d = 2, 61) |
| upper | exact prime counting to 10^12 (Lucy) | tested | `prime_pi` |
| research | ECPP / APR-CL primality certificates for large n | catalog | today: BPSW (no known counterexample, not a proof) |
| research | quadratic sieve (MPQS, up to ~37 digits) | tested in `katana advcrypto test qsieve` | `src/advcrypto/adv_qsieve.c`, not yet an AdvancedMath op; published factorizations of 2^64+1, 2^101-1, 2^103-1 |
| research | number field sieve | catalog | factoring stops at what ECM reaches |
| research | index calculus for discrete log in GF(p) | catalog | today: generic, fine for smooth p-1 |
| research | Meissel-Lehmer / Deleglise-Rivat prime counting | catalog | |
| out | analytic number theory (zeta zeros, L-functions) | out | numeric, belongs in `src/compute/` |

## Abstract algebra

| Level | Item | Status | Notes |
|---|---|---|---|
| base | permutations: product, inverse, order, sign, cycles | tested | `perm` |
| base | finite fields GF(p^k): arithmetic, inverse, power | tested | `gf` |
| upper | permutation groups: Schreier-Sims order, orbits, membership | tested | `perm_group` (Rubik cube group 43252003274489856000) |
| upper | GF(p^k): irreducible search, element order, minimal polynomial, trace, norm, primitivity | tested | `gf` |
| upper | finitely generated abelian groups (Smith normal form) | tested | `snf` |
| research | composition series, Sylow subgroups, character tables | catalog | |
| research | finitely presented groups (Todd-Coxeter, Knuth-Bendix) | catalog | |
| research | number fields: class groups, unit groups, ideals | catalog | |
| out | general ring theory, representation theory beyond characters | out | |

## Polynomials

| Level | Item | Status | Notes |
|---|---|---|---|
| base | division, gcd, roots (numeric), discriminant, resultant | tested | `poly_div`, `poly_gcd`, `roots`, `discriminant`, `resultant` |
| base | partial fractions over Q | tested | `partial_fractions` |
| upper | square-free factorization (Yun) | tested | inside `factor_poly` |
| upper | factoring over GF(p) (Cantor-Zassenhaus) | tested | `factor_poly` with `p` |
| upper | factoring over Z/Q (Hensel lifting, Zassenhaus) | tested | `factor_poly` (Swinnerton-Dyer type cases) |
| upper | Groebner bases (Buchberger; lex, grlex, grevlex), membership | tested | `groebner` |
| upper | zero-dimensional polynomial systems (real solutions) | tested | `solve_system` (numeric roots of the lex basis) |
| research | van Hoeij factoring (LLL knapsack) | catalog | today recombination is exponential in the worst case |
| research | F4/F5 Groebner, FGLM | catalog | |
| research | multivariate gcd and factorization | catalog | |
| research | real root isolation with certificates, cylindrical decomposition | catalog | |

## Symbolic calculus

| Level | Item | Status | Notes |
|---|---|---|---|
| base | simplification, expansion, exact evaluation | tested | `simplify`, `expand`, `evaluate` |
| base | derivatives of any order | tested | `diff` |
| base | table integrals, substitution, parts, rational functions | tested | `integrate` (24 cases, each checked by differentiating) |
| base | definite integrals, improper to infinity | tested | `integrate` with `from`/`to` (exact and double-exponential quadrature) |
| base | Taylor/Laurent series, limits from series | tested | `series`, `limit` |
| base | linear ODEs with constant coefficients, initial conditions | tested | `ode` |
| upper | first-order linear, separable, Cauchy-Euler ODEs | tested | `ode` |
| upper | series with log terms; limits at infinity | tested | `series`, `limit` |
| research | Risch algorithm (decide elementary integrability) | catalog | today: heuristics; a failure says so |
| research | RootSum for irreducible denominators of degree >= 3 | catalog | |
| research | Puiseux series, Gruntz limits | catalog | |
| research | ODEs with variable coefficients (Kovacic), PDEs symbolic | catalog | |
| out | special functions (Bessel, hypergeometric) as symbols | out | |

## Elliptic curves

| Level | Item | Status | Notes |
|---|---|---|---|
| base | group law over GF(p) and Q, scalar multiplication | tested | `ec_add`, `ec_mul`, `ec_add_q` (secp256k1 2G) |
| base | discriminant, j-invariant, singularity check | tested | `ec_info` (j = 1728); singular curve rejected in `tools/tooltest/advancedmath.sh` |
| upper | point counting: Legendre table, Shanks-Mestre to ~2^80 | tested | `ec_order` (brute force p = 1000003; p = 10^9+7, 10^15+37, 2^61-1) |
| upper | ECDLP (generic Pohlig-Hellman) | tested | `ec_dlog` |
| upper | torsion over Q (Nagell-Lutz, Mazur) | tested | `ec_torsion` |
| research | Schoof point counting (p < 2^62) | tested in `katana advcrypto test schoof` | `src/advcrypto/adv_schoof.c`, not yet an AdvancedMath op; against direct counts |
| research | SEA point counting for cryptographic sizes | catalog | |
| research | rank, 2-descent, Mordell-Weil generators | catalog | |
| research | pairings (Weil, Tate), isogenies | catalog | |

## Lattices

| Level | Item | Status | Notes |
|---|---|---|---|
| base | Hermite normal form | tested | `hnf` |
| upper | LLL (exact rationals) | tested | `lll` |
| upper | shortest/closest vector (Fincke-Pohst enumeration, dimension <= 60) | tested | `svp`, `cvp` |
| upper | Smith normal form | tested | `snf` |
| upper | integer relations and minimal polynomials (double precision) | tested | `integer_relation`, `minpoly` |
| research | BKZ, sieving, multi-precision PSLQ, Schnorr-Euchner pruning | catalog | |

## Logic

| Level | Item | Status | Notes |
|---|---|---|---|
| base | truth tables, tautology, equivalence | tested | `truth_table`, `tautology`, `equivalent` |
| base | minimal sum of products (Quine-McCluskey) | tested | `simplify_bool` |
| upper | CDCL SAT solver (watched literals, learning, VSIDS, restarts), DIMACS, Tseitin | tested | `sat` (pigeonhole 7 unsatisfiable) |
| research | SMT (linear arithmetic, bit vectors), #SAT, MaxSAT | catalog | |
| research | first-order theorem proving | out | |

## Information theory and codes

| Level | Item | Status | Notes |
|---|---|---|---|
| base | Shannon entropy, KL divergence, Huffman | tested | `entropy`, `huffman` |
| base | Hamming codes | tested | `hamming` |
| upper | channel capacity: BSC, BEC, AWGN closed forms; Blahut-Arimoto | tested | `capacity` |
| upper | Reed-Solomon (Berlekamp-Massey, Chien, Forney) | tested | `reed_solomon` |
| upper | binary BCH from cyclotomic cosets | tested | `bch` |
| upper | LDPC sum-product decoding | tested | `ldpc` |
| research | list decoding (Guruswami-Sudan), polar and turbo codes | catalog | |
| research | rate-distortion, network coding | catalog | |

## Optimization

| Level | Item | Status | Notes |
|---|---|---|---|
| base | linear programming (exact two-phase simplex) | tested | `lp` (infeasible and unbounded cases too) |
| upper | integer and mixed programming (branch and bound) | tested | `ilp` |
| upper | convex quadratic programming (active set) | tested | `qp` (numeric) |
| research | interior point, semidefinite and conic programming | catalog | |
| research | cutting planes, branch and cut | catalog | |

## Tensors and differential geometry

| Level | Item | Status | Notes |
|---|---|---|---|
| base | Einstein summation | tested | `einsum` (numeric) |
| upper | Christoffel symbols, Riemann, Ricci, scalar and Gaussian curvature | tested | `curvature` (sphere, polar plane, Schwarzschild-type cases) |
| upper | geodesic equations | tested | `curvature` with `geodesics` |
| research | differential forms, exterior derivative, Hodge star | catalog | |
| research | full simplification of multivariate rational components | catalog | today components can print unreduced |

## Totals

At the time of writing: 72 operations, every one with at least one known-answer case; 233 cases in `katana mathtest`,
plus 12 checks of the tool path in `tools/tooltest/advancedmath.sh`.
Nothing here was benchmarked; the times seen while testing are not measurements.
