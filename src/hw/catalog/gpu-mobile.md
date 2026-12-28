# gpu-mobile: phone GPUs (Arm Mali/Immortalis, Qualcomm Adreno, Samsung Xclipse, Imagination PowerVR)

Checked against the vendors' public documents on 2026-12-27.

## What they have in common
- Tile-based rendering (Arm Mali; PowerVR is tile-based deferred).
- The portable way to run compute is a Vulkan compute shader; limits vary a lot between drivers, so read them on
  the device (`Hardware`) and stay within the guaranteed minimums (see vulkan-compute) when you cannot.

## Arm Mali / Immortalis (Arm GPU Best Practices)
- "Use 64 as a baseline workgroup size." and "Use a multiple of 4 as a workgroup size."
- Subgroup sizes are 16 and smaller.
- "Do not cast between FP16 and FP32 too much."

## Qualcomm Adreno (OpenCL programming and optimization guide)
- "Use the 16-bit floating point format instead of the 32-bit floating point format."
- Avoid `size_t` in kernels.

## Samsung Xclipse
- Based on AMD RDNA (Exynos 2200: RDNA 2): see gpu-amd.

## Imagination PowerVR
- All generations use tile-based deferred rendering.

## Kernels
glsl_saxpy, glsl_dot_blocks (local_size_x = 64).

## Sources
- Arm GPU Best Practices Developer Guide: https://documentation-service.arm.com/static/67a62b17091bfc3e0a947695 (revision 3.4)
- Qualcomm Snapdragon OpenCL General Programming and Optimization (80-NB295-11): https://docs.qualcomm.com/bundle/publicresource/80-NB295-11_REV_C_Qualcomm_Snapdragon_Mobile_Platform_Opencl_General_Programming_and_Optimization.pdf
- Samsung Exynos 2200: https://semiconductor.samsung.com/processor/mobile-processor/exynos-2200/
- PowerVR architecture: https://docs.imgtec.com/starter-guides/powervr-architecture/html/topics/the-powervr-advantage.html

## Not verified
- Adreno's binning (tile) renderer on an official page that could be opened.
- The execution width of recent Mali generations beyond "subgroups of 16 and smaller".
- No kernel was run on a phone GPU.
