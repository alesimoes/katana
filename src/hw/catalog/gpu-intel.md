# gpu-intel: Intel integrated and Arc GPUs (execution units, SIMD width, shared memory)

Checked against Intel's oneAPI GPU Optimization Guide (2024.0) on 2026-12-27.

## Execution model
- The GPU is built from execution units (EUs). On Xe-LP each EU runs seven hardware threads and a dual subslice
  holds 16 EUs; Xe-HPG and Xe-HPC are built from Xe-cores with vector and matrix engines.
- The compiler turns a kernel into SIMD code of width 8, 16 or 32; that width is the sub-group size
  (`intel::reqd_sub_group_size` in SYCL; in Vulkan read the subgroup size, `Hardware` prints it).
- On an integrated GPU the memory is system DRAM, shared between CPU and GPU.
- Programming: Vulkan compute shaders; SYCL on top of Level Zero with Intel's own stack.

## Kernels
glsl_saxpy, glsl_dot_blocks.

## Sources
- oneAPI GPU Optimization Guide: https://cdrdv2-public.intel.com/790956/oneapi_optimization-guide-gpu_2024.0-771772-790956.pdf

## Not verified
- That sharing DRAM lets CPU and GPU use one buffer without a copy in a given API (the guide's zero-copy passages
  are about other cases).
- No kernel was run on an Intel GPU here; the Vulkan limits of this machine's Intel GPU were only read.
