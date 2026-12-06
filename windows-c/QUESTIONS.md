# QUESTIONS — MandelC

- **Why do CUDA and DirectX both fail when the saved GPU is the AMD iGPU?**
  — answered. No code change: with a named card both engines do exact-match.
  CUDA only enumerates NVIDIA devices, so `TryInitialize("AMD Radeon...")`
  correctly reports `CUDA device not found`; DirectX creates the device on
  the iGPU but `CreateSwapChainForHwnd` is denied (`E_ACCESSDENIED`) because
  the window lives on the NVIDIA-driven display (headless/cross-adapter
  swapchain). With `Auto`, CUDA picks the only CUDA device (the NVIDIA card)
  and DirectX uses the default hardware adapter, so both work — verified
  headless (`--diag-gpu`: Ready True on RTX 4070 SUPER). Fix from the UI:
  set the GPU dropdown to `Auto` (or the NVIDIA card) and re-select the
  CUDA/DirectX radio; the working choice is saved on close.

- **Can the program be optimized further?** — answered. The core escape loops
  (CPU AVX512/AVX2, CUDA 2D PTX with FMA and autotuned blocks, DirectX HLSL
  fullscreen triangle with offscreen event-query ring, 4096-entry LUT, on-chip
  SSAA, cardioid/bulb early-out) are already near the hardware ceiling for a
  direct per-pixel escape-time renderer, as confirmed by Nsight Systems and A/B
  profiling. Remaining opportunities fall into three tiers:
  1. **Zero-copy & buffer reuse in I/O paths (low effort, high payoff on
     export/video/interactive transfers):**
     - `GpuMandelbrot.RenderTile`: copy device pixels directly into
       `BitmapData.Scan0` (`cuMemcpyDtoH_v2(data.Scan0, _dPixels, ...)`)
       instead of staging through `int[] _renderPixels` + `Marshal.Copy`.
     - `DxMandelbrot.ReadTextureToBitmap` & `RenderPreviewToBitmap`: copy rows
       directly from `mapped.DataPointer` to `data.Scan0` (no `byte[]` bounce
       buffer), and cache/reuse the offscreen render target + staging texture
       across tiles and video frames instead of recreating D3D11 textures per
       call.
     - `ZoomVideoForm`: pipe raw BGRA frames directly to `ffmpeg`'s stdin
       (`-f rawvideo -pix_fmt bgra`) instead of encoding/decoding hundreds of
       temporary PNG files on disk, and reuse a single `Bitmap` buffer across
       frames.
     - `ExportForm`: reuse a single `512x512` tile `Bitmap` across the tile
       loop instead of allocating one per tile.
  2. **Algorithmic interior shortcuts (medium effort, large payoff on heavy
     interior scenes and Julia sets):**
     - **Periodicity checking (Brent's cycle detection):** detects trapped
       orbits in higher-period bulbs and Julia set interiors (where the
       cardioid/period-2 test does not apply) in tens of iterations instead of
       running up to `maxIter` (50,000).
     - **CPU benchmark loop mask cleanup:** in `BenchmarkBlock*`, replace
       `ConditionalSelect(escaped, Zero, alive)` with `AndNot(alive, escaped)`
       so `alive` stays 0 permanently after escape without needing the four
       per-iteration `ConditionalSelect` freezes on `zx/zy/zx2/zy2` (which are
       only needed when computing smooth coloring).
  3. **Deep-zoom / GeForce FP64 bypass (high effort, architectural change):**
     - **Double-float (`df64` / `float2`) emulation on GPU** or **perturbation
       theory**: consumer GeForce cards throttle hardware FP64 to 1/64 of FP32
       throughput (~6.7 vs ~310 MPixel/s on the 5070 Ti). Emulating ~48-bit
       precision with pairs of `float` (or computing deltas around one CPU
       reference orbit) runs on the fast FP32 units (~6–8x faster than native
       FP64 on GeForce) and unlocks deep zoom on DirectX as well.

- **Is pushing the same as publishing?** — answered. No. Pushing uploads
  the git commits (source code) to GitHub: anyone cloning gets the new
  code, but there is nothing ready to run. Publishing means building the
  self-contained exe, attaching it to the GitHub Release of the current
  version, and pointing the README download section at it — that is what
  end users download. This is why the repo can be ahead (pushed)
  while the latest release asset is still the previous version.

- **What the .pdb file is for** — answered. `.pdb` (program database) holds
  the debug symbols: the mapping from compiled code back to source files,
  line numbers, and symbol names. The program runs fine without it, but with
  `published\MandelbrotViewer.pdb` next to the exe, exception stack traces
  and crash reports include exact source lines instead of bare offsets —
  which is why it ships alongside the release exe (60 KB) while the
  installer excludes it (`Excludes: "*.pdb"`).

- **Difference between intent and specification** — answered. The intent is
  the *why*: the goal or problem behind a request (e.g. "I want to know the
  program really uses AVX512"). The specification is the *what*: the precise,
  verifiable description of behavior that fulfills it (e.g. "`Mandelbrot.cs`
  exposes `CpuSimdLabel`; the status bar shows `CPU-double AVX512`"). Intent
  guides decisions, specification binds the implementation — this is why
  `SPECS.md` records contracts and acceptance criteria, not motivations.

- **How AVX512 helps CPU-double** — answered. Each AVX512 instruction
  processes 8 doubles at once vs 4 with AVX2 (256-bit), so the escape loop
  (`EscapeBlockDouble512`, `Mandelbrot.cs`) retires twice the flops per
  instruction. The loop is compute-bound at deep zoom (10915 iterations of
  multiply/add/compare in registers, negligible memory traffic), and Zen5
  executes 512-bit ops at full rate with no downclocking (unlike Intel
  client chips), so wider lanes translate almost directly into throughput.
  Measured +42% (9.7 → 13.8 MPixel/s), not +100%, because a lane block
  finishes when its slowest lane escapes (wider blocks waste more work on
  mixed rows — divergence), and the scalar sections are unchanged
  (cardioid/bulb test, coordinate setup, smooth-coloring log/pow + LUT,
  pixel averaging, bitmap writes, thread scheduling).

Generic questions and answers that do not concern the program source.
Moved out of `TODO.md` so the todo stays strictly about the program.
Program-related analysis (AA dithering, ILGPU vs DirectX, Radeon bench,
zone constants) stays in `TODO.md` with its verdicts in `SPECS.md`.

- **What SMs and warps are** — answered. SM (Streaming Multiprocessor) is the
  GPU's compute unit (the 5070 Ti has 70, each with 128 CUDA cores, scheduler,
  registers and L1); a warp is the indivisible crew of 32 threads that always
  executes the same instruction in lock-step. Slowest thread of each warp sets
  the warp cost (divergence); each SM hosts a limited number of resident warps,
  so a frame runs in successive waves.

- **How the benchmark splits across the 5070 Ti compute units** — answered.
  One frame is 960x540 = 518,400 independent samples (one thread / pixel-shader
  invocation each), i.e. 16,200 warps of 32 over 70 SMs (~5 waves per SM).
  Tensor cores, RT cores and ROPs stay idle; FP64 units stay idle in 32-bit
  mode, which is why the 64-bit kernel measures ~41x less. The test is pure
  ALU and compute-bound; memory traffic is negligible.

- **Theoretical performance comparison RTX 4070 SUPER vs RTX 5070 Ti** —
  answered (tensor, memory, FP32/FP64). Note only; the full text was removed
  from `SPECS.md` in v2.5.23.

- **ffmpeg 7.1 installation in %USERPROFILE%\ffmpeg + user PATH** —
  done (via imageio-ffmpeg/PyPI, gyan.dev was at 100 KB/s). Environment setup
  for the zoom-video MP4 export, no source change.

- **Safe updates audit (SDK/runtime/NuGet)** — done, all already at latest
  stable, no changes.

- **Explain how to launch the app** — answered (published exe in `published/`
  or `dotnet run`; see README).

- **Clarify if AGENTS.md is read on empty session** — answered.

- **Generic questions in .md files not about the program source** — answered;
  this move itself (generic entries collected here).

- **What PTX is** — answered. PTX (Parallel Thread Execution) is NVIDIA's
  virtual GPU assembly: an intermediate, forward-compatible instruction set
  between CUDA C++ (`.cu`) and the real per-architecture machine code (SASS).
  The chain is `.cu` → PTX (via `nvcc` or NVRTC, sharing the same backend)
  → SASS (via the driver's JIT compiler at module load, cached on disk).
  One PTX file runs on every GPU because the driver translates it for the
  actual chip (sm_89, sm_120, ...); SASS would need one binary per chip.
  Think of it as the GPU equivalent of .NET IL or Java bytecode. This app
  embeds one `compute_75` PTX (`Cuda/mandelbrot.ptx`, built from
  `Cuda/mandelbrot.cu`) and loads it with `cuModuleLoadDataEx`; it is
  compiled with `--fmad=false` so the rational arithmetic matches the CPU
  bit for bit.

- **What --fmad=false means** — answered. FMA (fused multiply-add) is one
  GPU instruction computing `a*b+c` with a single rounding instead of two
  (round after mul, round after add). With fusion on (`nvcc` default, and our
  first PTX), the compiler silently merges separate `*` and `+` operations
  of the escape loop (e.g. `2*zx*zy+ccy`) into FMAs: faster (one instruction
  instead of two) and in isolation more accurate, but bit-different from the
  CPU, where the .NET JIT evaluates mul and add separately. `--fmad=false`
  forbids that contraction, so every GPU operation rounds exactly like its
  CPU counterpart and the render comes out pixel-identical (verified: 0 diffs
  on all scenes). Measured cost on the double-precision kernel: ~13%
  throughput (6.7 → 5.8 MPixel/s on the 5070 Ti); the float kernel still
  gained from the explicit block tuning.   Deliberate trade: identity with the
  CPU over raw speed, same guarantee as the CPU SIMD path (v2.19.4).
  Measured per-precision cost on the 5070 Ti (same PTX, flag on/off):
  32-bit 295 → 291.3 MPixel/s (−1.3%), 64-bit 6.7 → 5.8 (−13%).
  So the flag does affect 32-bit, but barely; the double loop pays most.
  Decision v2.22.2: FMA enabled on both precisions (user choice, speed over
  bit-identity). Measured vs-CPU pixel difference with FMA on: ≤0.7% of
  pixels on all scenes except 32-bit deep zoom, where chaos amplification
  reaches ~12% sparse flips; official history bars remeasured accordingly
  (5070 Ti 293.7/6.7, 4070 SUPER 246.2/5.3).

- **Where the blocks/warps split is in the program** — answered: nowhere, it
  is implicit. Our code only decides the thread count (one per sample); the
  blocks/warps slicing is done by the ILGPU runtime (CUDA) and by the
  D3D11 driver + rasterizer (DirectX). CUDA: `LoadAutoGroupedStreamKernel`
  in `GpuMandelbrot.cs` ("auto grouped" = ILGPU picks the block size),
  launched with `count = W*H` threads, one `Index1D` per sample. DirectX:
  `Draw(3, 0)` of the fullscreen triangle in `DxMandelbrot.cs` generates one
  pixel-shader invocation per pixel; the hardware groups them into
  32-thread warps. The only parallelism knobs we control are the frame-level
  queue depths (CUDA adaptive batch, DirectX in-flight ring), not the
  intra-frame blocks/warps.

- **Why CUDA benchmarks slower than DirectX despite full optimization control** —
  answered. The gap is small, not a missing optimization: on the history bars
  (best of 3, Release) CUDA 32-bit scores 301.7 vs DirectX 322.4 MPixel/s on
  the 5070 Ti (~7%) and 247.1 vs 262.4 on the 4070 SUPER (~6%);
  `BenchmarkForm.cs` notes both kernels run the identical incremental-squares
  loop, so it is a fair engine-to-engine comparison. ILGPU was already ruled
  out as the cause: v2.22.0 replaced it with native PTX (`Cuda/mandelbrot.cu`
  via `nvcc`, driven through `CudaNative.cs`) and throughput was a wash
  (+4% float / −13% double from the `--fmad=false` identity trade, later
  recovered by re-enabling FMA in v2.22.2). Remaining structural causes, all
  visible in the sources: (1) per-thread index math — every CUDA bench thread
  pays an integer `idx % W` / `idx / W` division (`mandelbrot.cu`,
  `FloatBenchKernel`/`DoubleBenchKernel`), while the HLSL bench shader gets
  its coordinates free from the rasterizer (`SV_Position` in `BenchPS`,
  `DxMandelbrot.cs`); (2) submit path — DirectX sets pipeline state once and
  then issues only `Draw + End(query)` per frame with a deep (up to 256)
  in-flight ring (`RunBenchmarkFramesOffscreen`), while CUDA pays a
  managed-to-native `cuLaunchKernel` per launch plus param packing and
  `Synchronize` per batch (`GpuMandelbrot.cs`, `BenchmarkGpuCore`); (3) the
  graphics pipeline (fullscreen triangle, quad grouping, ROP render-target
  write) is the most game-tuned path in the driver, vs a 1D compute dispatch
  with global-memory writes. Practical consequence: DirectX wins interactive
  float rendering, but it is float-only (`SPECS.md`), so deep zoom has no
  DirectX equivalent and needs CUDA double (6.7 MPixel/s on the 5070 Ti).
  Follow-up (v2.22.5): the 2D-grid bench layout closed part of it
  (5070 Ti 301.7 → 310.7, 4070 SUPER 247.1 → 250.1); Nsight Systems then
  showed kernel time == wall time, ptxas no spills, and identical SM clocks
  under both engines, so the remainder is backend codegen/divergence
  handling inside NVIDIA's own compilers, not host overhead. Rejected by A/B:
  4x unroll (−3.5%), half-pixel sampling (−1.2%), HLSL-style loop (+0.5%),
  `--use_fast_math` (−0.4%).
  Render follow-up (v2.22.6): end-to-end float rendering needs no catch-up —
  CUDA is at or above DirectX on every measured scene (fullset, AA4, deep,
  Julia, 1080p, 1080p AA4); render kernels moved to the same 2D grid,
  bit-identical. Double render stays FP64-hardware-bound on GeForce
  (deep 960x540: CUDA ~79 ms vs CPU ~57 ms).

- **What would change in SPEC_FOR_LLM_PLATFORM_AGNOSTIC.md if the replica
  also targeted Linux?** — answered. Nothing in the core contracts: §2
  (math), §3 (CPU) and §4 (GPU engine as API-agnostic interface) are
  technology-free by design, so the same contract applies on Linux
  (implement the GPU side with the host API, e.g. Vulkan or NVIDIA CUDA).
  The document would need these small edits: (1) §1.1/intro and the §8
  checklist: "Windows and macOS" → add Linux; (2) §1.2 tech stack: add the
  Linux .NET 8 desktop UI option and `linux-x64` packaging (§1.4 too);
  (3) §7.1 heading and the §5.9/§7.2/checklist references:
  `%APPDATA%\MandelbrotViewer\` is Windows-specific — restate as "the
  per-app user-data directory" (`~/.config/MandelbrotViewer` on Linux/XDG,
  `~/Library/Application Support/MandelbrotViewer` on macOS); (4) add a note
  that `System.Drawing.Common` (LockBits/`Format32bppArgb`) is Windows-only
  on .NET 8, so the "Bitmap" in the contracts must be read as an abstract
  32-bit ARGB pixel buffer the UI toolkit draws — the largest code-level
  consequence; (5) optionally note that the §4.7 "swapchain or equivalent"
  maps to X11/Wayland presentation (or frame copy into the toolkit) on
  Linux. No math, constants, or GPU contract changes.

- **Why does windows-c 7.6.0 not port the linux-c symmetry shortcut, fast
  t^0.35 and PGO?** — answered. No behavior gap: the three 7.6.0 items are
  platform-internal optimizations with identical output.
  (1) Symmetry (render top half, mirror when centered on the real axis) is
  exact only on linux-c's pixel-centered grid; on the SPEC §2.2 edge grid
  (`origin + gb*pixelSize`, integer `gb`) the mirrored rows are off by one
  subsample step (row `j` vs mirror row: `{sy}` vs `{k-sy'}` = `{0..k-1}`
  vs `{1..k}`), so a row mirror here would NOT be pixel-identical.
  Re-gridding to centered pixels would change every rendered pixel vs the
  CPU-double reference — rejected. (2) Fast `t^0.35` via log2/exp2 is
  pointless here: the power runs once per `(palette, maxIter)` LUT build
  (4096 entries), never per pixel. (3) PGO has no C# equivalent step:
  .NET already ships tiered JIT; no `make pgo` counterpart is kept.
  All user-visible 7.6.0 intents (wallpaper-size export with progress +
  cancel, centered dialogs, AA text, zoom video, menu parity) were already
  present, so 7.6.0 is stamped on equal intents.

- **Which windows-c deviations from SPEC §5–§8 are accepted (not bugs)?** — answered. Structural: separate CUDA/DirectX engine radios (SPEC §5.2 allows several GPU backends), Engine setting `Cpu|Cuda|DirectX` (default `Cuda`), per-backend CLI flags (`--bench-cuda/--bench-dx/--diag-dx`), log sections `DirectX (D3D11)` + `CUDA (native)` instead of one `GPU engine` section. Minor: benchmark info tail always says `(DirectX offscreen, no Present)`; chart left margin 168 (fits AVX512 bar labels) with 3 gridlines; non-DirectX result detail omits the `(fps frame/s)` parenthetical; video-blocked and back-to-set texts carry an extra clause; export/video offer `64-bit (slow)`; save dialogs default to `favorite.json`/`benchmark.csv` for favorites/CSV (SPEC only pins `zone.json`). None change the rendered math or the file schemas.
