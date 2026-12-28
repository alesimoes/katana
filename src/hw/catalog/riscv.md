# riscv: RISC-V CPUs with the V vector extension (RVV 1.0)

Checked against the RISC-V specifications and Linux kernel documents on 2026-12-27.

## Execution and SIMD
- V 1.0 (ratified): 32 vector registers v0-v31; v0 is also the mask register. VLEN (bits per register) is chosen by
  the implementation, a power of two up to 2^16; with the V extension it is at least 128.
- `vsetvli rd, rs1, vtype`: the program asks for AVL elements (rs1) of a given element width and register grouping
  (LMUL); the instruction returns vl, how many this iteration processes. A loop has no scalar tail: the last
  iteration just gets a smaller vl.
- C intrinsics, `<riscv_vector.h>`: `__riscv_vsetvl_e32m1(avl)`, `__riscv_vsetvlmax_e32m1()`,
  `__riscv_vle32_v_f32m1(p, vl)`, `__riscv_vfmacc_vv_f32m1(vd, vs1, vs2, vl)` (vd = vs1*vs2 + vd),
  `__riscv_vfredusum_vs_f32m1_f32m1`, `__riscv_vfmv_f_s_f32m1_f32`.
- RVA23 makes V mandatory (it was optional in RVA22).

## Detecting
- Linux: the `riscv_hwprobe` system call, key RISCV_HWPROBE_KEY_IMA_EXT_0, bit RISCV_HWPROBE_IMA_V (V 1.0).
- Compile time: `-march=rv64gcv`, macro `__riscv_vector`.

## Pitfalls
- Elements past vl in a destination are not preserved by default (tail agnostic). An accumulator that lives across
  iterations must use the `_tu` (tail undisturbed) variant, e.g. `__riscv_vfmacc_vv_f32m1_tu`.
- Never assume VLEN: sizes of buffers that hold a vector come from `__riscv_vsetvlmax_*()` at run time.

## Kernels
riscv_rvv_dot.

## Sources
- V extension 1.0: https://docs.riscv.org/reference/isa/v20260120/unpriv/v-st-ext.html
- Intrinsics: https://github.com/riscv-non-isa/rvv-intrinsic-doc (branch v1.0.x)
- hwprobe: https://docs.kernel.org/arch/riscv/hwprobe.html
- RVA23 profile: https://github.com/riscv/riscv-profiles/blob/main/src/rva23-profile.adoc

## Not verified
- Cache sizes, pipeline and costs of any specific RISC-V core (they are per vendor; none was looked up).
- The kernel ran only in emulation (qemu-riscv64, VLEN 128, 256, 1024), never on RISC-V hardware.
