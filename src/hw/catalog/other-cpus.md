# other-cpus: POWER (VSX), LoongArch (LSX/LASX), IBM Z, WebAssembly SIMD: where the official references are

Only the existence of each extension and its header were checked (2026-12-27). No kernel for these was written or
compiled here; treat anything beyond the lines below as unknown and read the reference first.

- POWER: VSX, 64 vector-scalar registers vs0-vs63; intrinsics in `<altivec.h>`.
  https://gcc.gnu.org/onlinedocs/gcc/PowerPC-AltiVec_002fVSX-Built-in-Functions.html and the OpenPOWER Vector
  Intrinsics Programming Reference, https://openpowerfoundation.org/specifications/vectorintrinsicprogrammingreference/
- LoongArch: LSX (128-bit, `<lsxintrin.h>`, `-mlsx`) and LASX (256-bit, `<lasxintrin.h>`).
  https://loongson.github.io/LoongArch-Documentation/LoongArch-Vol1-EN.html ,
  https://gcc.gnu.org/onlinedocs/gcc/LoongArch-SX-Vector-Intrinsics.html
- IBM Z: vector facility, `<vecintrin.h>` with `-mzvector` (z13 and later).
  https://gcc.gnu.org/onlinedocs/gcc/S_002f390-and-zSeries-Options.html (the register width was not verified).
- WebAssembly: fixed-width SIMD, one 128-bit type `v128`; `<wasm_simd128.h>`.
  https://github.com/WebAssembly/simd/blob/main/proposals/simd/SIMD.md , https://emscripten.org/docs/porting/simd.html
