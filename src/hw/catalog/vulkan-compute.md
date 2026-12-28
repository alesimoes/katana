# vulkan-compute: GLSL compute shaders on any GPU (work groups, guaranteed limits, subgroups)

Checked against the Vulkan and GLSL specifications on 2026-12-27.

## Model
- `layout(local_size_x = X, local_size_y = Y, local_size_z = Z) in;` fixes the work group size. `vkCmdDispatch`
  gives the number of groups. Built-ins: `gl_GlobalInvocationID`, `gl_LocalInvocationID`, `gl_WorkGroupID`,
  `gl_NumWorkGroups`.
- `shared` variables are shared by the invocations of one work group; `barrier()` synchronises them.
- Data: `layout(std430, set = S, binding = B) buffer Name { float x[]; };`. Small parameters: push constants.
- The group count is rounded up, so guard with `if (i < n)`.

## Limits every Vulkan device guarantees (core minimums)
- Work group size up to (128, 128, 64), and at most 128 invocations per group.
- Work group count up to 65535 per dimension.
- `shared` memory 16384 bytes per group. Push constants 128 bytes. One storage buffer binding up to 2^27 bytes.
- Vulkan 1.4 raises the invocations to 256, the size to (256, 256, 64) and push constants to 256 bytes.
- A real device usually allows more: `Hardware` prints the limits of this machine.

## Subgroups (Vulkan 1.1)
- A subgroup is the set of invocations that run together (the warp, wavefront or SIMD width). `subgroupSize` is a
  power of two, at most 128. Make local_size a multiple of it. `GL_KHR_shader_subgroup_arithmetic` gives
  `subgroupAdd` and similar reductions; VK_EXT_subgroup_size_control lets the size vary or be required.

## Device kinds and vendors
- `VkPhysicalDeviceProperties.deviceType`: integrated GPU, discrete GPU, virtual GPU, CPU, other.
- Memory heaps with `VK_MEMORY_HEAP_DEVICE_LOCAL_BIT` are the device's own memory.
- `vendorID`: 0x10DE NVIDIA, 0x1002 AMD, 0x8086 Intel, 0x13B5 Arm, 0x5143 Qualcomm, 0x1010 Imagination, 0x106B Apple.

## Pitfalls
- `barrier()` must be reached by every invocation of the group: not inside a branch that depends on the invocation.
- GLSL has no atomic add for floats: reduce inside the group and write one partial per group.
- float16 and int8 in shaders are optional features: check before using them.

## Kernels
glsl_saxpy, glsl_dot_blocks.

## Sources
- Vulkan specification, Limits: https://docs.vulkan.org/spec/latest/chapters/limits.html
- GLSL 4.60: https://registry.khronos.org/OpenGL/specs/gl/GLSLangSpec.4.60.html
- Subgroups: https://registry.khronos.org/vulkan/specs/latest/man/html/VkPhysicalDeviceSubgroupProperties.html and https://github.com/KhronosGroup/GLSL/blob/main/extensions/khr/GL_KHR_shader_subgroup.txt
- Vendor IDs: Khronos Vulkan tutorial pages on docs.vulkan.org (not normative text).

## Not verified
- The two shaders were compiled to SPIR-V and run only on a CPU Vulkan driver; never on a GPU.
