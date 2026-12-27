# Hardware: what the machine is and how to write code for each processor

The agent has one tool, `Hardware`, and the binary one command, `katana hardware`, for two things: reading the
hardware of the machine it runs on, and consulting notes and example kernels per processor architecture. It exists so
that the agent writes a SIMD loop, a threaded kernel or a compute shader for the processor that is actually there
instead of a generic one. Added 2026-12-27.

```
katana hardware                    # this machine and what it means for code
katana hardware list               # the notes and the kernels
katana hardware x86-intel          # one note
katana hardware arm_sve_dot        # one kernel, with its header
```

As a tool: `Hardware {}`, `Hardware {"action": "list"}`, `Hardware {"name": "gpu-nvidia"}`. It is read-only (allowed in
plan mode), is not declared in the system prompt and costs it 15 characters: `Hardware(...)` in the "more tools" line.
`KATANA_DISALLOWED_TOOLS=Hardware` removes it; `KATANA_HW_VULKAN=0` skips the Vulkan part of the detection.

## Detection (`src/hw/hwdetect.c`)

| What | Where it comes from |
|---|---|
| CPU vendor, model, family; SIMD extensions | x86: CPUID leaves 0, 1, 7 and 8000_000xh. An extension is listed as usable only when XCR0 (XGETBV) shows the operating system saves its state; otherwise it goes to a separate "present but not enabled" line. aarch64 (Linux): `getauxval(AT_HWCAP/AT_HWCAP2)`, `prctl(PR_SVE_GET_VL)`, `/proc/cpuinfo` for the core names |
| AMD generation | CPUID family and model, with the ranges the Linux kernel uses |
| Physical cores, threads, kinds of core | Linux sysfs: `topology/thread_siblings_list`, `cpu_capacity`, `cpufreq/cpuinfo_max_freq`, and `/sys/devices/cpu_core` and `cpu_atom` for Intel hybrid parts. Caches are read per kind of core |
| Caches | Linux sysfs `cache/index*`; without sysfs, CPUID leaf 4 (Intel) or 8000_001Dh (AMD) |
| Memory | `/proc/meminfo`, page size, transparent huge pages, NUMA nodes |
| GPUs | `/sys/class/drm` (vendor, driver), `/proc/driver/nvidia` (model name), and Vulkan for the kind, memory, compute limits, subgroup size and shader types |

The Vulkan part creates an instance and reads properties only (`vkGetPhysicalDevice*`): no logical device is created
and nothing is allocated on a card.

The report ends with "What this means for code": the SIMD tier and compiler target, whether 8-bit dot products have
one instruction, cache-blocking sizes, the cache line, SMT, NUMA, hybrid cores, and per GPU the language, the work
group size and the limits. Each sentence there is backed by a note of the catalog.

Outside Linux only the CPUID and Vulkan parts work (no kinds of core, no NUMA). The Windows and macOS paths were not
compiled.

## Notes per architecture (`src/hw/catalog/`)

`x86-intel`, `x86-amd`, `arm`, `riscv`, `other-cpus`, `gpu-nvidia`, `gpu-amd`, `gpu-intel`, `gpu-apple`, `gpu-mobile`,
`vulkan-compute`. Each has the execution model and SIMD, how to detect features, the memory hierarchy, pitfalls,
where the per-instruction costs are published, the kernels that apply, a **Sources** section with the vendor's
documents and a **Not verified** section.

Rule for these files: a statement goes in only after it was read in the vendor's own public documentation (or, for
operating-system interfaces, the Linux kernel documentation or source). What was looked for and not found is written
under "Not verified" instead of being stated. Latency tables are not copied: the notes say where they are.

## Example kernels (`src/hw/kernels/`)

| Kernel | What it shows | Checked on this machine (2026-12-27) |
|---|---|---|
| `x86_avx2_dot.c` | float dot product, AVX2 + FMA, two accumulators | compiled and run |
| `x86_avx512_dot.c` | the same with AVX-512 and a masked tail | compiled and run |
| `x86_avx512_vnni_dot.c` | u8 x s8 dot product with VPDPBUSD | compiled and run, exact result |
| `x86_amx_int8.c` | int8 matrix block in AMX tiles | compiled only; this CPU has no AMX |
| `arm_neon_dot.c` | float dot product, NEON | cross-compiled, run in emulation |
| `arm_neon_dotprod_i8.c` | s8 x s8 dot product with SDOT | cross-compiled, run in emulation, exact result |
| `arm_sve_dot.c` | length-agnostic float dot product, SVE | cross-compiled, run in emulation at 128, 256, 512 and 2048 bits |
| `riscv_rvv_dot.c` | length-agnostic float dot product, RVV 1.0 | compiled, run in emulation at VLEN 128, 256, 1024 |
| `cuda_saxpy_dot.cu` | saxpy and a block reduction in shared memory | not compiled by the vendor compiler, not run; device code parsed by another CUDA front end with stand-in declarations |
| `glsl_saxpy.comp`, `glsl_dot_blocks.comp` | saxpy; reduction with `shared` memory and `barrier()` | compiled to SPIR-V, run on a CPU Vulkan driver only |

Emulation checks correctness, not speed. No kernel was run on ARM, RISC-V or AMD hardware, and none on a GPU.

`sh tools/hwtest/run.sh` repeats all of this: it compiles with `nice -n 19`, runs what the host can run, and prints
`skip` with the reason for the rest. It never uses a graphics card (the shaders run only on a Vulkan device of type
CPU, and the harness refuses any other). `sh tools/tooltest/hardware.sh ./katana` tests the tool without a model.

## Adding a note or a kernel

Put the file in `src/hw/catalog/` (first line `# name: one-line summary`) or `src/hw/kernels/` (first comment line is
the summary; the header states the vendor source and what was verified; the test `main` goes under `#ifdef HW_TEST`),
add the kernel to `tools/hwtest/run.sh`, and build: `tools/genhw.sh`, called by `build.sh`, embeds both folders in the
binary as `src/hw/hwdata.inc`.
