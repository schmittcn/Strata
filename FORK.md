# FORK.md: notes for anyone (human or LLM) merging or maintaining this fork

This is `schmittcn/Strata`, a personal fork of `Niko1221/Strata` for one machine: an RX 6900 XT (gfx1030, 16 GB) with
a Ryzen 9 5950X on Linux, using ROCm. Upstream's own docs (`AGENTS.md`, `docs/`) still apply; this file only adds
what is different here. It exists only in the fork. Never send it upstream, and never edit `AGENTS.md` for fork
matters (upstream rewrites it every release).

## Branches

- `upstream/main` is the source of truth. `local` is the fork's work branch: upstream plus the patches below.
- **Update by merging:** `git merge upstream/main` into `local`. Never rebase `local` and never force-push it.
- Every patch has its own branch:
  - `pr/<name>` for patches offered upstream, branched from `upstream/main` with only their own commits;
  - `fork/<name>` for patches that stay in the fork.
  Each is merged into `local` with `--no-ff` ("Merge pr/<name> (...) into local").
- When upstream merges a `pr/` branch, there is nothing to undo: the next upstream merge brings the same change in.
  Then delete the branch and its entry below.

## Rules for fork patches

- **Keep them small and modular.** New code goes in a new file. The upstream file gets only a short hook (an include,
  a member, one call) behind a `STRATA_*` env switch that is off by default, so upstream changes near the hook rarely
  conflict.
- **A patch must pay off.** It needs an interleaved A/B on the same binary that beats noise, with identical greedy
  output, and it must also win under `strata bench run` standard-v1 (thinking on), not only in a narrow test. Small wins inside busy upstream files are not worth carrying.
- **Files to avoid:** `terminal/data/settings-register.json` (rewritten upstream almost daily),
  `engine/src/program/generate.cpp` (66 upstream commits in 30 days) and `AGENTS.md`. `pr/` branches still need
  their register entry, because upstream's check runs in its CI; `fork/` branches leave the register alone (the
  fork's update path does not run the check).
- Live tuning (flags, `--expert-vram`, which binary a model uses) is not in git. It lives in
  `~/.config/strata/patches.json` and is applied with `strata-switch apply`.

## What the fork carries (2026-12-04, on upstream 0.2.26 / 067c61cde)

| Patch | Branch / commit | Status | Recheck after an upstream merge |
|---|---|---|---|
| `--kv fp8` decode attention per KV-head group (`k_attn_part8g`) | `pr/q36-attn8-gqa` | upstream PR #7397, open | Ornith 40K decode |
| strata-inkling on RDNA2: rocBLAS prompt route, tiled attention, KV splits | `pr/ink-rdna2-prompt` | upstream PR #7335, open | Inkling prompt tok/s |
| int8 expert kernels: IQ4_XS as a down format | - | IN UPSTREAM since v0.2.37 (#8738, replaces our #6197). Fork copy dropped in merge a053a98dd | - |
| int8 expert kernels: Q4_K as a down format | - | IN UPSTREAM since v0.2.37 (our #7617). Fork copy dropped in merge a053a98dd. q4_lite builds still gate it behind `q4_opt_lossy()`, so the `STRATA_Q4_OPT=1` hook stays | - |
| q36 slot rebalance fairness: the start layer rotates, every layer decays, `STRATA_Q36_FAIR_SWAPS=N` swaps per 32 positions (off when unset). Ornith standard-v1: VRAM hit 41.0% -> 50.6%, decode +10%, TTFT +0.09 s (`strata-bench/2026-12-01-ornith-fair-swaps/RESULT.md`) | `fork/q36-fair-swaps` | fork-only, live since 2026-12-01 (`ornith-*`: 32). Same idea sits in open upstream PRs #3641 (only with `--kv f16`) and #3906 (stack, unreviewed). Async post-prompt swaps tried and rejected (TTFT unchanged, decode -1.5%) | After an upstream merge: does upstream `rebalance()` still stop at the first layers? If fixed upstream, drop the branch. **Tied to the MMQ build:** on a build that reads prompts through the hybrid rows (stock main with Q4_K_M), it costs repeated prompts −42% (4K) / −17% (16K) for +6% decode (`strata-bench/2026-12-01-pr-fair-swaps-clean/RESULT.md`). If the MMQ revert is dropped, remove the env from `patches.json` or re-measure first. Live Ornith Q4_K_M (gets the env via `ornith-*`): +5% decode, prompt 4K −5%, TTFT +0.1 s (`strata-bench/2026-12-01-ornith-q4km-fair-live/RESULT.md`) |
| llama.cpp MMQ build path (reverts upstream's removal, #6269; about 30K lines of vendored `ggml-cuda`) | `5476349c4`, `3f2318154` | fork-only: Ornith prompt +40% (Ornith only since 2026-12-13; Qwen4 UD builds without it). 2026-12-13 recheck on Ornith IQ4_XS: without MMQ prompt −44% 4K / −36% 16K, decode −3%, fair swaps not the cause → keep (`strata-bench/2026-12-13-ornith-mmq-drop/RESULT.md`). 2026-12-21: local + #9674 (dense int8, MMQ off) vs live MMQ: prompt −11% / −8%, decode ±2% → keep (`strata-bench/2026-12-21-ornith-di8-vs-mmq/RESULT.md`). **The largest maintenance cost.** | Every release: does stock's prompt path match the MMQ build on Ornith? If yes, drop the revert |
| NemoChonk on RDNA2: #10444's sdot4 grouped prefill experts + S8_K trunk GEMM + slab readahead (JustNoLimit's PR, closed upstream; re-applied on v0.2.36 as hooks ahead of upstream's RDNA2 branches; arch table = upstream's) | `fork/ncx-rdna2-10444-v0236` (4fa2dbcc0, merged 783bdc16e); old 0.2.35 branch `fork/ncx-rdna2-10444` | Upstream closed #10444 2026-12-20 and shipped its own fdot2 path in v0.2.36: on this card −15% / −21% prompt (4K / 16K) vs #10444, sdot4 opt-in (`NCX_R2_SDOT4=1`) another −3% (`strata-bench/2026-12-21-ncx-v0236`). Live 2026-12-21: vs stock v0.2.36 prompt 1039-1045 vs 809-810 (4K), 956-962 vs 761-762 (16K), decode equal, sanity 12/12 (`strata-bench/2026-12-21-ncx-v0236-10444`). Off switches: `NCX_NO_R2=1` (experts → upstream fdot2), `NCX_R2_GEMM=0` (trunk → upstream fdot2). Upstream prints "RDNA2 fdot2" before the hook; the real path is the `(#10444, ...)` line. The fused-activation trunk GEMMs stay on upstream fdot2 (no #10444 variant) | After each merge: does stock's RDNA2 prompt match? If yes, drop. Conflicts expected in `ncx_expert_grouped.inc` / `ncx_hip_gemm.cuh` |
| `tools/local/strata-switch` and local setup fixes | various | fork-only tooling | - |

## Upstream issues we filed that affect this setup

| Issue | What it means here | When it is fixed |
|---|---|---|
| [#7430](https://github.com/Niko1221/Strata/issues/7430): Inkling's thinking-budget wrap-up pass is counted as prompt time; with DFlash 2 the wrap-up sometimes re-reads all the thinking | Inkling's prompt tok/s in `strata bench run` (prompt-4k especially) swings by up to ~13% between identical runs. Compare Inkling runs by time to first token or 16K prompt figures, not prompt-4k. With `drafting: dflash2` (the live setting), a reply that hits the budget can pause ~0.7 s mid-answer while the thinking is re-read. | Nothing to undo in the fork (no workaround is carried). After the upstream merge, rerun the Inkling standard-v1 pairs: prompt-4k should stop swinging. |

## Parked experiments (measured, kept on a branch, not merged)

- `--draft-vocab` for Q6_K heads: branch `exp/q36-draft-vocab-any`, commit `45bba340b` (about 8 lines in `head_draft`,
  `engine/src/qwen35/q36_engine.cu`). Upstream's subset ran only on Q8_0 heads, so on both Ornith files (Q6_K
  `output.weight`) `--draft-vocab` / `STRATA_Q36_DRAFT_VOCAB` did nothing. With the branch and 65536: standard-v1 decode
  +2.0% on official Q4_K_M, +1.4% on IQ4_XS, prompt/sanity/VRAM unchanged
  (`strata-bench/2026-12-01-ornith-draft-vocab{,-iq4}/RESULT.md`). Parked 2026-12-01: real but too small to carry. To pick it up, merge
  the branch into `local` and set the env in `patches.json`. Or offer it upstream as `pr/`, after a clean main+patch A/B on Q4_K_M.

- Seeded q36 slots: branch `exp/q36-seed-profile` (0b7af6d82, d4702bd34; new header `q36_seed_profile.cuh` + 2 hooks).
  `STRATA_Q36_ROUTE_TOTALS=<path>` writes undecayed routing counts as STRP, `STRATA_Q36_SEED_PROFILE=<strp>` fills card-0
  slots from it (upstream's `--expert-profile` only feeds the --peer-device tier). Ornith ev 9.0, profile from the hard set,
  standard-v1: no gain (hit 64.1 vs 64.7%, decode within noise): fair swaps converge within the first requests
  (`strata-bench/2026-12-05-ornith-hillclimb/PLAN.md`). Parked 2026-12-05.

- RDNA2 leap (Stickman803, #8206): branch `exp/rdna2-leap` = their `rdna2-leap` 8f424051f unchanged (on upstream main
  7db50583b, 170 commits behind a88dd1868: merging main into it conflicts in 6 files, ~200 lines, generate.cpp 93; hand-written gfx1030-1032 prompt kernels behind `STRATA_RG`, plus `STRATA_Q4_OPT=1` opening q4_opt on any
  HIP card). Qwen4 UD-IQ4_XS with `STRATA_Q4_OPT=1 STRATA_RG=15`: prompt 2797 / 2880 tok/s at 8K / 25K vs stock 1195 / 1294,
  decode equal, KL vs stock 0.013, 7 sampled hard-set pairs 19.6 vs live fork 20.0 (`strata-bench/2026-12-14-rdna2-leap-*`).
  Qwen4 engine only (`prefill.cpp`, `qsa_prompt_attn.cu`, `native_expert_i8`); not merged into `local`. Built from the
  worktree `~/LLM/Strata-leap` (`build-q4gguf`).

## Dropped patches

- `STRATA_Q36_ROUTE_SIDE` (hybrid MoE routing copies on a side stream; branch deleted; the code is commit
  `a379113d0` in `local`'s history). Removed 2026-11-28. It won a narrow A/B (400-token story, temperature 0.6, thinking off: Ornith
  +4%), but lost under `strata bench run` standard-v1 (thinking on, temperature 1.0, 4K/16K prompts): Ornith
  −1.0..−1.5% in 2 interleaved pairs, and Qwen3.6 UD-Q4_K_XL −2.3%. The hop between HIP streams costs ~20 µs on
  whichever side takes it. Data: `strata-bench/2026-11-28-ornith-routeside-std/`, `strata-bench/q36-route-side-stock/`.
  **Lesson: accept a speed patch only after standard-v1, interleaved, on the real config.**

NemoChonk binary: built from `local` in `build-nemochonk-hip/` (target `ncx`, -DNC_HIP_ARCH=gfx1030), copied to `terminal/engine/strata-nemochonk`; backups `.bak-20261221-0237` (before the v0.2.37 merge), `.bak-20261221-stock0236` (stock v0.2.36), `.bak-20261221-pr10444` (0.2.35 + #10444), `.bak-20261220` (stock 0.2.35). **Binary-swap A/Bs: stop the engine before `cp`** (a running exe gives "Text file busy" and the old binary keeps running), and check `/proc/PID/exe`.

Last recheck after an upstream merge: 2026-12-21 late, upstream 7c98495a3 (v0.2.37, 6 commits, one 796-file squash; `engine/src/qwen35`, `inkling2`, `nemochonk` unchanged, shared core / prefill / kernels changed): conflicts in the i8 down gates (upstream's version taken), CMakeLists.txt and OLDER_GPUS.md (MMQ revert kept) → local a053a98dd; four binaries live, `.bak-20261221-0237` = before. Balanced greedy identical, decode +6 to +18%; NemoChonk greedy identical, decode equal; Qwen4 UD and Inkling decode equal, greedy not run-to-run stable (as before). Ornith IQ4_XS: greedy text changed (32e7c152 → 2d74ad39, stable on both sides, cause in shared code not found); its −4% decode figure is mostly fewer accepted drafts on the different text (109/290 → 99/300): time per pass +1.5% / −0.9%, slots equal (128). **New upstream gfx103x defaults now act on both Qwen4 profiles** (`gfx103_extra.hpp`: 26 'exact' + 2 'fast' switches; off: `STRATA_GFX103_DEFAULTS=0` / `STRATA_GFX103_FAST_DEFAULTS=0`). `Q8_PACKED` + `Q6_PACKED` cost expert slots: UD 6470 → 5869 (packed copies 908 MiB), Balanced 4621 → 4535. 2026-12-22 on UD: prompt +4-6% vs before the merge, KL within noise; `STRATA_Q8_PACKED=0` + `STRATA_Q6_PACKED=0` LIVE in `qwen4-ud-iq4_xs` and `qwen4-balanced` (6470 slots again, decode +5-7% at 25K / 64K; `strata-bench/2026-12-22-v0237-checks/RESULT.md`). A sync flood hit the same run during Ornith. **Prompt speed NOT measured on any model.** (`strata-bench/2026-12-21-upstream-0237/`). Before that: 2026-12-21, upstream 69332f62e (v0.2.36.1, 76 commits: NemoChonk only (RDNA2 fdot2 trunk + grouped prefill, new planner, SYCL/Metal, DMTP-5 for NemoChonk), engine version line 0.1.85 → 0.1.88; q36, inkling2 and main-engine HIP source unchanged): our #10444 merge reverted, then merged clean → local 6bb1eaeed; #10444 re-applied on top (above). Ornith, Inkling and Qwen4 binaries not rebuilt (no source change). Before that: 2026-12-20, upstream 1503ce9f3 (842 commits, 608 non-merge: 0.2.34 + 0.2.35; NemoChonk engine (new model, HIP build in engine/src/nemochonk/hip), strata-q4-lite removed, AMD Qwen4 main-route fixes #10187 (Q4S page-locked tier on HIP), #10214 (STRATA_SPEC_COST=1 on RDNA2), #10217 (auto streamed K/V), gfx103x graph-segment switch in serve; q36 and inkling2 HIP source unchanged): merged clean → local cc7aaaf76; #9647 still open, hook stays; Ornith greedy identical, decode equal; Inkling decode equal; Qwen4 UD decode ~+3% (greedy drifts run to run, known); Balanced greedy identical but decode −14.5% → STRATA_Q4S_PCIE_TIER=0 (above); three binaries now (q4-lite gone), `.bak-20261220` = before (`strata-bench/2026-12-20-upstream-1503/`). Before that: 2026-12-16, upstream 4f07a6b18 (316 commits: 0.2.32 + 0.2.33, AMD one engine (gfx103x Qwen4 .strata tiers on the main engine by default; Balanced not moved, user decision), batched verify router default on HIP, no --kv-grow on hip main route, R9700/RTX 30/WMMA/Mac/SYCL): merged clean → local 6891eed32; #9647 still open, hook stays; Ornith/Balanced/Qwen4 UD greedy identical, Ornith/Balanced/Inkling decode equal, Qwen4 UD short decode +5%, 25K prompt +2%; all four live, `.bak-20261216` = before (`strata-bench/2026-12-16-upstream-4f07/RESULT.md`). Before that: 2026-12-15, upstream a88dd1868 (145 commits: 0.2.31, #9688 RDNA2 decode preset default on gfx103x (main engine only, q36 reads none of its switches), #9510 wave32 IQ2/IQ3 default on gfx1030-1032, shared KV pool, DFlash2, CUDA/Metal): merged clean → local ed2514e06; #9647 not fixed (q4_opt.hpp unchanged), hook stays; Ornith and Balanced greedy identical, decode equal; Inkling decode equal (greedy not run-to-run stable, as before); Qwen4 UD greedy identical under the locked protocol (18/18, preset on and off), prompt equal, decode +4.5% 8K / +5.5% 25K from the preset; all four live, `.bak-20261215` = before (`strata-bench/2026-12-15-upstream-a88d/RESULT.md`). Before that: 2026-12-12, upstream 68d642db5 (25 commits, 0.2.30: .strata v3, serve route rule, SYCL, packaging; engine only the 0.1.79 version line): merged clean → local 92db854ea; Inkling and q4-lite binaries byte-identical, Ornith greedy identical, Qwen4 UD greedy flips between two outputs on old and new alike (run-to-run, not the merge), decode equal; Balanced greedy = 12-10 with the new serve code; all four live, `.bak-20261212` = before (`strata-bench/2026-12-12-upstream-68d6/RESULT.md`). Before that: 2026-12-10, upstream 7db50583b (94 commits: Qwen4 architecture suite with switches off, HIP --kv-grow map-before-zero fix, SYCL split engine, TUI/GUI): merged clean → local afddc5c8b; greedy md5 identical on Ornith, Balanced and Qwen4 UD, decode equal; all four binaries live, `.bak-20261210` = before (`strata-bench/2026-12-10-upstream-7db5/RESULT.md`). Before that: 2026-12-08 late, upstream 3c18849d1 (62 commits, Intel SYCL / Control 0.1.78 / packaging only; outside SYCL just the 0.1.78 version line, one inkling --help line, strata_symbols.cmake): merged clean, binaries not rebuilt (no HIP code change). Before that: 2026-12-08, upstream 3f72fa282 (209be8e61 → local ec5faddae, 364 commits): conflict only in the i8 Q4_K / IQ4_XS down gate (types 12 + 23 kept in every build, q4_lite type 12 follows upstream's new q4_opt_lossy / RDNA23-exact gate); greedy md5 identical on Ornith, Balanced and Qwen4 UD, decode equal; Inkling greedy is not run-to-run stable (old vs old differs), decode equal, no inkling2 source change; all binaries live, `.bak-20261208` = before (`strata-bench/2026-12-08-upstream-3f72/RESULT.md`). Before that: 2026-12-06, Control/engine 0.1.75.2 (209be8e61 → local c1ff5abd7): no fork patch touched; greedy md5 identical on Ornith, Balanced and Qwen4 UD, decode equal; all binaries live, `.bak-0228` = before (`strata-bench/2026-12-06-upstream-017552/RESULT.md`). Before that: 2026-12-05, 0.2.28 (f60fcb314 → local f58c04595): Ornith greedy identical, Qwen4 GGUF fork = 0.2.27 within 1%, MMQ still +43-58% prompt over stock 0.2.28, needle sweep equal; all binaries live, `.bak-0227` = before (`strata-bench/2026-12-05-upstream-0228/RESULT.md`). Before that: 2026-12-05, 0.2.27 (f73230dbd → local 700cd1e2c): engine source unchanged (version line only), all four binaries rebuilt and live, `.bak-20261205` = before. Before that: 2026-12-04 evening, 0.2.26 (`strata-bench/2026-12-04-upstream-0226/RESULT.md`): new Ornith binary equal on every case with identical greedy text, new Inkling equal within noise; both live since 19:28 (`.bak-20261204b` = before). Merge conflict: upstream added Q4_K down (type 12) only under `STRATA_Q4_OPT` (q4_lite build); `local` keeps ours unconditional and keeps upstream's `STRATA_Q4_OPT=0` gate in the q4_lite build (dcfb3d242). `strata-q4-lite` (Qwen4) contains no fork code: count it as stock. Before that: 2026-12-04, 0.2.25 (`strata-bench/2026-12-04-upstream-0225/RESULT.md`): MMQ still +71% / +55%
prompt (4K / 16K) over stock on Ornith; new Ornith and Inkling binaries equal or +2% decode. **Never switch branches in this checkout while a
build runs** (the build compiles whatever is checked out at that moment).

## How to recheck a patch

- A/B tool: `/home/chris/LLM/strata-bench/ktrace-2026-11-28/abflags.py MODEL PATCHKEY NAME=ENV[,ENV..] ...`.
  - It patches `~/.config/strata/patches.json` per arm and starts the model with `strata-switch`.
  - Each arm gets a greedy md5 and 3× 400-token decode, and patches.json is restored afterwards.
  - `EXE=<binary>` and `--arg=value` entries select the binary and its arguments.
- Kernel trace: `ktrace.c` in the same folder (an `LD_PRELOAD` roctracer shim). `rocprofv3` kernel trace works too,
  but its counter collection hangs the engine.
- Start models with `strata-switch <id>`, never with `strata-profiles start` (that runs an old installed server).
- Ornith's binary is built from `local` in `build-ornith/` and copied to `terminal/engine/strata-ornith`. Keep a
  `.bak-<date>` of the old binary.
- Inkling's binary (`terminal/engine/strata-inkling-rdna2`, pinned in patches.json) is built from `local` in `build-ink/`
  (target `strata-inkling`, gfx1030, `STRATA_BUILD_INKLING2=ON`). Since 2026-11-28 it is 0.2.23 + PR #7335. Before that
  it was an older experimental build on an 11-25 upstream base (kept as `.bak-20261128-exp1125`).
- Qwen4 Balanced (`.strata`) runs on the main engine (same binary as UD, via `terminal/engine/q4gguf-fork/strata`; serve needs the basename `strata`). `strata-q4-lite` is gone: upstream dropped it in 0.2.34/0.2.35 (serve auto-moves a config that names it), and the fork deleted its profile and `build-q4lite/` on 2026-12-20. **`STRATA_Q4S_PCIE_TIER=0`** in `qwen4-balanced`: LIVE (removed for a few hours on 2026-12-22 after a fresh-start test, then put back: after ~16 mixed requests the tier drops the VRAM expert hit rate to ~51%, decode 60 vs 76 tok/s, `strata-bench/2026-12-22-gfx103-switches/RESULT.md`). `STRATA_ATTN_V3=0` LIVE in both Qwen4 profiles since 2026-12-22 (prompt +2-4%). First finding 2026-12-20: upstream's page-locked tier (675a56201, #10187) costs Balanced decode −14.5% here; off = old speed (`strata-bench/2026-12-20-balanced-drop/RESULT.md`). Recheck after each merge whether upstream changed how the tier decides.
- Qwen4 UD-IQ4_XS (Unsloth GGUF, profile `qwen4-ud-iq4_xs`) runs on the main engine at the q4_lite geometry: built from `local` in `build-q4gguf-nommq/` (build-q4gguf-mmq's options with `-DSTRATA_MMQ=OFF -DSTRATA_PREFILL_MMQ=OFF`, `-DSTRATA_GEOMETRY=q4_lite`, target `strata`; configure under bash, zsh doesn't split the option list), copied to `terminal/engine/strata-q4gguf-fork`, pinned in patches.json with `STRATA_Q4_OPT=1` and `--vram-reserve-mib 1100`. Since 2026-12-13 without MMQ: vs the MMQ build prompt ±1.5%, decode +7% 8K / +2% 32K, greedy identical (`strata-bench/2026-12-13-mmq-drop/RESULT.md`); the old +49% was the int8 expert path (#9647), not MMQ. The MMQ revert now serves Ornith only. Rebuild it after every upstream merge, like Ornith. Stock comparison binary: `strata-q4gguf-stock` from `Strata-stock/build-q4gguf`.
- **`STRATA_Q4_OPT=1` hook** (470c2e4ad, `engine/include/strata/core/q4_opt.hpp`, 4 lines; LIVE 2026-12-13 in `qwen4-ud-iq4_xs`): upstream 102954924 limits `q4_opt_enabled()` on HIP to the STRATA_RDNA23 cards; the int8 expert kernels take Q4_K down only under it. With the env, any HIP card gets it again: Qwen4 UD prompt +49% 8K / +40% 32K, decode +5% (`strata-bench/2026-12-13-mtp-prompt/RESULT.md`). Drop when upstream ungates Q4_K down for gfx103x. Merge checks: include a prompt number (longab.py 32K).
- **`STRATA_GR_RDNA=1`** in `qwen4-ud-iq4_xs` (LIVE 2026-12-21, env only, no fork code): upstream's RDNA3/4 hyper-connection read (`rdna_gr.cu`) also runs on gfx1030; `=1` skips the gfx11/12 check (only `STRATA_HIP_FAST_DEC` checks the arch). Startup self-check passes (max diff 9.5e-7), decode +4.5% 4K / +3.8% 16K, prompt equal, HC read 1.66 → 1.37 ms/token in the trace, KL vs live 0.0047 (first token 0.066, 7/8 top-1), 17 min under load with no amdgpu errors (`strata-bench/2026-12-21-qwen4-gr-rdna/RESULT.md`). Balanced not measured. After each merge: check the startup line `the rdna read matches the plain read`.
- **Don't run `strata-switch update` during a bench**: it stops the server and starts a model itself.
- More measured lessons: `/home/chris/LLM/LEARNINGS.md`.
