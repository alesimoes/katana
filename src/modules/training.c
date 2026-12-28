/* ---------- modulo training: especializar o modelo e gerar os dados de treino (docs/specialization.md, docs/curriculum.md) ---------- */
#include "app/importcmd.c"             /* katana import: conversas de fora -> dados de treino */
#include "app/distill.c"               /* katana distill: um modelo professor trabalha com as ferramentas do katana */
#include "app/learn.c"                 /* katana export (sessoes -> dados) e katana learn (aprende com o proprio uso) */
#include "app/specialize.c"            /* katana specialize: versoes especialistas (teacher, tools, code) de ponta a ponta */
#ifndef _WIN32
#include "app/curriculum.c"            /* katana curriculum: as convencoes (KATANA.md, skills, MCP) viram dados de treino */
#else                                  /* os geradores de cenario usam fork, bash e links: so Linux */
static int curriculum_main(int argc, char **argv) { (void)argc; (void)argv; fprintf(stderr, "katana curriculum: ainda nao disponivel no Windows\n"); return 1; }
#endif

/* argv[0] e o primeiro argumento depois do comando. Todos carregam o modelo so na CPU e sem especializacao: o forward de treino nao ve adaptadores */
static Model *tr_model(const char *path) {
    static Model m;
    putenv_dup("KATANA_CPU=1"); putenv_dup("KATANA_SPEC=");
    load_model(&m, path);
    return &m;
}
#define TR_ARGS(n, how) do { if (argc < (n)) { fprintf(stderr, "uso: katana %s\n", how); return 1; } } while (0)
static int tr_train(int argc, char **argv) { TR_ARGS(2, "train <modelo.gguf> <dados.jsonl> [opcoes]"); Model *m = tr_model(argv[0]); print_info(m); return train_main(m, argv[0], argc - 1, argv + 1); }
static int tr_compare(int argc, char **argv) { TR_ARGS(2, "compare <modelo.gguf> --val-data F a.kspec [b.kspec ...]"); return tm_compare_main(tr_model(argv[0]), argc - 1, argv + 1); }
static int tr_gradcheck(int argc, char **argv) { TR_ARGS(1, "gradcheck <modelo.gguf> [T]"); return train_gradcheck(tr_model(argv[0]), argc > 1 ? atoi(argv[1]) : 12); }
static int tr_kerneltest(int argc, char **argv) { return argc && !strcmp(argv[0], "bench") ? tk_bench(argc > 1 ? atoi(argv[1]) : 4, 2000) : tk_selftest(); }
static int tr_import(int argc, char **argv) { TR_ARGS(3, "import <modelo.gguf> <entrada.jsonl> <saida.jsonl> [opcoes]"); return import_main(argv[0], argc - 1, argv + 1); }
static int tr_merge(int argc, char **argv) { TR_ARGS(3, "merge <modelo.gguf> <espec.kspec> <saida.gguf>"); return merge_cmd(argv[0], argv[1], argv[2]); }
static int tr_distill(int argc, char **argv) { TR_ARGS(1, "distill --url URL --model M \"tarefa\""); return distill_main(argc, argv); }
static int tr_export(int argc, char **argv) { TR_ARGS(1, "export <saida.jsonl> <sessoes>"); return export_main(argc, argv); }
static int tr_learn(int argc, char **argv) { TR_ARGS(1, "learn <modelo.gguf> [opcoes]"); return learn_main(g_orig_argv[0], argc, argv); }
static int tr_curriculum(int argc, char **argv) { TR_ARGS(1, "curriculum <subcomando> (docs/curriculum.md)"); return curriculum_main(argc, argv); }
static int tr_specialize(int argc, char **argv) { TR_ARGS(1, "specialize <modelo.gguf> [all|teacher|tools|code|knowledge] | --status"); return specialize_main(g_orig_argv[0], argc, argv); }
static const ModCmd MOD_TRAINING_CMDS[] = {
    {"train", tr_train,
     "  katana train <modelo.gguf> <dados.jsonl> [--train padroes] [--rank R] [--experts N] [--steps N] [--lr X] [--seq T] [--out f.kspec]\n"
     "                                       especializa o modelo (grava so os tensores treinados; KATANA_SPEC=f.kspec aplica)\n"},
    {"import", tr_import,
     "  katana import <modelo.gguf> <entrada.jsonl> <saida.jsonl> [--system keep|ksess:ARQ|file:ARQ|none] [--only-known-tools]\n"
     "                                       conversas (mensagens ou ShareGPT) -> dados de treino no formato exato do modelo\n"},
    {"distill", tr_distill,
     "  katana distill --url URL --model M [--format qwen|json|gemma4|glm] [--out f.jsonl] \"tarefa\"\n"
     "                                       um modelo professor (API no formato da OpenAI) resolve a tarefa com as ferramentas do katana\n"},
    {"export", tr_export,
     "  katana export <saida.jsonl> <sessoes.ksess ou pastas> [--bench resultados.jsonl]   sessoes do agente -> dados de treino\n"},
    {"learn", tr_learn,
     "  katana learn <modelo.gguf> [--rounds N] [--repeat K] [--teacher URL --teacher-model M] [-- opcoes do train]\n"
     "                                 aprende com o proprio uso: coleta no codebench, treina no que passou, prova e guarda o melhor\n"},
    {"specialize", tr_specialize,
     "  katana specialize <modelo.gguf> [all|teacher|tools|code|knowledge] [--from PASTA] [--sessions PASTA] [--hours H] [--wait-idle [H]] [--dry-run]\n"
     "                                 a rotina da noite: conhecimento, dados, plano de memoria, treino e relatorio (padroes no katana.cfg)\n"
     "  katana specialize --status           relatorio das noites (janelas vistas, perda, comandos para testar e ativar)\n"},
    {"merge", tr_merge,
     "  katana merge <modelo.gguf> <espec.kspec> <saida.gguf>   GGUF novo com a especializacao dentro\n"},
    {"compare", tr_compare,
     "  katana compare <modelo.gguf> --val-data F [--drift-data G] a.kspec [b.kspec ...]   perda por fonte e deriva (KL) de especializacoes contra a base\n"},
    {"gradcheck", tr_gradcheck,
     "  katana gradcheck <modelo.gguf> [T]   confere o passo para tras do treino (forward x motor, gradientes x diferencas finitas)\n"},
    {"curriculum", tr_curriculum, NULL},
    {"kerneltest", tr_kerneltest, NULL},
};
static const Module MOD_training = {
    .name = "training",
    .desc = "specialize the model: training data, training, comparison and merging",
    MOD_LIST(cmds, MOD_TRAINING_CMDS),
};
