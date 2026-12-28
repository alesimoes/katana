/* ---------- forensic/all.c: analise de arquivos bit a bit (ferramenta Dissect, docs/forensic.md), na ordem em que as partes dependem ----------
 * Usa de fora so o inflate e o CRC de vision/png.c e o hash de compute/hash.c. Incluido por src/katana.c e pelo teste isolado
 * tools/forensictest/main.c. */
#include "core.c"       /* fonte com limites, saida em campos, pagina, orcamento, entropia */
#include "elf.c"        /* ELF: leitor estruturado e dissecador */
#include "pe.c"         /* PE e COFF: leitor estruturado e dissecador */
#include "ident.c"      /* assinaturas e identificacao pelo conteudo */
#include "prog.c"       /* Mach-O, ar, classe Java, DEX, WebAssembly, SPIR-V, bytecode de Python */
#include "archive.c"    /* zip, gzip, tar, xz, zstd, lz4, bzip2, 7z, rar, cab, cpio; abrir membros */
#include "image.c"      /* imagens, EXIF, ICC, XMP */
#include "media.c"      /* audio e video: recipientes */
#include "doc.c"        /* PDF, OLE, RTF, SQLite, fontes, ASN.1, registro, atalhos, device tree, GGUF */
#include "fs.c"         /* tabelas de particao e sistemas de arquivos */
#include "dump.c"       /* despejos de memoria e discos virtuais */
#include "x86.c"        /* desmontador x86 de 16, 32 e 64 bits */
#include "a64.c"        /* desmontador AArch64 */
#include "lang.c"       /* linguagem de descricao de estruturas */
#include "ops.c"        /* entropia, textos, busca, garimpo, comparacao, mapa */
#include "tool.c"       /* a ferramenta */
#include "disasm.c"     /* acao disasm: simbolos, enderecos, listagem */
