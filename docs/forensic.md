# File analysis, bit by bit (`src/forensic/`, tool `Dissect`)

`Dissect` says what a file is from its content, shows every field of it with offset, size and value, says which structure a
given byte belongs to, and which bytes nothing explains. It is C code of this project with no library. It only reads: it never
writes to the file, runs it, mounts it or unpacks it to disk, and it does not break encryption or software protection.

## Reader interface for other modules

The module `forensic` includes `forensic/all.c`; a module that declares `.needs = "forensic"` can call the functions below (prefix `bx_`, all `static`).
They do not print, do not depend on the tool, and return empty or shortened tables for damaged input instead of failing.

```c
BxSrc s; char err[400];
bx_open(&s, path, err, sizeof err);      /* regular file or block device; 0 = refused, err says why */
bx_open_mem(&s, buf, n);                 /* or bytes in memory (not copied) */
BxV v = bx_all(&s);                      /* a view: every offset below is relative to it */
BxV part = bx_sub(v, off, n);            /* a part of a view, cut at its end */
bx_close(&s);
```

| Call | What it gives |
|---|---|
| `bx_rd(v, off, buf, n)` | copies up to `n` bytes, returns how many were there, the rest of `buf` is zero |
| `bx_u8`, `bx_u16`, `bx_u24`, `bx_u32`, `bx_u64` `(v, off, big_endian)` | an integer, 0 past the end (`bx_u8` takes no byte order); `bx_in(v, off, n)` tells whether it was inside |
| `bx_is(v, off, bytes, n)` | the bytes at `off` are these |
| `bx_ident(v, &id)` | `BxId`: `id` (key of the format: `elf`, `pe`, `zip`, `pdf`, ...), `name`, `ext`, `mime`, `kind`, `sure` (3 certain, 2 probable, 1 guess) |
| `bx_entropy(v, off, n)`, `bx_hist(v, off, n, h)`, `bx_crc32v(v, off, n, &ok)` | bits per byte (0 to 8), byte histogram, CRC-32 |
| `bx_elf_read(v, &e, err, cap)`, `bx_elf_free(&e)` | `BxElf`: header, `sec[shnum]` (`name type flags addr off size link info`), `seg[phnum]` (`type flags off vaddr filesz memsz`), `truncated` |
| `bx_elf_syms(v, &e, dynamic, f, u)` | calls `f(u, BxSym *)` for each symbol; `f` returns 0 to stop. Imports are dynamic symbols with `shndx == 0` |
| `bx_elf_dyn(v, &e, f, u)` | calls `f(u, tag, value, off)` for each dynamic entry (`DT_NEEDED` is 1, the name is an offset in the table at `DT_STRTAB`) |
| `bx_elf_v2o(&e, va, &left)`, `bx_elf_o2v(&e, off)` | address to file offset and back (`BX_NONE` when not mapped) |
| `bx_elf_sec(&e, ".text")` | a section by name, or NULL |
| `bx_pe_read(v, &p, err, cap)`, `bx_pe_free(&p)` | `BxPe`: `bits mach stamp chars dllchars entry base subsys`, `dir[ndir]` (`rva size`), `sec[nsec]` (`name vaddr vsize off size flags`), `overlay` (end of the last section) |
| `bx_pe_imports(v, &p, f, u)`, `bx_pe_exports(v, &p, f, u)` | calls `f(u, BxImp *)` (`dll name ord slot delay`) or `f(u, BxExp *)` (`name fwd ord rva`) |
| `bx_pe_r2o(&p, rva, &left)`, `bx_pe_o2r(&p, off)` | RVA to file offset and back |
| `bx_member(v, id, name, &r, &own, err, cap)` | opens a member of zip, tar, ar, gzip or zlib; `own` is the decompressed source, close it with `bx_close` |
| `bx_x86_one(p, n, addr, bits, txt, cap)`, `bx_a64_one(p, n, addr, txt, cap)` | one instruction from bytes: returns its size and writes its text (Intel syntax on x86); no state, no setjmp |

Strings the readers return are already escaped (control bytes, invalid UTF-8 and direction marks become `\xNN`), so compare a
raw name with `bx_rd` when the exact bytes matter. The structs own memory: free them. Do not keep a `BxElf` or `BxPe` across a
call of the tool itself (`bx_run` frees every block of the module when it starts and ends).

## The tool

`Dissect(path, action, ...)` (`src/tools/dissect.c`), in the module `forensic` (`src/modules/forensic.c`, `docs/modules.md`):
`katana module off forensic` turns it off. It is listed by name and not declared in the prompt.

| Action | Arguments | Result |
|---|---|---|
| `identify` (default) | | format by content, confidence, sha256, entropy; a name whose extension disagrees with the content is flagged |
| `dissect` | `part`, `format` | every field with offset, size and value, in groups; `part` shows one group whole |
| `at` | `offset` | the fields and regions that hold that byte |
| `map` | | regions claimed by the format reader and the bytes nothing explains |
| `hex`, `strings`, `entropy`, `find`, `carve` | `offset`, `size`, `pattern`, `min` | raw views; `find` takes `4d 5a ?? 00` or `text:...` |
| `diff` | `other` | where two files differ |
| `disasm` | `symbol`, `addr`, `offset`, `size`, `arch` | listing of ELF, PE or raw bytes with symbol names; with no argument it starts at the entry point or `.text` |
| `struct` | `spec` | reads a new format from a description |

Every call takes `member` (a file inside zip, tar, ar, gzip or zlib; `a!!b` for nested), `from` and `limit` (paging).

Limits: one request has 15 s of CPU and 256 MB of memory; network captures are only identified; SVE and SME instructions are
named by group, without operands; APFS, Btrfs and other large file systems show their main structures only.

## Tests

`sh tools/forensictest/build.sh [asan]` builds the module alone. `tools/forensictest/run.sh` checks identification, fields and
disassembly on files it builds itself, then runs the mutation fuzzer under the sanitizers. `discheck.py` compares the
disassemblers with the system one, instruction by instruction.
