# gpu-apple: Apple silicon GPUs (Metal, unified memory, thread groups)

Checked against Apple's developer documentation on 2026-12-27. Nothing here was compiled or run: this project has
no Metal code and no Apple machine was available.

## Execution model
- Apple GPUs render with tile-based deferred rendering (TBDR).
- Unified memory: CPU and GPU share system memory. A resource with `MTLStorageMode.shared` is accessible to both.
- Compute: an `MTLComputePipelineState`; `threadExecutionWidth` is the number of threads the GPU executes at once
  (make the thread group width a multiple of it) and `maxTotalThreadsPerThreadgroup` is the limit of a group.
- Kernels are written in the Metal Shading Language, based on C++ (C++17 from Metal 4, C++14 before), as functions
  with the `kernel` or `[[kernel]]` attribute returning void.

## Sources
- https://developer.apple.com/documentation/metal/tailor-your-apps-for-apple-gpus-and-tile-based-deferred-rendering
- https://developer.apple.com/documentation/metal/choosing-a-resource-storage-mode-for-apple-gpus
- https://developer.apple.com/documentation/metal/mtlcomputepipelinestate
- Metal Shading Language Specification: https://developer.apple.com/metal/Metal-Shading-Language-Specification.pdf

## Not verified
- Everything about performance. No Metal kernel example is provided.
