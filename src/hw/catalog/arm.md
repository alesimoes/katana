# arm: AArch64 CPUs (NEON, DotProd, I8MM, SVE/SVE2, SME, big.LITTLE, Apple silicon)

Checked against Arm, Linux kernel and Apple public documents on 2026-12-27 (sources at the end).

## Execution and SIMD
- NEON (Advanced SIMD): 32 registers V0-V31 of 128 bits, always present on AArch64; `<arm_neon.h>`.
  `vfmaq_f32(a,b,c)` = a + b*c fused; `vaddvq_f32` sums the 4 lanes.
- DotProd: `vdotq_s32(r,a,b)` (SDOT) adds 4 signed-byte products into each 32-bit lane. Optional before Armv8.4,
  mandatory from Armv8.4: test it (`__ARM_FEATURE_DOTPROD` at compile time, HWCAP_ASIMDDP at run time).
- I8MM (optional from Armv8.2 to 8.5): `vusdotq_s32` (unsigned x signed) and `vmmlaq_s32` (int8 matrix multiply).
- SVE: 32 scalable registers Z0-Z31, 16 predicate registers P0-P15, `<arm_sve.h>`. The vector length is fixed by
  the hardware, from 128 to 2048 bits; never assume it. `svcntw()` = number of 32-bit elements.
  Loop without scalar tail: `pg = svwhilelt_b32_u64(i, n)`; `svld1_f32(pg, p)` reads only active elements;
  `svmla_f32_m(pg, acc, a, b)` updates active lanes and keeps `acc` in the others; `svaddv_f32` reduces.
- Vector lengths of real cores: Fujitsu A64FX 512 bits; Neoverse V1 256; Neoverse N2 and V2 128; Cortex-X2, X3, X4,
  A710, A715, A720 128. At 128 bits SVE is no wider than NEON: the gain is predication.
- SVE2 extends SVE. SME adds a streaming SVE mode with its own vector length and the two-dimensional ZA array; base
  SME does not imply ordinary (non-streaming) SVE.

## Detecting
- Linux: `getauxval(AT_HWCAP)` bits HWCAP_ASIMD, HWCAP_ASIMDDP, HWCAP_ASIMDHP, HWCAP_SVE, HWCAP_ATOMICS, HWCAP_AES,
  HWCAP_SHA2; `getauxval(AT_HWCAP2)` bits HWCAP2_SVE2, HWCAP2_I8MM, HWCAP2_BF16, HWCAP2_SME.
  SVE length of the thread: `prctl(PR_SVE_GET_VL) & PR_SVE_VL_LEN_MASK`, in bytes.
- The kernel exports feature values that are safe across all CPUs of the system.
- Core kinds: `/sys/devices/system/cpu/cpuN/cpu_capacity` gives the relative capacity of each CPU.
- Apple: `sysctlbyname("hw.optional.arm.FEAT_DotProd")`, `...FEAT_I8MM` (a missing feature returns an error);
  `hw.nperflevels`, `hw.perflevelN.physicalcpu`, `.l1dcachesize`, `.l2cachesize` (lower N = faster cores);
  `hw.cachelinesize`. Page size: read `vm_page_size`, do not assume 4 KB (iOS uses 16 KB pages).

## Memory hierarchy
- Cores of one chip can be of different kinds (big.LITTLE): speed, and possibly caches, are per kind. Read them per kind.
- Neoverse N2: most unaligned accesses cost nothing; the exceptions are loads that cross a 64-byte line and stores
  that cross a 32-byte boundary ("Align stores on 32B boundary wherever possible").

## Pitfalls
- A parallel loop split evenly across big and small cores is held back by the small ones.
- SVE types have no fixed size: no `sizeof`, no arrays or struct members of `svfloat32_t`.
- Use the `_m` (merge) form when inactive lanes carry a value you need (an accumulator); `_x` only when the inactive
  result is never read.
- DotProd is signed x signed (or unsigned x unsigned, `vdotq_u32`); mixed signs need I8MM.

## Typical costs
Per-instruction latency and throughput are in the Software Optimization Guide of each core (Arm publishes one per
Cortex-A/X and Neoverse core). Not copied here.

## Kernels
arm_neon_dot, arm_neon_dotprod_i8, arm_sve_dot.

## Sources
- Arm NEON intrinsics: https://arm-software.github.io/acle/neon_intrinsics/advsimd.html and https://developer.arm.com/architectures/instruction-sets/intrinsics
- Arm C Language Extensions: https://arm-software.github.io/acle/main/acle.html
- SVE and SME guides: https://learn.arm.com/insights/sve/ , https://learn.arm.com/insights/sme/
- Linux hwcaps and SVE: https://docs.kernel.org/arch/arm64/elf_hwcaps.html , https://docs.kernel.org/arch/arm64/sve.html , https://docs.kernel.org/arch/arm64/cpu-feature-registers.html
- cpu_capacity: https://www.kernel.org/doc/Documentation/ABI/testing/sysfs-devices-system-cpu
- A64FX Microarchitecture Manual: https://github.com/fujitsu/A64FX ; core Technical Reference Manuals and the Neoverse N2 Software Optimization Guide on developer.arm.com
- Apple sysctl names: https://developer.apple.com/documentation/kernel/1387446-sysctlbyname/determining_instruction_set_characteristics

## Not verified
- Arm documents disagree on whether SVE lengths are any multiple of 128 bits or only powers of two.
- Whether a given Apple chip has SME, and that Apple silicon has no ordinary SVE (no official statement found).
- 16 KB pages on arm64 macOS (confirmed only for iOS).
- The kernels ran only in emulation (qemu-aarch64), never on ARM hardware; emulation says nothing about speed.
