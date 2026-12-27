# x86-amd: AMD Zen CPUs (AVX2, AVX-512 on Zen 4 and Zen 5, caches, what differs from Intel)

Checked against AMD's public documents on 2026-12-27 (sources at the end).

## Execution and SIMD
- Same instruction sets and intrinsics as Intel up to AVX-512 (the x86-intel notes on intrinsics, masks, VNNI and
  VZEROUPPER apply). Differences are in how wide the hardware really is and what is fast.
- Zen 4 (EPYC 9004): AVX-512 including VNNI and BF16, executed on a 256-bit datapath: a 512-bit
  operation takes two steps. The gain comes from masks, VNNI and more registers, not from width.
- Zen 5: the optimization guide states a 512-bit datapath for all operations and recommends 512-bit (ZMM) code.
  On EPYC 9005 a BIOS setting can make the processor execute 512-bit vectors as two 256-bit halves.
- No AMX: AMD's CPUID documentation has no AMX feature bits (inferred from their absence; rely on CPUID).
- Generation by CPUID family and model (as the Linux kernel classifies them): family 17h = Zen, Zen+, Zen 2;
  family 19h models 00-0Fh, 20-5Fh = Zen 3 and 10-1Fh, 60-AFh = Zen 4; family 1Ah = Zen 5 and newer.

## Detecting
- Feature bits are the same CPUID leaves as Intel (leaf 1, leaf 7).
- Caches: CPUID Fn8000_001D with ECX = 0, 1, 2... (valid only if Fn8000_0001 ECX TopologyExtensions is set); ways,
  partitions, line size and sets as in Intel leaf 4. Fn8000_0005 gives L1, Fn8000_0006 L2 and L3 (L3 in 512 KB units).
- Threads per core: Fn8000_001E EBX[15:8] + 1.

## Memory hierarchy (Zen 5 guide)
- Cache line 64 bytes; L1 data 48 KB and L1 instruction 32 KB per core; L2 1 MB per core; L3 shared, up to 96 MB.
- Op cache: 64 sets x 16 ways, about 6K instructions.
- Other generations differ: read the sizes of the machine (`Hardware` with no arguments).

## Pitfalls
- PDEP/PEXT (BMI2) are microcoded on family 17h (Zen, Zen 2) and native from family 19h (Zen 3) on. The BMI2 bit is
  set on both: choose the code path by family, not by the bit.
- Gather: "Avoid GATHER instructions when the indices are known ahead of time" (Zen 5 guide).
- REP MOVS is microcoded; for sizes at or above the L3 size Zen 5 uses streaming stores.
- Frequency: AMD states that AVX-512 on EPYC 9004 (Zen 4) causes neither a frequency drop nor higher power. This is
  the vendor's claim for server parts; no equivalent statement was found for Zen 5.

## Typical costs
The latency spreadsheet shipped with each Software Optimization Guide lists latency and throughput per instruction.
Not copied here.

## Kernels
x86_avx2_dot, x86_avx512_dot, x86_avx512_vnni_dot (the same sources run on Zen 4 and Zen 5).

## Sources
- Software Optimization Guide for the AMD Zen 5 Microarchitecture (58455): https://docs.amd.com/api/khub/documents/RCLISlZoOyWkKA9SYwLLDQ/content
- AMD64 Architecture Programmer's Manual, vol. 1-5 (CPUID): https://docs.amd.com/api/khub/documents/SLs_hsYJwsu9rrIjE0rGxA/content
- HPC Tuning Guide for AMD EPYC 9004 (256-bit datapath, frequency): https://docs.amd.com/api/khub/documents/NgOfoW49HKdzztTeLBbekA/content
- Software Optimization Guide, family 19h / Zen 3 (56665): https://docs.amd.com/api/khub/documents/evLVi6~ZqtLjeStmBSVThA/content
- Family and model ranges: arch/x86/kernel/cpu/amd.c in the Linux kernel source.

## Not verified
- The Zen 4 optimization guide (57647) could not be downloaded; the Zen 4 facts come from the other AMD documents above.
- Whether mobile Zen 5 parts use a 256-bit datapath.
- None of the kernels was run on AMD hardware (this machine is Intel).
