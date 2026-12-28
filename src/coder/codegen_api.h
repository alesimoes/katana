/* ---------- coder/codegen_api.h: contrato estavel do codegen entre as fases (docs/codegen.md, "API") ----------
 * NAO e incluido por ninguem: o katana e uma unidade de compilacao so (src/katana.c) e os arquivos codegen*.c sao `static`. Este arquivo e a
 * lista do que cada modulo da fase 2 pode usar e do que precisa fornecer. Mudar uma assinatura aqui exige mudar docs/codegen.md e avisar os modulos.
 * Ordem de inclusao (katana.c, depois de coder/symedit.c): codegen.c, codegencheck.c, codegentype.c, codegendoc.c, codegenpy.c, [um arquivo por backend], codegeninc.c, codegenrun.c, codegentool.c.
 * Dependencias: so a biblioteca padrao (<stdio.h> <stdlib.h> <string.h> <stdarg.h> <ctype.h> <math.h>); codegentool.c e o unico que conhece o katana.
 *
 * ---- entrada e erros (codegen.c) ----
 *   int  cgx_parse(Cgx *g, const char *spec);            texto code spec ou JSON -> g->prog (AST); 0 se houve erro de sintaxe. g e zerado dentro.
 *   void cgx_free(Cgx *g);                                solta AST, simbolos, erros: tudo de uma vez (arena).
 *   g->err[i].line / .msg, g->nerr (ate 24), g->nerr_all  erros com linha (1-based, do texto normalizado se veio de JSON: g->norm) e o que se esperava.
 *   CgxNode: k (CGN_*), id (pre-ordem, estavel), sid (simbolo internado de s), line, ty (tipo apos cgx_check), a/b/c e b1/b2/b3 (filhos), raw[4], ref.
 *   int  cgx_intern(Cgx *g, const char *s);              id >= 1 do nome; cgx_symname(g, id) volta ao texto.
 * ---- validacao (codegencheck.c) ----
 *   int  cgx_check(Cgx *g);                               valida e anota tipos (n->ty), n->bi (embutida), n->ref (declaracao); 0 com erros em g->err.
 *   void cgx_stats(Cgx *g, CgxStats *st);                 funcoes, classes, testes, raw, nivel L1-L3, lista de operacoes.
 * ---- tipos e inferencia (codegentype.c; a fase 2 liga ao validador) ----
 *   CgxTypes T; cgx_ty_init/free; cgx_ty_prim/list/map/opt/tuple/fn/class/union/var/gen; cgx_ty_find; cgx_ty_unify; cgx_ty_assignable;
 *   cgx_ty_generalize / cgx_ty_instantiate (let-polimorfismo por niveis: T.level = profundidade do let); cgx_ty_str.
 * ---- geracao (codegendoc.c + um arquivo por backend) ----
 *   CgxGenOpts {width, comments, indent};  CgxBackend {name, alias, ext, gen};  const CgxBackend *cgx_backend(const char *name);
 *   int gen(Cgx *g, const CgxGenOpts *o, CgxB *code, CgxB *tests);   g ja validado; erros do backend em g->err; tests = corpo do harness (ou NULL).
 *   Documentos: cgx_dtext/dline/dsoft/dhard/dcat/dcatn/dnest/dgroup, cgx_render(doc, width, &out), cgx_docs_free.
 * ---- o que a fase 2 acrescenta (nomes reservados) ----
 *   codegencfg.c    CgxIr *cgx_ir_build(Cgx *g);  void cgx_ir_free(CgxIr *);  void cgx_ir_dump(const CgxIr *, CgxB *);  (CFG, dominadores, SSA; feito, ver docs/codegen.md secao 16)
 *   codegenflow.c   int cgx_flow_run(CgxIr *ir, CgxFlowReport *r);  (definicoes alcancaveis, vivacidade, constantes, codigo morto, variavel nao usada; feito)
 *   codegenopt.c    int cgx_opt_run(Cgx *g, const CgxOptOpts *o, CgxOptReport *r); int cgx_opt_fold(Cgx *g);  (otimizador com passes; feito)
 *   codegeninfer.c  int cgx_infer(Cgx *g, CgxTypes *T);  (PRONTO: inferencia HM com niveis, any gradual, fluxo; escreve n->tid, n->cert, n->chk; docs/codegen.md 5b)
 *                int cgx_infer_ex(Cgx *g, CgxTypes *T, int flags, CgxB *report);  (flags 1: lets, 2: usos; report = assinaturas com a certeza)
 *                int cgx_check_ex(Cgx *g, CgxTypes *T, int infer);  (cgx_check e, se infer, a inferencia; ordem de inclusao: depois de codegentype.c)
 *                CgxNode.tid = tipo (TYK_GEN = parametro de tipo da funcao); .cert 1 derivado 2 declarado 3 any; .chk = tipo exigido de um valor any (marca, nao teste)
 *   codegentool.c   void codegen_tool(const char *js, const char *end, char *out, size_t cap);  (a ferramenta CodeGen)
 */
