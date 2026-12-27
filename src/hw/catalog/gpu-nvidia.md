# gpu-nvidia: NVIDIA GPUs and CUDA (threads, blocks, warps, shared memory, coalescing)

Checked against NVIDIA's CUDA documentation on 2026-12-27.

## Execution model
- A kernel is a function marked `__global__`, launched as `kernel<<<grid, block>>>(args)`. It runs once per thread;
  threads form blocks, blocks form the grid. Built-ins: `threadIdx`, `blockIdx`, `blockDim`, `gridDim`.
- At most 1024 threads per block. All threads of a block run on one streaming multiprocessor (SM) and share
  `__shared__` memory; `__syncthreads()` is a barrier for the block.
- The hardware runs threads in warps of 32. When threads of a warp take different branches, the warp executes each
  path in turn with the other threads disabled.
- `atomicAdd` exists for int, unsigned, unsigned long long, float, double.
- Device code is compiled by nvcc (NVIDIA toolkit). Through the driver API a program can also load a kernel as PTX
  text at run time, with no toolkit on the machine.

## Memory
- Global memory access should be coalesced: adjacent threads touch adjacent addresses.
- Shared memory is banked; several addresses of one request in the same bank are served one after another.
- Minimise host <-> device transfers; page-locked (pinned) host memory gives the highest transfer bandwidth.
- A discrete card has its own memory: everything the kernel touches must fit there (`Hardware` shows how much).

## Pitfalls
- Threads per block: a multiple of the warp size (32); 128 to 256 is the suggested starting range.
- The grid is rounded up, so every kernel needs the `if (i < n)` guard.
- Float constants need the `f` suffix; without it the arithmetic is done in double.
- Integer division and modulo are costly (they compile to up to 20 instructions).

## Kernels
cuda_saxpy_dot (CUDA C++), glsl_saxpy and glsl_dot_blocks (Vulkan, also run on NVIDIA).

## Sources
- CUDA Programming Guide: https://docs.nvidia.com/cuda/cuda-programming-guide
- CUDA C++ Best Practices Guide: https://docs.nvidia.com/cuda/cuda-c-best-practices-guide/index.html

## Not verified
- cuda_saxpy_dot was not compiled by nvcc and not run: this machine has no NVIDIA toolkit and the card was not
  used. Only its device code was parsed by another compiler's CUDA front end with stand-in declarations.
- Per-generation facts (number of SMs, shared memory per SM, tensor cores) were not looked up.
