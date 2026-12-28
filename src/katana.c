/* katana: motor de inferencia de modelos de linguagem escrito do zero em C.
 * Este arquivo e a unidade de compilacao unica: so inclui as partes, na ordem em que dependem umas das outras.
 * As partes nao sao compiladas sozinhas (funcoes static compartilhadas); para compilar: ./build.sh
 *
 *   engine/  inferencia: GGUF, tokenizador, kernels de CPU, Vulkan/OpenCL, MoE, DeltaNet, amostragem
 *   agent/   camadas em cima do modelo: ferramentas, prompt de sistema, terminal, MCP, contexto, sessoes
 *   app/     console, servidor HTTP, subcomandos e main
 */
#include "engine/base.c"               /* includes, utilitarios, pool de threads, mapa string->int */
#include "engine/dialect.c"            /* dialeto do modelo: interpreta o template de conversa do GGUF (unico lugar que conhece formatos) */
#include "engine/model.c"              /* estruturas, leitura do GGUF, tipos de quantizacao, carga do modelo */
#include "engine/tokenizer.c"          /* tokenizadores (BPE, SentencePiece, pre-tokenizacao por familia) */
#include "engine/dialect_parts.c"      /* dialeto: marcas de turno, chamada e resultados recortadas do template do modelo */
#include "engine/cpu_kernels.c"        /* matematica e produtos na CPU (float, inteiros, VNNI), backends de GPU base */
#include "engine/cpu_lowbit.c"         /* produtos inteiros dos tipos de poucos bits (IQ2/IQ3/IQ4, Q2_0): AVX2 e AVX-512 */
#include "compute/cybase.c"            /* codificacoes e criptografia (docs/compute/crypto-classic.md): base, aleatoriedade do sistema */
#include "compute/hash.c"              /* MD5, SHA-1, SHA-2, SHA-3, BLAKE2 */
#include "compute/kdf.c"               /* HMAC, HKDF, PBKDF2, scrypt, Argon2 */
#include "compute/cymp.c"              /* palavras de 64 bits e Montgomery: criptografia, auth/, Calc, ChainLab */
#include "engine/shards.c"             /* shards (pesos ja no layout da GPU) */
#include "engine/vk_dense.c"           /* Vulkan: grafo denso e prompt em lote */
#include "engine/vk_moe.c"             /* Vulkan: MoE, cache de especialistas, MLA */
#include "engine/qwen35.c"             /* qwen35/qwen35moe: DeltaNet, atencao com portao, grafo Vulkan */
#include "engine/spec.c"               /* geracao especulativa: rascunhador do contexto, politica e driver comuns aos modelos */
#include "engine/vk_spec.c"            /* passada de K posicoes: apelidos, foto do DeltaNet, calor e especialistas, comuns aos modelos */
#include "engine/vk_qnspec.c"          /* qwen35moe: passada de K posicoes */
#include "engine/vk_gemma4.c"          /* gemma4 em Vulkan (hibrido) */
#include "engine/vk_qwen35d.c"         /* qwen35 denso no modo hibrido: prompt em lote com os produtos na GPU */
#include "engine/mm_n.c"               /* produtos em lote na CPU (mm_n) e seus nucleos: Q4_K/Q5_K/Q6_K, poucos bits, BF16 */
#include "engine/qwen4exp.c"           /* qwen4exp na CPU: 4 ramos residuais, atencao esparsa, n-gramas no disco */
#include "engine/gpu_suspend.c"        /* gpu_suspend/gpu_resume: solta a VRAM do qwen35moe ou do qwen4exp e a recompoe (Render do agente) */
#include "engine/sampler.c"            /* amostrador: min-p, penalidades, typical-p, mirostat v2, DRY, logit_bias, seed (katana samplertest) */
#include "engine/forward.c"            /* camadas na CPU em lote, forward, amostragem, decodificacao especulativa, generate */
#include "engine/granite.c"            /* granitehybrid: Mamba-2 (SSD) intercalado com atencao, MoE em toda camada */
#include "engine/smallthinker.c"       /* smallthinker: roteador antes da atencao, ReGLU, janela 3:1 com NoPE nas globais */
#include "engine/vk_granite.c"         /* granitehybrid em Vulkan (hibrido): produtos densos na GPU, Mamba-2 e atencao na CPU */
#include "engine/spectime.c"           /* katana spectime: custo da passada em lote em relacao a um token */
#include "engine/qtest.c"              /* katana qtest: teste dos tipos de quantizacao */
#include "engine/expert_tier.c"          /* camadas de memoria dos especialistas: RAM com leitura paralela do SSD, previsao, medidas */
#include "engine/prepare.c"            /* perfil por modelo e katana prepare */
#include "app/console.c"               /* console (cores, Ctrl+C, comandos de barra) e conversa simples */
#include "app/embed.c"                 /* katana embed: embeddings de texto (embeddinggemma2) na CPU, embed_text() */
#include "app/embsvc.c"                /* servico de embeddings para as ferramentas: carga unica, cache em disco, es_rank() */
#include "agent/knote.c"               /* notas [katana: ...] do motor: tabela de tipos, orcamento e escape unico */
#include "agent/tools.c"               /* agente: ferramentas basicas (arquivos, web, memoria, sudo, caminhos) */
#include "coder/roots.c"               /* coder: raiz do indice por init (marcador ROOT), indice da home, absorcao */
/* visao: imagens na conversa (docs/vision.md) */
#include "vision/tensor.c"             /* algebra float32 na CPU: produto em blocos, norma, GELU, atencao (sem nada de imagem) */
#include "vision/png.c"                /* limites, orientacao do EXIF, inflate, PNG e BMP */
#include "vision/webp.c"               /* WebP com e sem perda, com transparencia */
#include "agent/doctext.c"             /* texto de PDF e de arquivos de escritorio (docx, xlsx, pptx, odt), sem biblioteca */
#include "vision/jpeg.c"               /* JPEG sequencial e progressivo; escolha do formato */
#include "vision/resize.c"             /* tamanho pela regra de referencia, bicubico, recortes */
#include "vision/vit.c"                /* projetor (GGUF) e codificador de imagem */
#include "vision/image.c"              /* marcas, ids, vetores, posicoes, projetor ao lado do modelo */
#include "agent/todo.c"                /* lista de tarefas do proprio modelo (TodoWrite) */
#include "agent/project.c"             /* instrucoes do projeto (KATANA.md, AGENTS.md) */
#include "agent/undo.c"                /* versao anterior dos arquivos alterados; /undo */
#include "agent/web.c"                 /* web: curl, HTML para texto, WebFetch, busca */
#include "agent/webnav.c"              /* navegacao: paginas guardadas, offset, find, links, conteudo principal */
#include "agent/websrc.c"              /* fontes da web: registro, roteador, leitores json/feed/html, verificador (docs/web-sources.md) */
#include "agent/prompt.c"              /* agente: ambiente e prompt de sistema */
#include "agent/mcp.c"                 /* cliente MCP */
#include "agent/mcp_channel.c"         /* canal MCP: mensagens e confirmacoes empurradas por um servidor */
#include "agent/mcp_extra.c"           /* MCP alem do basico: variaveis na configuracao, roots, anotacoes, elicitation */
#include "agent/devtools.c"            /* utilitarios de execucao: aspas de shell, captura de saida */
#include "agent/code.c"               /* leitura por trechos e verificacao de sintaxe depois de gravar */
#include "agent/reaper.c"              /* vigia: encerra os comandos do agente quando ele morre (SIGKILL incluido) */
#include "agent/exec.c"                /* execucao de comandos: stdin fechado, timeout, inicio+fim da saida, anel dos ultimos comandos */
#include "agent/sudo.c"                /* sudo: pedido de senha (terminal ou modal), arquivos como root */
#include "agent/jobs.c"                /* comandos em segundo plano (Bash em segundo plano) */
#include "agent/langhint.c"            /* causa provavel de um erro de compilador, para a dica do Bash */
#include "agent/diagnose.c"            /* dica de proximo passo quando um comando falha */
#include "agent/diagcc.c"              /* dicas para erros de compilacao e de ligacao de C e Rust */
#include "agent/howto.c"               /* receitas de uso das ferramentas (Skill) */
#include "agent/terminal.c"            /* execucao do Bash e shell root persistente (pty) */
#include "agent/locate.c"              /* navegacao no computador: caminho citado que nao existe, nota de lugar */
#include "agent/ask.c"                 /* interacao com o usuario: pergunta com opcoes (AskUserQuestion) */
#include "agent/planmode.c"            /* modo plano: so leitura ate o usuario aprovar (/plan, /go) */
#include "agent/trust.c"               /* classes de confianca, sessao contaminada, saida de dados locais recusada (docs/security.md) */
#include "agent/dispatch.c"            /* despacho das ferramentas e leitura das chamadas em XML */
#include "agent/fmt_glm.c"             /* chamada de ferramenta no formato do GLM */
#include "agent/fmt_gemma4.c"          /* ferramentas no formato nativo do Gemma 4 */
#include "agent/turns.c"               /* mensagens de resultado e marcas de chamada, com as pecas do template do modelo */
#include "agent/prefix_cache.c"        /* cache de prefixo persistente e aquecimento */
#include "agent/snapshots.c"            /* fotos do estado recorrente na RAM, para voltar atras */
#include "agent/reuse.c"               /* chamada de leitura repetida na conversa: resultado ainda no contexto, nao roda de novo (KATANA_REUSE) */
#include "agent/reqcard.c"             /* ficha do pedido: fatos que o usuario ja deu, lembrados nas mensagens seguintes */
#include "agent/facts.c"               /* caderno de fatos e leitura por diferenca */
#include "agent/images.c"              /* as imagens da conversa: receita de cada uma, para o pedido seguinte partir dela */
#include "agent/context.c"             /* compactacao do contexto */
#include "agent/delegate.c"            /* subagente com contexto limpo (delegate) */
/* segundo conjunto de ferramentas do agente, uma por arquivo (docs/tools.md) */
#include "tools/common.c"              /* argumentos em JSON, arquivos vistos na conversa */
#include "tools/bash.c"                /* Bash, TaskStop, Monitor, SendInput */
#include "tools/read.c"
#include "tools/write.c"
#include "tools/edit.c"
#include "tools/notebookedit.c"
#include "tools/regex.c"               /* motor de expressoes regulares do Grep */
#include "tools/filewalk.c"
#include "tools/grep.c"
#include "tools/find.c"                /* Find: navegacao por intencao, indice da pasta e referencias */
#include "tools/findgraph.c"           /* Find: grafo de arquivos, ativacao esparsa, nota de vizinhos */
#include "tools/symbols.c"             /* Symbols: consultas do indice de simbolos (def, refs, callers, ...), via coder/symtool.c */
#include "tools/webfetch.c"
#include "tools/websearch.c"
#include "tools/tasks.c"               /* TodoWrite */
#include "tools/askuserquestion.c"
#include "tools/planmode.c"            /* EnterPlanMode, ExitPlanMode */
#include "tools/agent.c"
#include "tools/worktree.c"              /* EnterWorktree, ExitWorktree */
#include "tools/powershell.c"            /* PowerShell */
#include "tools/lsp.c"                   /* LSP */
#include "tools/schedule.c"              /* CronCreate, CronDelete, CronList, ScheduleWakeup */
#include "tools/notify.c"                /* PushNotification, SendUserFile, EndConversation */
/* autenticacao e autorizacao (docs/auth.md); o binario usa parte destas funcoes, as outras tem teste em tools/authtest */
#ifndef _WIN32
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "auth/prim.c"                 /* auth: primitivas (hashes, HMAC e KDFs sao os de src/compute/) */
#include "auth/text.c"                 /* auth: base64url, base32, base58, JSON estrito */
#include "auth/otp.c"                  /* auth: HOTP, TOTP */
#include "auth/password.c"             /* auth: guarda e regra de senha */
#include "auth/jwt.c"                  /* auth: JWS, JWT, JWK */
#include "auth/session.c"              /* auth: sessoes, CSRF, revogacao, anel de chaves */
#include "auth/oauth.c"                /* auth: OAuth 2.1, OIDC, DPoP */
#include "auth/x509.c"                 /* auth: certificados, cadeia, TLS mutuo */
#include "auth/webauthn.c"             /* auth: passkeys */
#include "auth/token.c"                /* auth: macaroon, DID, credenciais verificaveis, SD-JWT */
#include "auth/threshold.c"            /* auth: derivacao hierarquica, Shamir, DKG, FROST, OPRF */
#include "auth/opaque.c"               /* auth: OPAQUE */
#include "auth/policy.c"               /* auth: papeis, atributos, relacoes, confianca zero */
#pragma GCC diagnostic pop
#endif
#include "tools/auth.c"                /* AuthRef, AuthCheck, katana auth */
#include "tools/mcpres.c"                /* ListMcpResourcesTool, ReadMcpResourceTool, WaitForMcpServers */
#include "tools/toolsearch.c"            /* ToolSearch */
#include "tools/skillpack.c"             /* skills embutidas: compilar para cada sistema */
#include "tools/skill.c"                 /* Skill */
#include "tools/reportfindings.c"        /* ReportFindings */
#include "tools/messages.c"              /* SendMessage, ListAgents, SubagentHandback */
#include "tools/workflow.c"              /* Workflow */
#include "tools/render.c"                /* Render: katana render generate como ferramenta do agente */
#include "tools/langguide.c"             /* LanguageGuide: guias por linguagem, cartao no pedido e no primeiro Write/Edit */
#include "tools/langcheck.c"             /* compila ou analisa o arquivo depois de Write e Edit */
#include "compute/algo_data.c"         /* RunAlgorithm: numeros exatos e leitura da entrada */
#include "compute/algo_seq.c"          /* ordenacao, busca, programacao dinamica, texto */
#include "compute/algo_graph.c"        /* grafos */
#include "compute/algo_run.c"          /* ferramenta RunAlgorithm */
#include "compute/base.c"              /* Calc: erros, prazo e arena do motor de calculo (docs/compute.md) */
#include "compute/bigint.c"            /* inteiros grandes */
#include "compute/bigfloat.c"          /* decimais com a precisao pedida */
#include "compute/value.c"             /* valores: inteiro, racional, decimal, complexo, lista, quantidade, data */
#include "compute/parse.c"             /* texto -> arvore */
#include "compute/symbolic.c"          /* simplificacao, derivada, primitiva, polinomios */
#include "compute/numtheory.c"         /* primos, modular, corpos finitos, combinatoria */
#include "compute/linalg.c"            /* matrizes */
#include "compute/units.c"             /* unidades, constantes fisicas, datas */
#include "compute/stats.c"             /* estatistica e distribuicoes */
#include "compute/numeric.c"           /* integral, raizes, otimizacao, EDO, FFT, esparsas */
#include "compute/calculus.c"          /* formas que recebem a expressao (solve, integral, ode, ...) */
#include "compute/funcs.c"             /* tabela das funcoes */
#include "compute/eval.c"              /* avaliador e kc_run */
#include "tools/calc.c"                /* ferramenta Calc */
#include "hw/hwdetect.c"               /* hardware desta maquina: CPUID/hwcaps, nucleos, caches, NUMA, GPUs e limites pelo Vulkan */
#include "tools/hardware.c"            /* Hardware: a maquina, notas por arquitetura e kernels de exemplo (docs/hardware.md) */
#include "tools/targets.c"               /* Targets e katana targets: C e Rust para Linux, Windows, macOS, Android e iOS */
#include "tools/codegen.c"               /* CodeGen: codigo a partir de uma especificacao, via coder/codegentool.c */
#include "compute/codec.c"             /* hex, base32/58/64/85, URL, UTF-16, punycode */
#include "compute/deflate.c"           /* deflate, zlib, gzip, CRC, Adler */
#include "compute/aead.c"              /* AES, GCM, ChaCha20-Poly1305 */
#include "compute/ecc.c"               /* P-256, P-384, P-521, secp256k1: pontos, ECDH, ECDSA, Schnorr */
#include "compute/ed25519.c"           /* X25519 e Ed25519 */
#include "compute/rsa.c"               /* RSA: chaves, CRT, OAEP, PSS, PKCS#1 */
#include "compute/keyfile.c"           /* chaves em PEM */
#include "compute/modes.c"             /* outros modos do AES, CMAC, HPKE */
#include "compute/h2c.c"               /* hash-to-curve */
#include "compute/classic.c"           /* cifras classicas, so para estudo */
#include "compute/ecstudy.c"           /* corpo, pontos e coordenadas para estudo */
#include "compute/failures.c"          /* falhas classicas demonstradas */
#include "compute/cytest.c"            /* conferencia com os vetores oficiais */
#include "tools/crypto.c"              /* Crypto */
#include "compute/chain_base.c"        /* ChainLab (docs/compute/blockchain.md): bytes, hashes, 256 bits, RLP, Base58, Bech32 */
#include "compute/chain_data.c"        /* Merkle, Patricia, cabecalho, codigos de apagamento, disponibilidade de dados */
#include "compute/chain_verkle.c"      /* arvore Verkle didatica */
#include "compute/chain_tx.c"          /* enderecos, transacoes UTXO e de conta, EIP-712, abstracao de conta, carteiras */
#include "compute/chain_net.c"         /* Kademlia, boato, mempool, relogios, CRDTs */
#include "compute/chain_cons.c"        /* prova de trabalho e de participacao, PBFT, Tendermint, HotStuff, DAG, sharding */
#include "compute/chain_vm.c"          /* maquina virtual de contrato e demonstracoes de falhas */
#include "compute/chain_scale.c"       /* canais, HTLC, rollups */
#include "compute/chain_econ.c"        /* pontes, MEV, oraculo, revisao de Solidity */
#include "compute/chain_ref.c"         /* catalogo por nivel */
#include "compute/chain_run.c"         /* ferramenta ChainLab */
#include "compute/chain_test.c"        /* katana chaintest */
#include "compute/phys_core.c"         /* Physics: entrada, expressoes, algebra linear, integrador, minimizador */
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
/* compute/ quantico: simulador, fisica e matematica quantica, distribuicao de chaves simulada, criptografia pos-quantica (docs/compute/quantum.md) */
#include "compute/pq_hash.c"           /* pos-quantica: nomes pq_ dos hashes de compute/hash.c */
#include "compute/pq_mlkem.c"          /* ML-KEM (FIPS 203) */
#include "compute/pq_mldsa.c"          /* ML-DSA (FIPS 204) */
#include "compute/pq_slhdsa.c"         /* SLH-DSA (FIPS 205) */
#include "compute/qmath.c"             /* complexos, matrizes, autovalores hermitianos, avaliador de expressoes de operadores */
#include "compute/qsim.c"              /* simulador de circuitos: vetor de estado, matriz densidade, ruido, emaranhamento, linguagem de circuitos, codigos */
#include "compute/qalgo.c"             /* Deutsch-Jozsa, Bernstein-Vazirani, Simon, Grover, QFT, estimacao de fase, Shor, teleporte, correcao de erros */
#include "compute/qphys.c"             /* constantes, Schrodinger 1D (estacionaria e no tempo), evolucao, sistemas padrao */
#include "compute/qkd.c"               /* distribuicao quantica de chaves simulada: BB84, seis estados, B92, E91, BBM92 e pos-processamento */
#include "compute/quantum_tool.c"      /* ferramentas Quantum, QuantumPhysics e PostQuantum */
#include "compute/qselftest.c"         /* autotestes das tres, contra resultados analiticos e respostas conhecidas */
#include "math/all.c"                    /* matematica avancada (docs/math.md): modulo isolado, prefixos x* */
#include "studio/audio/all.c"            /* som do estudio de jogos (docs/studio/audio.md): modulo isolado, prefixo snd_ */
#include "studio/geo/all.c"              /* estudio de jogos: nucleo de geometria e pecas (docs/studio/geometry.md); prefixos geo_/Geo */
#include "tools/advancedmath.c"          /* AdvancedMath: a matematica avancada como ferramenta */
#include "studio/module.c"             /* modulo do estudio de jogos: o unico ponto que o nucleo usa (liga e desliga) */
#include "studio/mat/all.c"              /* estudio de jogos: materiais e texturas (docs/studio/materials.md); a espinha do estudio o acha por ST_MAKER_MAT */
#include "tools/table.c"               /* tabela, despacho e katana tool */
#include "agent/brief.c"               /* formato brief do KATANA.md: lint, never/ask impostos, nota de fim de pedido */
#include "agent/docsel.c"              /* o motor escolhe, nos .md do projeto, os trechos que importam para o pedido */
#include "coder/store.c"             /* armazenamento generico: segmentos imutaveis, manifesto, escritor unico (sem tipos de codigo) */
#include "coder/ignore.c"           /* coder: o que o indice deixa de fora e por que (lista interna unica, segredos, overrides) */
#include "coder/storedocs.c"         /* catalogo generico de documentos, atualizacao incremental, index/status/verify/compact */
#include "coder/watch.c"             /* coder: vigia de arquivos da sessao (STUB, fase 4) */
#include "coder/fresh.c"             /* coder: confere arquivo citado contra o catalogo (STUB, fase 4) */
#include "coder/statemap.c"          /* coder: mapa de estado por nivel (STUB, fase 6) */
#include "coder/graph.c"             /* coder: grafo de arquivos derivado dos niveis (STUB, fase 7) */
#include "coder/maint.c"             /* coder: manutencao do indice, gc, quarentena (STUB, fase 8) */
#include "coder/indexctl.c"          /* coder: quando revalidar o indice (index_ensure, index_touch) e cache das visoes de leitura */
#include "coder/types.c"             /* modulo de inteligencia de codigo (em cima do motor): tipos compartilhados */
/* coder: os submodulos entram aqui, um #include por linha, antes de coder.c */
#include "coder/parse.c"              /* katana coder symbols: analisador estrutural exato por linguagem */
#include "coder/parse2.c"             /* coder: linguagens e formatos acrescentados (C#, Swift, PHP, Dart, Scala, Lisp, SQL, configuracao...) */
#include "coder/keys.c"              /* coder: chaves de texto (ligacoes por texto igual: eventos, rotas, ambiente, mensagens) */
#include "coder/kb.c"                /* base de conhecimento de padroes (katana coder kb) */
#include "compute/algo_ref.c"          /* ferramenta AlgorithmRef: catalogo em data/coder/algo, sobre a base de padroes */
#include "coder/text.c"              /* coder: tokenizador e normalizador morfologico pt/en */
#include "agent/memory.c"            /* memoria: remember, katana memory (usa o tokenizador) */
#include "coder/symindex.c"          /* coder: indice de simbolos e referencias (secoes 0x200) */
#include "coder/symquery.c"          /* coder: consultas estruturais (def, refs, callers, callees, uses, outline, at, deps, impact) */
#include "coder/flow.c"              /* coder: ligacoes por chave de texto (katana coder flow) */
#include "coder/symtool.c"           /* coder: ferramenta Symbols e Find mode=refs em cima do indice de simbolos */
#include "coder/symedit.c"           /* coder: Edit por simbolo com validacao (scanner da familia, chamadores, LSP opcional) */
/* codegen (docs/codegen.md): gerador de codigo a partir da especificacao (code spec); quem chama e a ferramenta CodeGen (codegentool.c). O pragma cobre so
 * este bloco: parte da API so e usada por tools/codegen (otimizador, cache, dumps). A ordem e a de tools/codegen/codegencli.c. */
#define CGX_INC_KATANA 1             /* o escritor do AST incremental passa por ct_edit_symbol (symedit.c) */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "coder/codegen.c"                  /* codegen: nucleo: UIR-H, parser, tipos */
#include "coder/codegenreg.c"               /* codegen: registro de operacoes */
#include "coder/codegencheck.c"             /* codegen: validador */
#include "coder/codegentype.c"              /* codegen: tabela de tipos e unificacao */
#include "coder/codegeninfer.c"             /* codegen: inferencia de tipos */
#include "coder/codegendoc.c"               /* codegen: algebra de documentos e renderizador */
#include "coder/codegenpy.c"                /* codegen: backend Python e tabela de backends */
#include "coder/codegenjs.c"                /* codegen: backends JavaScript e TypeScript */
#include "coder/codegenc.c"                 /* codegen: backend C */
#include "coder/codegengo.c"                /* codegen: backend Go */
#include "coder/codegencfg.c"               /* codegen: CFG, dominadores, SSA */
#include "coder/codegenflow.c"              /* codegen: analises de fluxo de dados e relatorio */
#include "coder/codegenopt.c"               /* codegen: otimizador */
#include "coder/codegendep.c"               /* codegen: grafo de dependencia e cache de codigo */
#include "coder/codegeninc.c"               /* codegen: AST incremental */
#include "coder/codegenrun.c"               /* codegen: executor isolado (Landlock, seccomp, limites) */
#include "coder/codegentool.c"              /* codegen: a ferramenta CodeGen */
#pragma GCC diagnostic pop
#include "coder/search.c"            /* coder: busca por nome e texto (indice em secoes 0x100, canais, fusao, evidencia) */
#include "coder/findstore.c"        /* coder: o Find unificado: candidatos do indice, indice de trechos por consulta, grafo derivado de N2/N3 (fase 7) */
#include "coder/crawl.c"              /* coder: o rastreador do indice (katana coder crawl): niveis N0..N3, retomavel, sob demanda */
#include "coder/coder.c"              /* despacho de `katana coder <sub>` */
#include "uioe/types.c"
#include "uioe/trace.c"
#include "uioe/state.c"
#include "uioe/registry.c"
#include "uioe/interpret.c"
#include "uioe/card.c"                 /* UIOE U10: cartoes de conector externo (consultas nomeadas de um servidor MCP) */
#include "uioe/fresh_rules.c"           /* UIOE: atualidade, detector por regras */
#include "uioe/fresh_linear.c"          /* UIOE: atualidade, classificador linear */
#include "uioe/fresh_embed.c"           /* UIOE: atualidade, protipos de embedding */
#include "uioe/classify.c"
#include "uioe/route.c"
#include "uioe/evgraph.c"              /* UIOE U3: grafo de evidencias, fusao e ordem */
#include "uioe/verify.c"               /* UIOE U3: reler as linhas citadas */
#include "uioe/conn_file.c"            /* UIOE U3: conectores de arquivos e documentos */
#include "uioe/conn_docs.c"            /* UIOE N4: docs.search, busca hibrida em documentos (palavras, vetores, RRF) */
#include "uioe/conn_web.c"             /* UIOE: o conector web.search sobre o roteador de fontes (agent/websrc.c) */
#include "uioe/conn_memory.c"          /* UIOE U8: o conector memory.recall (a memoria do dono como evidencia datada) */
#include "uioe/conn_local.c"           /* UIOE U8: session.facts, history.search, skill.match, howto.recipes */
#include "uioe/conn_ext.c"             /* UIOE U10: a chamada de um conector externo com cartao */
#include "uioe/conn_code.c"           /* UIOE U3: conectores de codigo (API estruturada do coder) */
#include "uioe/pin.c"                  /* UIOE: a rota fixada antes de ler conteudo (docs/security.md) */
#include "uioe/cache.c"                /* UIOE: memoria de resultados de conector (sessao) */
#include "uioe/budget.c"               /* UIOE U3: prazos, disjuntor, uma chamada de conector */
#include "uioe/pipes.c"                /* UIOE U3: pipelines por tipo de tarefa */
#include "uioe/orch.c"                 /* UIOE U3: maquina de estados, porta G4 a G6 */
#include "uioe/evrender.c"             /* UIOE U3: saida em texto e JSON, traco da recuperacao */
#include "uioe/ctxb.c"                /* UIOE U4: o Construtor de Contexto (o bloco `[katana: context ...]`) */
#include "uioe/api.c"                 /* UIOE U4: uioe_prepare, a porta antes do modelo */
#include "uioe/facade.c"              /* UIOE U5: Find e Symbols como fachadas do mesmo motor (KATANA_UIOE=full) */
#include "uioe/cli.c"
#include "agent/extend.c"              /* katana init, skill, mcp; /init /skill /mcp e prompts do MCP */
#include "agent/mcp_serve.c"           /* katana mcp serve: o katana como servidor MCP (stdio) */
#include "agent/callgrammar.c"         /* chamadas de ferramenta validas por construcao (nome, chaves, valores tipados) */
#include "agent/teacher.c"             /* modo professor: um modelo maior responde no lugar do local (API de mensagens) */
#include "agent/flow.c"                /* fluxos declarados (playbooks): o estado do trabalho por eventos, lido pelo estado duravel (docs/flows.md) */
#include "agent/flowmem.c"             /* memoria de fluxos: licoes de "falha seguida de sucesso", recuperacao pelo estado, reordenacao pelo modelo */
#include "agent/resume.c"              /* estado duravel do trabalho: registro de eventos, carga, ponto de salvamento (docs/flow-resume.md) */
#include "agent/resume_note.c"         /* as projecoes do estado: bloco resume, capsula, katana flow state */
#include "agent/reqctx.c"              /* o bloco unico de contexto de cada pedido, no fim da mensagem do usuario (docs/harness.md) */
#include "agent/loop.c"                /* sessoes (gravar, retomar) e o laco do agente */
#include "agent/sessfail.c"            /* katana agentlog: falhas de conversa nas sessoes gravadas (chamada repetida, fato pedido de novo, plano refeito) */
#include "agent/agentlog.c"            /* katana agentlog: chamadas, falhas e repeticoes por ferramenta no registro de acoes */
#include "app/netguard.c"              /* servidor: limite de chave errada, conexoes lentas, pedidos repassados por proxy */
#include "app/server.c"                /* servidor HTTP (pagina, /api/chat, rede, fila do modelo) */
#include "app/openai.c"                /* API no formato da OpenAI (/v1/chat/completions, /v1/models) */
#include "app/agentapi.c"              /* o agente pela rede: /v1/agent/sessions (katana serve --agent) */
#include "app/train.c"                 /* especializacao: passo para tras, AdamW, katana train, .kspec (KATANA_SPEC) */
#include "app/transcript.c"            /* transcricoes de um agente de programacao -> conversas, para o katana import */
#include "app/importer.c"              /* katana import: conversas de fora -> dados de treino no formato do modelo */
#include "app/knowledge.c"             /* katana knowledge: notas de texto das sessoes anteriores (build, search, stats) */
#include "app/distill.c"               /* katana distill: um modelo professor trabalha com as ferramentas do katana */
#include "app/heldout.c"               /* tarefas separadas do codebench (o portao): nunca viram dados de treino */
#include "app/learn.c"                 /* katana export (sessoes -> dados) e katana learn (aprende com o proprio uso) */
#ifndef KATANA_BUILD
#define KATANA_BUILD "?"
#endif
#if defined(__has_include)
#if __has_include("app/changes.inc")
static const char KATANA_CHANGES[] =
#include "app/changes.inc"
;
#else
static const char KATANA_CHANGES[] = "";
#endif
#else
static const char KATANA_CHANGES[] = "";
#endif
#include "app/webui.c"                 /* a pagina do agente no navegador (katana serve --agent, katana web; docs/web.md) */
#include "app/codebench.c"             /* katana codebench: o juiz (tarefas com testes escondidos): run, verify, compare, list */
#include "app/forge.c"                 /* katana codebench forge: tarefas novas por mutacao e reescrita das existentes */
#include "app/update.c"                /* katana update: compila, confere e troca o programa instalado */
#include "app/specialize.c"            /* katana specialize: versoes especialistas (teacher, tools, code) de ponta a ponta */
#ifndef _WIN32
#include "app/curriculum.c"            /* katana curriculum: as convencoes (KATANA.md, skills, MCP) viram dados de treino */
#else                                  /* os geradores de cenario usam fork, bash e links: so Linux */
static int curriculum_main(int argc, char **argv) { (void)argc; (void)argv; fprintf(stderr, "katana curriculum: ainda nao disponivel no Windows\n"); return 1; }
#endif
#include "app/catalog.c"               /* maquina, catalogo de modelos e download (hw, catalog, pull) */
#include "app/launch.c"                /* katana sem subcomando: console na pasta atual, headless (-p), install, adopt */
#include "app/deeptest.c"              /* katana selftest --deep: caminhos, estado, contexto longo, precisao */
#include "app/attbench.c"              /* katana attbench: custo da atencao do qwen35moe por posicao */
#include "app/visiontest.c"            /* katana vision: cabecalho, custo, etapas para o oraculo, fuzz dos decodificadores */
#include "app/snaptest.c"              /* katana snaptest e snapreplay: fotos do estado recorrente */
#include "app/toktest.c"              /* katana toktest <gguf>: auditoria do tokenizador (dourados, ida e volta, conferencias) */
/* compute: laboratorio de criptografia avancada (katana advcrypto; docs/compute/crypto-advanced.md). Codigo de estudo, nao auditado. */
#include "compute/adv_base.c"          /* nomes adv_ dos hashes, HMAC, HKDF e ChaCha20 de compute/; gerador aleatorio, arnes de teste */
#include "compute/adv_bn.c"            /* inteiros grandes, Montgomery, primos */
#include "compute/adv_ec.c"            /* curvas de Weierstrass (P-256, BLS12-381 G1), hash para a curva, ECDSA com RFC 6979 */
#include "compute/adv_ct.c"            /* tecnicas de tempo constante: comparacao, selecao, troca, escada de Montgomery */
#include "compute/adv_share.c"         /* compartilhamento de segredo: Shamir, Feldman */
#include "compute/adv_zk.c"            /* conhecimento zero: Schnorr, Chaum-Pedersen, Pedersen, intervalo, produto interno */
#include "compute/adv_sig.c"           /* Schnorr, multiassinatura, FROST, assinaturas cegas, ECVRF */
#include "compute/adv_pairing.c"       /* emparelhamento BLS12-381, assinaturas BLS, KZG */
#include "compute/adv_he.c"            /* homomorfica: Paillier e um esquema de reticulado */
#include "compute/adv_mpc.c"           /* multipartidaria: triplas de Beaver, transferencia cega, porta embaralhada, OPRF */
#include "compute/adv_proto.c"         /* arvore de Merkle, acordo de chaves de tres DH, catraca dupla */
#include "compute/adv_pq.c"            /* pos-quanticos de estudo: KEM de LWE, Goppa, SIDH de brinquedo */
#include "compute/adv_attack.c"        /* criptoanalise de livro-texto sobre exemplos proprios */
#include "compute/adv_cli.c"           /* katana advcrypto: testes, matriz, shamir, merkle */
#include "app/main.c"                  /* toktest, subcomandos e main */
#include "app/convert.c"               /* katana convert: checkpoint do Hugging Face (safetensors) -> GGUF */
#include "render/sdconvert.c"           /* katana render convert: pesos do Stable Diffusion 1.5 -> GGUF (docs/render.md) */
#include "render/sdgguf.c"              /* render: leitor de GGUF (tensores por nome, sem copiar) */
#include "render/sdops.c"               /* render: convolucao, norma por grupos, SiLU, ampliacao (CPU, NHWC) */
#include "render/sdclip.c"              /* render: tokenizador e codificador de texto CLIP */
#include "render/sdunet.c"              /* render: UNet e ControlNet (CPU) */
#include "render/sdvae.c"               /* render: VAE, codificador e decodificador (CPU) */
#include "render/sdmask.c"              /* render: mascara de inpaint e tela de outpaint (katana render mask) */
#include "render/sdgen.c"               /* render: amostrador, PNG, bordas e o comando katana render generate */
#include "render/sdbrief.c"             /* render: o briefing e o prompt, sem reescrita nem corte; conta tokens e recusa o que passa do limite (katana render brief) */
#include "render/sdlogo.c"               /* render: logo (PNG com alfa) composto no render gerado (katana render logo) */
#include "render/fxconvert_text.c"      /* render: conversor do codificador de texto do FLUX.2 klein (katana render flux-convert-text) */
#include "render/fxtext.c"              /* render: texto do FLUX.2 klein, Qwen3-4B camadas 9/18/27 (katana render flux-text) */
#include "render/sdspec.c"              /* render: pedido -> especificacao de imagem -> prompt do Stable Diffusion (katana render spec) */
#include "render/sdtest.c"              /* katana render selftest: as operacoes contra os tensores de referencia */
#include "engine/cu_mod.c"             /* CUDA (opcional, API do driver carregada em tempo de execucao): camada, produtos em PTX, kernels de apoio */
#include "render/sdvk.c"               /* render: Stable Diffusion 1.5 na GPU (Vulkan): arena, kernels GLSL */
#include "render/sdcu.c"               /* render: Stable Diffusion 1.5 na GPU (CUDA): UNet, ControlNet, VAE */
#include "render/fxconvert_vae.c"        /* render: VAE do FLUX.2 klein, conversor (katana render flux-vae convert) */
#include "render/fxvk.c"              /* render: FLUX.2 na GPU (Vulkan): produtos Q4_K/Q5_K, blocos do transformador */
#include "render/fxvaegpu.c"        /* render: VAE do FLUX.2 na GPU (Vulkan): convolucao, GroupNorm */
#include "render/fxvae.c"                /* render: VAE do FLUX.2 klein na CPU (katana render flux-vae selftest) */
#include "render/fxdit.c"              /* render: transformador do FLUX.2 klein (katana render flux-dit) */
#include "render/krdit.c"              /* render: transformador do Krea 2 Turbo, ida na CPU (katana render krea-dit) */
#include "render/krvae.c"              /* render: VAE do Krea 2, conversor e decodificador na CPU (katana render krea-vae) */
#include "render/fxlora.c"             /* render: adaptadores LoRA do transformador do FLUX.2 klein (.fxlora) */
#include "render/fxback.c"             /* render: volta (gradientes) das pecas do transformador, para o treino de LoRA */
#include "render/fxblocks.c"           /* render: ida guardada e volta dos blocos do FLUX.2 klein, passo de treino */
#include "render/fxgen.c"              /* render: FLUX.2 klein completo, amostrador e referencias (katana render generate --engine flux) */
#include "render/krgen.c"              /* render: Krea 2 completo, texto, amostrador e testes (katana render generate --engine krea) */
#include "render/fxgrad.c"             /* render: testes de gradiente do treino (katana render flux-train selftest-grad) */
#include "studio/phys/all.c"            /* estudio: fisica de jogo (docs/studio/physics.md), prefixo gp_; a espinha do estudio a acha por ST_MAKER_PHYS */
#include "studio/game/all.c"            /* estudio: mecanicas, fases provadas e balanceamento (docs/studio/gameplay.md) */
#include "app/game.c"                  /* katana game: esqueleto, verificacao sem tela e sprites de jogos; plugins de motor de jogo (docs/games.md) */
#include "studio/view/all.c"            /* estudio de jogos, ver o que foi criado: renderizador na CPU e pagina 3D (docs/studio/view.md) */
#include "studio/play/all.c"            /* estudio: play.h e o pacote .kpak, comuns a simulacao, desenho e conferencia (docs/studio/pack.md) */
#include "studio/import/all.c"        /* katana studio import: modelos de fora (Tripo, Blender) viram gente que anda e veiculo que se dirige; modulo removivel (docs/studio-import.md) */
#include "studio/all.c"                /* katana studio: jogos a partir de uma descricao, conferidos por um jogador automatico (docs/studio/architecture.md) */
#include "render/fxtrain.c"            /* render: treino de LoRA do FLUX.2 klein (katana flux-train) */
