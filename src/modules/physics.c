/* ---------- modulo physics: contas de fisica (docs/physics.md) ---------- */
#include "compute/phys_core.c"         /* entrada, expressoes, algebra linear, integrador, minimizador */
#include "compute/phys_pauli.c"        /* somas de Pauli, vetor de estado, leitura de circuitos */
#include "compute/phys_var.c"          /* VQE e QAOA */
#include "compute/phys_qalgo.c"        /* amplificacao e estimativa de amplitude, HHL, passeios quanticos */
#include "compute/phys_stab.c"         /* simulacao por estabilizadores, codigos estabilizadores */
#include "compute/phys_surface.c"      /* codigo de superficie, emparelhamento de peso minimo */
#include "compute/phys_tn.c"           /* redes tensoriais: circuitos em MPS, DMRG */
#include "compute/phys_many.c"         /* cadeias de spin, Hubbard, quench, Ising classico */
#include "compute/phys_open.c"         /* equacao de Lindblad */
#include "compute/phys_spin.c"         /* momento angular, hidrogenio */
#include "compute/phys_pert.c"         /* perturbacao, Schrodinger 1D, tunelamento */
#include "compute/phys_mech.c"         /* mecanica classica, EDOs */
#include "compute/phys_em.c"           /* eletromagnetismo, optica */
#include "compute/phys_thermo.c"       /* termodinamica, estatistica */
#include "compute/phys_rel.c"          /* relatividade */
#include "compute/phys_run.c"          /* ferramenta Physics e katana physics */

static const CtTool MOD_PHYSICS_TOOLS[] = {
    {"Physics", ct_physics, 1, CT_PHYSICS_DESC, CT_PHYSICS_PROPS, CT_PHYSICS_REQ, CTF_ANYARG, "input"},      /* ANYARG: os dados podem vir soltos, fora de input */
};
static const ModCmd MOD_PHYSICS_CMDS[] = {
    {"physics", physics_main, "  katana physics [list | selftest | <problema> ['<entrada em JSON>']]   contas de fisica, sem modelo\n"},
};
static const Module MOD_physics = {
    .name = "physics",
    .desc = "physics problems solved numerically (quantum, mechanics, electromagnetism, thermodynamics, relativity)",
    MOD_LIST(tools, MOD_PHYSICS_TOOLS),
    MOD_LIST(cmds, MOD_PHYSICS_CMDS),
};
