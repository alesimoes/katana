# gpu-amd: AMD Radeon GPUs (wavefronts, RDNA, HIP) and Samsung Xclipse

Checked against AMD GPUOpen and ROCm documentation on 2026-12-27.

## Execution model
- Shader threads run in groups called wavefronts. GCN used groups of 64 (wave64); RDNA runs groups of 32 (wave32)
  natively and supports wave64.
- For compute across all generations: "Make the workgroup size a multiple of 64".
- Local data share (the `shared` memory of a work group) is banked, 32 banks, on RDNA and GCN.
- Programming: Vulkan compute shaders everywhere; HIP (ROCm) is AMD's C++ kernel language and runtime, with
  `__global__` kernels like CUDA.
- Samsung Xclipse (Exynos 2200) is based on RDNA 2: the same notes apply on those phones, through Vulkan.

## Kernels
glsl_saxpy, glsl_dot_blocks (local_size_x = 64 follows the advice above).

## Sources
- RDNA Performance Guide: https://gpuopen.com/learn/rdna-performance-guide/
- RDNA architecture slides: https://gpuopen.com/download/RDNA_Architecture_public.pdf
- HIP: https://rocm.docs.amd.com/projects/HIP/en/latest/what_is_hip.html
- Xclipse: https://semiconductor.samsung.com/processor/mobile-processor/exynos-2200/

## Not verified
- No kernel was run on an AMD GPU. No HIP example was written.
- Which RDNA generation later Xclipse models use.
