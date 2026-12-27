/* ---------- compute/phys_run.c: ferramenta Physics e katana physics selftest ----------
 * Uma ferramenta so, chamada pelo nome: problem escolhe a conta e input traz os dados. Sem input devolve a forma esperada; "list" e um
 * nome desconhecido devolvem a lista. KATANA_PHYSICS=0 tira a ferramenta do prompt e da busca. */
typedef struct { const char *name; void (*fn)(Ph *); const char *group, *input, *what; } PhOpT;
static const PhOpT g_ph_ops[] = {
    {"vqe", ph_do_vqe, "quantum algorithms", "{hamiltonian:{\"ZZ\":-1,\"XI\":0.5,..}, ansatz?:ryrz|ry|hva, layers?, restarts?, initial?:\"01\"} (up to 14 qubits)", "variational ground state, compared with the exact one"},
    {"qaoa", ph_do_qaoa, "quantum algorithms", "{edges:[[u,v,w?],..]} for maximum cut or {qubo:[[i,j,q],..]}; layers?, restarts? (up to 18 qubits)", "approximate optimization, compared with the exact optimum"},
    {"amplitude_amplification", ph_do_amplify, "quantum algorithms", "{success:p} or {items, marked}; iterations?, delta? (fixed-point search)", "Grover-type amplification: iterations, success, fixed-point phases"},
    {"amplitude_estimation", ph_do_ampest, "quantum algorithms", "{success:p} or {items, marked}; bits?", "outcome distribution and error of amplitude estimation / quantum counting"},
    {"hhl", ph_do_hhl, "quantum algorithms", "{matrix:[[..],..], b:[..], clock_qubits?, time?} (up to 32 x 32)", "quantum linear systems: success probability and fidelity"},
    {"quantum_walk", ph_do_walk, "quantum algorithms", "{kind:line, steps, coin?} | {kind:graph, graph:cycle|path|complete|star|hypercube or edges, nodes?, start?, time, laplacian?} | {kind:search, graph or edges, marked}", "discrete and continuous-time quantum walks, spatial search"},
    {"stabilizer_circuit", ph_do_stabcirc, "error correction and large circuits", "{circuit:[\"H 0\",\"CX 0 1\",\"M 0 1\"], shots?, observables?:[\"XX\"], region?:[0,1]} (Clifford gates, up to 2000 qubits)", "stabilizer simulation with measurement"},
    {"stabilizer_code", ph_do_stabcode, "error correction and large circuits", "{code:five_qubit|steane|shor|four_two_two|repetition3|toric|surface, size?, distance?} or {generators:[\"XZZXI\",..]}; error?:\"IXIII\", p?, noise?:depolarizing|bit_flip|phase_flip", "[[n,k,d]], logical operators, decoding, logical error rate"},
    {"surface_code", ph_do_surface, "error correction and large circuits", "{distances?:[3,5,7], p_values?:[0.05,..], measurement_error?, rounds?, shots?}", "logical error rate with a minimum-weight matching decoder"},
    {"mps_circuit", ph_do_mps, "error correction and large circuits", "{circuit:[\"H 0\",\"RZ(pi/4) 1\",\"CX 0 1\"], max_bond?, observables?:[\"Z0 Z40\"], amplitudes?:[\"00..\"], shots?} (up to 500 qubits)", "tensor-network simulation of circuits with limited entanglement"},
    {"lindblad", ph_do_lindblad, "open systems", "{system:qubit, omega?, detuning?, T1?, T2?, nth?} | {system:cavity, kappa, drive?, nth?, levels?} | {system:jaynes_cummings, g, kappa?, gamma?, levels?} | {H:matrix, jumps:[{op,rate}]}; initial? or psi0? or rho0?, observables?:{name:matrix}, time, samples?", "Lindblad master equation: evolution and steady state"},
    {"clebsch_gordan", ph_do_cg, "angular momentum", "{j1, j2} for the whole table, or {j1,m1,j2,m2,J}; half-integers as 1.5 or \"3/2\"", "exact Clebsch-Gordan coefficients"},
    {"wigner", ph_do_wigner, "angular momentum", "{kind:3j|6j|9j, j:[6 or 9 numbers]}", "Wigner 3j, 6j (exact) and 9j symbols"},
    {"angular_momentum", ph_do_angular, "angular momentum", "{kind:spin, j, state?} | {kind:rotation, j, beta} | {kind:ylm, l, m, theta, phi}", "spin matrices and averages, Wigner d matrix, spherical harmonics"},
    {"hydrogen", ph_do_atom, "angular momentum", "{n, Z?, B?}", "hydrogen-like levels with Dirac fine structure, Lande g"},
    {"perturbation", ph_do_perturb, "approximation methods", "{h0:[energies] or matrix, v:matrix, lambda?} or {preset:anharmonic, power?, lambda}", "perturbation theory to 3rd order, degenerate levels to 2nd, against the exact result"},
    {"transition", ph_do_transition, "approximation methods", "{coupling, detuning?, time, density?}", "time-dependent perturbation against Rabi, golden rule"},
    {"schrodinger", ph_do_schrod, "approximation methods", "{potential:\"x^2/2\", range?:[a,b], levels?, mass?, hbar?} or {potential:\"-1/r\", radial:true, l?, range:[0,60]}", "bound states of a 1D or radial potential"},
    {"tunneling", ph_do_tunnel, "approximation methods", "{layers:[[width_nm, V_eV],..], energy or energies, mass?, V_left?, V_right?}", "transmission through layered barriers"},
    {"spin_model", ph_do_spin, "many bodies", "{model:ising|heisenberg|xxz|xx|custom, J?, h?, delta?, lattice?:chain|square, sites?, width?, height?, periodic?, edges?, method?:auto|exact|dmrg, temperatures?}", "ground state, gap, correlations, entanglement (exact to 18 spins, DMRG to 400)"},
    {"quench", ph_do_quench, "many bodies", "{model, J?, h?, sites?, periodic?, state?:up|plus|neel|domain_wall|\"0101\", time, samples?} (up to 18 spins)", "exact time evolution of a spin model"},
    {"hubbard", ph_do_hubbard, "many bodies", "{t?, U?, lattice?, sites?, width?, height?, periodic?, up?, down?}", "exact ground state of the Hubbard model"},
    {"ising_classical", ph_do_iclass, "many bodies", "{T, J?, h?, dimension?:1|2, size?, sweeps?}", "Onsager solution, 1D transfer matrix, Monte Carlo"},
    {"ode", ph_do_ode, "mechanics", "{equations:{\"x\":\"v\",\"v\":\"-w^2*x\"}, initial:{..}, parameters?:{\"w\":2}, time:[0,10], samples?, monitor?:{\"E\":\"v^2/2+x^2/2\"}}", "any system of ordinary differential equations"},
    {"pendulum", ph_do_pendulum, "mechanics", "{length, angle (rad), g?}", "exact period at any amplitude"},
    {"oscillator", ph_do_osc, "mechanics", "{mass, k, damping?, force?, drive_frequency?, x0?, v0?, time?}", "damped and driven oscillator"},
    {"projectile", ph_do_projectile, "mechanics", "{speed, angle_deg, height?, drag_k? or drag_coefficient, area, mass; air_density?, scale_height?}", "range and flight with or without air drag"},
    {"orbit", ph_do_orbit, "mechanics", "{central_mass or mu, a, eccentricity, time?} | {.., position, velocity} | {.., r1, r2} (Hohmann)", "Kepler orbits and transfers"},
    {"nbody", ph_do_nbody, "mechanics", "{bodies:[{mass, position:[x,y,z], velocity:[..], name?},..], time, steps?, G?, softening?}", "gravitational N-body, symplectic"},
    {"rigid_body", ph_do_rigid, "mechanics", "{points:[[m,x,y,z],..]} | {shape:box|sphere|hollow_sphere|cylinder, mass, ..} | {inertia:3x3}; omega?, time?", "inertia tensor, principal axes, torque-free rotation"},
    {"collision", ph_do_collision, "mechanics", "{m1, m2, v1, v2, restitution?, normal?} (numbers or [x,y,z])", "collision of two bodies"},
    {"em_field", ph_do_field, "electromagnetism", "{points:[[x,y,z],..], charges?:[[q,x,y,z],..], wires?:[{current, path:[[x,y,z],..]}], loops?:[{current, radius, center?, axis?, turns?}]}", "electric and magnetic field of charges, wires and loops"},
    {"charged_particle", ph_do_particle, "electromagnetism", "{particle:electron|proton or charge, mass; position?, velocity, E?:[..], B?:[..] (numbers or expressions in x,y,z,t), time?, steps?}", "relativistic motion in E and B fields"},
    {"thin_film", ph_do_optics, "electromagnetism", "{n_in?, layers?:[[n, thickness_nm],..], n_out?, angle_deg?, wavelength_nm or wavelengths_nm}", "Fresnel reflection and multilayers"},
    {"circuit_rlc", ph_do_rlc, "electromagnetism", "{R, L, C, topology?:series|parallel, frequencies?, voltage?}", "resonance and impedance"},
    {"electrostatics_2d", ph_do_poisson, "electromagnetism", "{nx?, ny?, spacing, boundary?:{left,right,bottom,top}, electrodes?:[{box:[x0,y0,x1,y1], voltage}], charge_density?, points?}", "Laplace and Poisson equation on a grid"},
    {"gas", ph_do_gas, "thermodynamics", "{n?, two of P,V,T, a?, b?} or {process:isothermal|adiabatic|isobaric|isochoric|free_expansion, T, V, V2 or T2, gamma?}", "ideal and van der Waals gas, processes"},
    {"heat_engine", ph_do_cycle, "thermodynamics", "{type:carnot, T_hot, T_cold} | {type:otto, compression} | {type:diesel, compression, cutoff} | {type:brayton, pressure_ratio, T_min?, T_max?}", "efficiency of ideal cycles"},
    {"heat_equation", ph_do_heat, "thermodynamics", "{length, diffusivity, time, initial:\"sin(pi*x)\", left?, right?, source?}", "heat conduction in a bar"},
    {"blackbody", ph_do_blackbody, "thermodynamics", "{T, wavelength?, band?:[m,m], emissivity?, area?}", "thermal radiation"},
    {"statistics", ph_do_stat, "thermodynamics", "{kind:levels, energies, degeneracies?, unit?:kB|eV|J, T} | {kind:maxwell, mass_u, T} | {kind:debye|einstein, theta, T} | {kind:fermi_gas|bose_gas, density, mass?, T}", "statistical mechanics"},
    {"lorentz", ph_do_lorentz, "relativity", "{beta or gamma or speed, event?:[ct,x,y,z], velocity?:[..] (in c), mass?, distance?}", "boosts, time dilation, Doppler, energy"},
    {"particle_kinematics", ph_do_kinematics, "relativity", "{M, m1, m2} | {particles:[[E,px,py,pz],..]} | {photon_energy, angle_deg} | {beam_energy, m1?, m2?} (MeV)", "decays, invariant mass, Compton, threshold energy"},
    {"relativistic_rocket", ph_do_rocket, "relativity", "{distance_ly, acceleration?, stop_at_end?}", "constant proper acceleration"},
    {"schwarzschild", ph_do_schwarz, "relativity", "{mass or mass_sun, r?, a?, eccentricity?, impact?}", "horizon, clocks, perihelion advance, light bending"},
    {"constants", ph_do_const, "reference", "{}", "physical constants (CODATA 2022)"},
};
#define PH_NOPS ((int)(sizeof g_ph_ops / sizeof g_ph_ops[0]))
static const char CT_PHYSICS_DESC[] =
    "Solve a physics problem numerically instead of working it out by hand. Advanced quantum: VQE, QAOA, amplitude amplification, HHL, quantum walks, stabilizer and surface codes, "
    "tensor-network circuits, open systems (Lindblad), angular momentum, perturbation theory, Schrodinger equation, spin and Hubbard models. Classical: mechanics, orbits, any ODE, "
    "electromagnetism, optics, thermodynamics, relativity. problem = \"list\" shows every problem; a problem without input shows the data it takes.";
static const char CT_PHYSICS_PROPS[] =
    "\"problem\": {\"type\": \"string\", \"description\": \"Problem name, or list\"}, "
    "\"input\": {\"type\": \"object\", \"description\": \"The data, in the shape of that problem; numbers may be text such as \\\"pi/2\\\"\"}, "
    "\"seconds\": {\"type\": \"number\", \"description\": \"Time limit (default 60)\"}, "
    "\"seed\": {\"type\": \"integer\", \"description\": \"Seed of the random draws (default 1)\"}";
static const char CT_PHYSICS_REQ[] = "\"problem\"";
static int ph_off(const char *tool) { const char *e = getenv("KATANA_PHYSICS"); return e && !strcmp(e, "0") && !strcmp(tool, "Physics"); }
static void ph_list(Ph *p) {
    ph_p(p, "problems (call Physics with problem and input):"); const char *g = "";
    for (int i = 0; i < PH_NOPS; i++) { if (strcmp(g, g_ph_ops[i].group)) { g = g_ph_ops[i].group; ph_p(p, "\n[%s]", g); } ph_p(p, "\n%s - %s", g_ph_ops[i].name, g_ph_ops[i].what); }
    ph_p(p, "\nA problem without input returns the data it takes.");
}
static void js_escape(Buf *b, const char *s, size_t n);      /* src/app/server.c */
/* roda uma conta; 0 = erro, com a mensagem em out */
static int ph_run(const PhOpT *op, PhV in, double secs, uint64_t seed, char *out, size_t cap) {
    Ph *p = (Ph *)calloc(1, sizeof *p); if (!p) { snprintf(out, cap, "error: out of memory"); return 0; }
    p->out = out; p->cap = cap; p->in = in; p->t0 = ph_clock(); p->tmax = secs; p->rng = seed * 0x9E3779B97F4A7C15ull + 7; out[0] = 0; const int bad = setjmp(p->jb);
    if (!bad) { op->fn(p); while (p->n && out[p->n - 1] == '\n') out[--p->n] = 0; if (p->n + 2 >= cap) snprintf(out + cap - 32, 32, "\n[output cut: ask for less]"); }
    else snprintf(out, cap, "error: %s\n%s takes input %s", p->err, op->name, op->input);
    ph_release(p, NULL); free(p); return !bad;
}
static void ct_physics(const char *js, const char *end, char *out, size_t cap) {
    if (cap > 60000) cap = 60000;
    char *name = ct_str(js, end, "problem"), *txt = NULL; const PhOpT *op = NULL; for (int i = 0; name && i < PH_NOPS; i++) if (!strcasecmp(g_ph_ops[i].name, name)) op = &g_ph_ops[i];
    if (!op) { Ph p = {0}; p.out = out; p.cap = cap; if (name && *name && strcmp(name, "list")) ph_p(&p, "error: unknown problem '%.60s'\n", name); ph_list(&p); free(name); return; }
    PhV in = {0}; const char *a, *z; int have = 0;
    if (ct_find(js, end, "input", &a, &z)) { if (*a == '"') { txt = ct_unquote(a, z, NULL); in = (PhV){txt, txt + strlen(txt)}; } else in = (PhV){a, z}; in = ph_trim(in); have = in.a < in.z && *in.a == '{' && ct_skip(in.a, in.z) == in.z; if (!have) { snprintf(out, cap, "error: input must be a complete JSON object\n%s takes input %s", op->name, op->input); free(name); free(txt); return; } }
    else {      /* os campos soltos ao lado de problem tambem valem */
        const char *o = ct_obj(js, end), *e = o ? ct_skip(o, end) : NULL; if (e) { int n = 0; for (const char *q = o + 1; q < e;) { while (q < e && (isspace((unsigned char)*q) || *q == ',')) q++; if (q >= e || *q != '"') break; const char *ke = ct_skip(q, e); if (!ke) break; const size_t l = (size_t)(ke - q - 2); if (!((l == 7 && !memcmp(q + 1, "problem", 7)) || (l == 7 && !memcmp(q + 1, "seconds", 7)) || (l == 4 && !memcmp(q + 1, "seed", 4)))) n++; q = ke; while (q < e && (isspace((unsigned char)*q) || *q == ':')) q++; const char *ve = ct_skip(q, e); if (!ve || ve == q) break; q = ve; } if (n || op->fn == ph_do_const) { in = (PhV){o, e}; have = 1; } }
        if (!have) { snprintf(out, cap, "%s - %s\ninput: %s", op->name, op->what, op->input); free(name); return; }
    }
    char *ss = ct_str(js, end, "seconds"); double secs = ss ? atof(ss) : 60; free(ss); if (!(secs >= 1)) secs = 1; if (secs > 3600) secs = 3600;
    ph_run(op, in, secs, (uint64_t)ct_int(js, end, "seed", 1), out, cap); free(name); free(txt);
}
#include "compute/phys_test.c"        /* katana physics selftest */
/* katana physics [list | selftest | <problema> ['<entrada em JSON>']] */
static int physics_main(int argc, char **argv) {
    static char out[60000]; if (argc && !strcmp(argv[0], "selftest")) return ph_selftest(argc > 1 ? argv[1] : NULL);
    Buf b = {0}; buf_str(&b, "{\"problem\": \""); js_escape(&b, argc ? argv[0] : "list", strlen(argc ? argv[0] : "list")); buf_str(&b, "\""); if (argc > 1) { buf_str(&b, ", \"input\": "); buf_str(&b, argv[1]); } buf_str(&b, "}");
    ct_physics(b.p, b.p + b.n, out, sizeof out); puts(out); free(b.p); return !strncmp(out, "error:", 6);
}
