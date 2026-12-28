/* ---------- modulo algorithms: resultado exato de algoritmos classicos e o catalogo deles (docs/tools.md) ---------- */
#include "compute/algo_data.c"         /* RunAlgorithm: numeros exatos e leitura da entrada */
#include "compute/algo_seq.c"          /* ordenacao, busca, programacao dinamica, texto */
#include "compute/algo_graph.c"        /* grafos */
#include "compute/algo_run.c"          /* ferramenta RunAlgorithm */
#include "compute/algo_ref.c"          /* ferramenta AlgorithmRef: catalogo em data/coder/algo, sobre a base de padroes */

static const CtTool MOD_ALGORITHMS_TOOLS[] = {
    {"RunAlgorithm", ct_runalgorithm, 1, CT_RUNALGO_DESC, CT_RUNALGO_PROPS, CT_RUNALGO_REQ, 0, "input", "values,records,by,desc,unique,target,k,largest,edges,nodes,directed,from,to,source,sink,items,capacity,unbounded,coins,amount,intervals,allow_equal,a,b,text,pattern,words"},
    {"AlgorithmRef", ct_algorithmref, 1, CT_ALGOREF_DESC, CT_ALGOREF_PROPS, CT_ALGOREF_REQ},
};
static const Module MOD_algorithms = {
    .name = "algorithms",
    .desc = "classic algorithms run on your data, and a tested catalog of them",
    MOD_LIST(tools, MOD_ALGORITHMS_TOOLS),
    .data = "data/coder/algo",
};
