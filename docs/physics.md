# Physics tool

`Physics` solves a physics problem numerically, so the model does not work it out by hand. It is one tool: `problem`
names the calculation, `input` is a JSON object with the data. `{"problem": "list"}` lists the problems; a problem
without `input` returns the data it takes. Everything is C, in `src/compute/phys_*.c`, with no external library, and it
runs on the CPU in one thread.

```
katana physics                                   # the list
katana physics hhl                               # what it takes
katana physics spin_model '{"model":"ising","sites":40,"method":"dmrg"}'
katana physics selftest [filter]                 # every calculation against a known result
katana tool Physics '{"problem":"lorentz","input":{"beta":0.6}}'
```

`KATANA_MODULES=-physics` removes the tool from the prompt and from `ToolSearch`. Other arguments: `seconds` (time limit,
default 60) and `seed` (random draws, default 1; the same seed gives the same result). A number may be written as text
with an expression, `"pi/2"`; a complex number is `[re, im]` or `"0.1-0.2i"`. One call uses at most 768 MB plus the
tensors of the tensor-network simulations.

Conventions: qubit 0 is the first character of a Pauli string or bit string; quantum problems use hbar = 1 unless the
result says otherwise; classical problems use SI; spin 1/2 `heisenberg`, `xxz` and `xx` models use S = sigma/2, the
`ising` and `custom` models use Pauli matrices.

## Problems, method and limits

| Problem | Method | Limits |
|---|---|---|
| `vqe` | state vector, exact adjoint gradient, BFGS with restarts; exact ground energy by Lanczos next to it | 14 qubits; ansatz `ryrz`, `ry`, `hva` |
| `qaoa` | same optimizer; maximum cut or QUBO; optimum by enumeration | 18 qubits, 20 layers |
| `amplitude_amplification` | closed form; fixed-point phases of Yoder, Low and Chuang | - |
| `amplitude_estimation` | exact outcome distribution of phase estimation | 20 phase bits |
| `hhl` | the circuit evaluated in the eigenbasis of the matrix; same amplitudes as the gates with ideal exp(iAt), not a gate count | 32 x 32, 14 clock qubits |
| `quantum_walk` | coined walk on the line; continuous-time walk and spatial search by diagonalization | 256 nodes |
| `stabilizer_circuit` | Aaronson-Gottesman tableau, measurement, reset, entropy | 2000 qubits, Clifford gates |
| `stabilizer_code` | logical operators by symplectic Gram-Schmidt, distance by enumeration, minimum-weight lookup decoder | 64 qubits; decoder up to 20 generators |
| `surface_code` | rotated code, minimum-weight perfect matching (Edmonds' blossom, exact), optional readout errors | distance 25 |
| `mps_circuit` | matrix product state, truncated SVD, swaps for distant qubits | 500 qubits, bond dimension 512 |
| `lindblad` | adaptive Runge-Kutta on the density matrix; steady state from the null space of the Liouvillian | 48 levels; steady state 20 |
| `clebsch_gordan`, `wigner` | Racah sums in 128-bit integers with prime-factor prefactors: exact fractions and roots; 9j in floating point | j up to 60; past the integer range the result is floating point, or an error when precision is lost |
| `angular_momentum`, `hydrogen` | spin matrices, Wigner d matrix, spherical harmonics; Dirac fine structure | no Lamb shift, no hyperfine structure |
| `perturbation` | Rayleigh-Schrodinger to 3rd order, degenerate groups to 2nd, exact result beside it | 100 levels |
| `transition`, `tunneling` | first order against Rabi; stable layer recursion | - |
| `schrodinger` | finite differences, Sturm bisection, Richardson extrapolation | 1D or radial, bound states |
| `spin_model` | Lanczos; two-site DMRG for an open chain; free-fermion solution of the Ising chain beside it | exact 18 spins, DMRG 400 |
| `quench` | Chebyshev expansion of exp(-iHt) | 18 spins |
| `hubbard` | Lanczos in a fixed (up, down) sector | 14 sites, 1.2 million states |
| `ising_classical` | Onsager, 1D transfer matrix, Wolff clusters (Metropolis with a field) | 1024 x 1024 |
| `ode` | Dormand-Prince 5(4) over equations written as text | 40 variables; not for stiff systems |
| `pendulum`, `oscillator`, `projectile`, `orbit`, `nbody`, `rigid_body`, `collision` | closed forms, adaptive or 4th-order symplectic integration | 1000 bodies |
| `em_field`, `charged_particle`, `thin_film`, `circuit_rlc`, `electrostatics_2d` | Coulomb and Biot-Savart, Boris pusher, layer recursion, over-relaxation | grid 1025 x 1025 |
| `gas`, `heat_engine`, `heat_equation`, `blackbody`, `statistics` | closed forms, Crank-Nicolson, quadrature | 1D conduction |
| `lorentz`, `particle_kinematics`, `relativistic_rocket`, `schwarzschild` | closed forms; light bending by integrating the geodesic | no rotation (Kerr) |
| `constants` | CODATA 2022 | - |

## Files

`phys_core.c` holds the per-call memory (freed on every path, errors included), the JSON input, the expression parser,
eigenproblems, SVD, Lanczos, the integrator and the minimizer. `phys_run.c` holds the table of problems: a new one is a
function `static void ph_do_x(Ph *p)` plus one line there, and a check in `phys_test.c`. The program is compiled with
`-ffast-math`, so a finite test reads the bits (`ph_finite`) instead of comparing with NaN.

## Checks

`katana physics selftest` compares every family with an analytic result or an independent method: random Clifford and
general circuits against the state vector, the matching decoder against exhaustive search, DMRG against free fermions and
exact diagonalization, code distances, the 3/4 and 5/6 ratios of QAOA on a ring, optical Bloch and cavity steady states,
Onsager's energy, Mercury's perihelion, among others. `tools/tooltest/physics.sh` checks the tool interface (arguments,
errors, limits, the switch).

## Not covered

Circuit-level noise and correlated X/Z decoding for the surface code, quantum trajectories (a union-find decoder for the
toric code with perfect measurements exists as study code in `src/advcrypto/adv_ufdecoder.c`, tested by
`katana advcrypto test uf-decoder`, not yet wired to the Physics tool), two-dimensional tensor networks and time evolution of tensor networks, molecular integrals (a molecule
enters `vqe` as a given Pauli sum), scattering states beyond layered barriers, full-wave electromagnetism (FDTD), fluid
dynamics, stiff equations, and rotating black holes. General circuits, protocols such as BB84 and post-quantum
cryptography are not part of this tool.
