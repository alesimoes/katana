# x86-intel: Intel Core and Xeon CPUs (SSE, AVX2, AVX-512, AMX, AVX10, hybrid P/E cores)

Facts below were checked against Intel's public documents on 2026-12-27 (sources at the end). What could not be
checked is listed under "Not verified".

## Execution and SIMD
- SIMD registers: xmm 128-bit (SSE), ymm 256-bit (AVX/AVX2), zmm 512-bit (AVX-512). 8 float32 per ymm, 16 per zmm.
- FMA: `_mm256_fmadd_ps(a,b,c)` = a*b+c in one instruction (CPUID flag FMA).
- AVX-512 adds mask registers: `_mm512_maskz_loadu_ps(k, p)` loads only the elements whose mask bit is set, zeroes
  the rest, and masked-off elements do not fault. This removes the scalar loop tail.
- `_mm512_reduce_add_ps` is a sequence the compiler expands, not one instruction: keep it out of the inner loop.
- AVX512_VNNI: `_mm512_dpbusd_epi32(src,a,b)` multiplies groups of 4 unsigned bytes of `a` by the signed bytes of `b`
  and adds the 4 products into the 32-bit lane of `src`. Operand order matters (unsigned first).
- AMX (Sapphire Rapids, 4th Gen Xeon Scalable, and later): 8 tile registers tmm0-tmm7, 8 KB of state in total, each
  tile at most 16 rows x 64 bytes. TDPBSSD multiplies signed bytes of two tiles into 32-bit sums of a third.
  On Linux the process must ask first: `arch_prctl(ARCH_REQ_XCOMP_PERM /*0x1023*/, 18 /*AMX tile data*/)`.
- AVX10: Intel's current specification makes 512-bit vectors part of AVX10 on all future processors, P-cores and
  E-cores. AVX10.1 is the AVX-512 set of Granite Rapids; AVX10.2 adds instructions. Detect by CPUID
  (leaf 7 subleaf 1 EDX bit 19, then leaf 24H EBX[7:0] = version).

## Detecting (never assume from the model name)
- CPUID leaf 7 subleaf 0: EBX bit 5 AVX2, 16 AVX512F, 30 AVX512BW, 31 AVX512VL; ECX bit 11 AVX512_VNNI;
  EDX bit 15 hybrid, 22 AMX_BF16, 24 AMX_TILE, 25 AMX_INT8. Subleaf 1: EAX bit 4 AVX_VNNI, bit 5 AVX512_BF16.
- The operating system must have enabled the state: AVX-512 is usable only if CR4.OSXSAVE = 1 and XCR0[7:5] = 111b
  (and bits 2:1 set); read XCR0 with XGETBV, ECX = 0.
- Caches: CPUID leaf 4; size = (ways+1) * (partitions+1) * (line size+1) * (sets+1).
- Hybrid: CPUID leaf 1AH EAX[31:24] is the core type of the core that runs the instruction: 20H Intel Atom (E-core),
  40H Intel Core (P-core). Topology: leaf 1FH (preferred) or 0BH.

## Memory hierarchy
- Cache line: 64 bytes. Data written by different threads on the same line causes false sharing.
- The hardware prefetcher follows sequential streams (up to eight at once on the documented cores) and cannot
  prefetch non-sequential access: walk arrays in order, or prefetch by hand for indexed access.
- Actual cache sizes differ per model: read them (`Hardware` with no arguments).

## Pitfalls
- AVX <-> SSE transition: after 256-bit AVX code and before code that may run legacy SSE, execute VZEROUPPER
  (`_mm256_zeroupper()`); the penalty of not doing so depends on the microarchitecture.
- Frequency: on Skylake-server class processors heavy 512-bit floating-point and integer-multiply code runs at the
  lowest of three frequency levels (heavy AVX2 at the middle one). Measure whole-program time, not the kernel alone.
- Hybrid (12th Gen, Alder Lake): the E-cores do not support AVX-512 (the instruction set is kept the same on
  both core kinds). Do not hard-code "hybrid means no AVX-512" (AVX10 changes that): check CPUID.
- AMX state is large: call `_tile_release()` when done.

## Typical costs
Latency and throughput of each instruction per microarchitecture are in the Intel Intrinsics Guide (per intrinsic)
and the Optimization Reference Manual. They are not copied here: look the instruction up for the target core.

## Kernels
x86_avx2_dot, x86_avx512_dot, x86_avx512_vnni_dot, x86_amx_int8 (`Hardware` action=kernel name=<one of these>).

## Sources
- Intel Intrinsics Guide: https://www.intel.com/content/www/us/en/docs/intrinsics-guide/index.html
- Intel 64 and IA-32 Architectures Software Developer's Manual (CPUID, XCR0, AMX): https://cdrdv2.intel.com/v1/dl/getContent/671200
- Intel 64 and IA-32 Architectures Optimization Reference Manual, vol. 1 (248966): https://cdrdv2-public.intel.com/930021/248966-051-optimization-reference-manual-vol1.pdf
- Intel AVX10.2 Architecture Specification (361050): https://cdrdv2-public.intel.com/913918/361050-006-intel-avx10.2-arch-spec.pdf
- Linux AMX permission: https://docs.kernel.org/arch/x86/xstate.html

## Not verified
- AVX-512 availability on Raptor Lake, Meteor Lake and Arrow Lake (no per-generation statement was opened).
- Frequency behaviour of AVX-512 on cores newer than Skylake server.
- x86_amx_int8 was compiled but never run (no AMX machine here).
