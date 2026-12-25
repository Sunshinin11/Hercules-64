# Hercules 64 — Nintendo 64 Native Port (based on `hercules-recompiled`)

This repository is a **Nintendo 64 native port** of *Disney's Action Game featuring Hercules* (`SCES-00891` PAL English), built on top of the upstream static recompilation & decompilation project [**obaidr1/hercules-recompiled**](https://github.com/obaidr1/hercules-recompiled) (preserved below).

The N64 port (`port/n64/`) replaces the PS1/PC platform layer with a native `libdragon` + RDP/RSP runtime targeting real Nintendo 64 hardware with the **Expansion Pak**.

> **No game data in repository.** Disc images, BIOS dumps, generated C recompilation outputs (`port/versions/*/generated/`, `port/versions/*/generated_n64/`), extracted disc assets (`port/versions/*/disc/`, `port/n64/filesystem/`), and compiled ROMs (`*.z64`) are excluded via `.gitignore`. You must provide your own legal copy of the game (`SCES-00891`).

## N64 Requirements

- **Nintendo 64 console or cycle-accurate emulator** (`ares` v148+) with **Expansion Pak (8 MB RAM)** required (`N64_ROM_EXPANSIONPAK = required`)
- **Cartridge target**: 64 MB max ROM (`63.1 MiB` current packed footprint), **SRAM 256K** (`sram256k`)
- **User-provided game disc**: legal copy of *Disney's Action Game featuring Hercules* (`SCES-00891`) placed in `port/versions/SCES-00891/disc/`
- **Toolchain**: `libdragon` (`N64_INST`, default `C:/msys64/pyrite64-sdk`), `mips64-elf-gcc`, Python 3, MSYS2/GNU Make

## Current State & Milestones (`port/n64/`)

Detailed measurements and notes are tracked in [port/n64/PLANO_ZERO_EMULACAO.md](port/n64/PLANO_ZERO_EMULACAO.md).

| Phase | What It Proved | Status |
|---|---|---|
| **F0** | Baseline `[FPS]` instrumentation, trap diagnostics, and VSync/CdSync boot stability | **Done** |
| **F1** | Dynamic Shared Objects (`.dso` via `dlopen`/`dlclose`): only one active engine/overlay image in RAM at a time (`overlays_title`, `overlays_engine1`, `overlays_engine3`, `overlays_ov1..ov11`), freeing ~2.6 MB RAM | **Done** |
| **F2** | Direct inline PS1 memory map without range/MMIO emulation traps | **Done** |
| **F3** | Local guest registers and direct calls (`tools/local_regs.awk`), eliminating per-call dispatch tables | **Done** |
| **F4** | **All emulated GTE operations removed** from the normal ROM (`NATIVE_GTE=1`): native VR4300 fixed-point projection in `src/native_hot.c` + `tools/native-points.awk` / `tools/gte-rtps.awk`, verified pixel-for-pixel with `-DHERC_FIXED_VBL` and zero divergences across 1.8M+ audited points | **Done** |
| **F5c** | **Native OT primitive list** indexed by OT slot (`libgpu.c`, `tools/engine1-prims.awk`, `tools/engine3-prims.awk`, `tools/scene-quads.awk`): stage 1 & stage 2 down to ~5–5.5 PS1 mode commands/frame, pixel-exact parity against legacy PS1 packets | **Done** |
| **Next** | Native list registration cost optimization & real N64 hardware profiling; remaining overlay mode commands & title menu sprites; on-the-fly texture conversion cost; CPUState/memory layout tightening; full audio/FMV fidelity (`F8`) | Pending |

## How to Build the N64 ROM

1. **Provide your disc image** under `port/versions/SCES-00891/disc/` and generate the N64 C sources (`generated_n64/`) and local cartridge filesystem (`port/n64/filesystem/`, `cd_pack.bin` with LZ4 compression) from your local disc.
2. **Compile the ROM** (`port/n64/build/hercules_n64.z64`):
   ```bash
   cd port/n64
   make N64_INST=/path/to/pyrite64-sdk
   ```
   Optional A/B flags in `port/n64/Makefile`: `NATIVE_GTE=0` (compare against emulated GTE), `DIRECT_CALLS=0` (per-function profiling), `HERC_DEFS="-DHERC_FIXED_VBL"` (deterministic VBlank parity).

## Performance investigation 24/12/2026 (ares-64, headless) / Investigação de desempenho

**EN.** Measured on the AXDOOMER `ares-64` (`ares-test`, `cpuProfile`), level 1 gameplay, `-DHERC_AUTOSTART -DHERC_FPSLOG -DHERC_FIXED_VBL`, window 110-130 s of emulated time. This is an emulator, not real hardware.
- The game logic ticks at 30 Hz (2 VBlanks) but only ~12 frames/s are *presented* (239 `DrawOTag` calls in 20 s, ~84 ms CPU per presented frame; ~10 FPS in the free-running build). The ~4 FPS reported on the console is not reproduced here; it is probably RDP/TMEM bound (not visible in `ares`), so it needs real-hardware numbers.
- CPU split per presented frame (inclusive): scene/model face loop (engine1 `800459D4` + children) ~34 %, of which native OT push ~10 %, vertex projection ~6 %; `DrawOTag` / native primitive drawing ~32 % (texture pass 7 %, triangle emit 5 %, clip 4 %); remaining ~30 % is recompiled game logic and dispatch. Instruction-cache fills are large: ~1.7 MB per presented frame (22 % of them in the face loop function).
- A/B (same scene, fixed VBlank): compiling `libgpu.c` with `-O2` instead of `-Os` was **worse** (212 vs 239 presented frames in 20 s; more I-cache pressure). It stays behind the `GPU_OPT` flag (default `-Os`). Replacing the `{0}` zero-initialisers of the native-prim temporaries by explicit stores changed nothing (memset calls 229304 vs 229310), so it was reverted.
- RDP/TMEM counters (`-DHERC_PROF`, level 1, per presented frame): ~629 textured polys (~1,260 triangles), ~364 TMEM block loads (2 KB each, ~0.7 MB), ~180 palette uploads, ~108 mode changes; CPU wait for the RDP was 4 ms per 10 frames in ares. Hypothesis (not measured on hardware): the RDP side is small (<10 ms/frame), so the console is probably also CPU/memory bound; a real-hardware profile is still needed.
- Still PS1 layer (not native): `CPUState` + register arrays in memory, per-address dispatch, the 2 MB guest RAM with `n64_mem_*` accessors, LBA translation at the `libcd.c` boundary used by `SCES_008.91_full_00.c`, 4 state packets at the entry of level 1, no reverb bus, XA/FMV only as converted assets. Nothing here is claimed as "fully native".
- Build notes: needs `gawk` as `awk` (mawk breaks `scene-quads.awk`), `tools/extract_exe_data.py` after extracting `SCES_008.91` from the disc (`tools/ares64_profile/ext.py`), and the local `generated_n64/` (not in the repository). Profiling helpers: `tools/ares64_profile/`.
- **Result of the 24/12 optimizations (same scene, fixed VBlank, 20 s ares-64 window; presented frames 239 -> 301, +26%; I-cache refills 12.1 M -> 6.6 M):** (1) `HERC_AUTOVAR`: libdragon enables `-ftrivial-auto-var-init=pattern` (0xFE memset of every local); now off. (2) `local_regs.awk`: cold exits of direct calls jump to one shared spill tail per function (`HERC_SHARED_SPILL=0` restores the base). (3) `direct_calls.awk`: a call to a prologue passes `cpu->pc=0` and skips the callee's switch (`HERC_ENTRY_PC0=0` restores). (4) `herc_native_add_prim` reads the PS1 packet by word (`-DHERC_NO_FAST_PACKET` restores). (5) `tools/icache_layout/`: function order (exe + engine1 DSO) found by simulating the 16 KB instruction cache over an ares-64 trace (simulated 1.06 M -> 0.43 M refills); `src/heap_align.c` keeps the heap 16 KB-aligned so the DSO does not move; `HERC_HOT=0` turns it off. Only order/position and equivalent generated code change. Proof: gameplay frame 2000 capture (angrylion renderer) with identical hash between the base and this version. A phase-1 `texture_atlas.bin` would not help FPS: only 266 block conversions in 20 s (0.05% CPU).
- **Round 2 (24/12, ares-64, same 20 s window, profile mode; DrawOTag calls):** base 75331a8 = 280. (1) `src/herc_faceloop.c` + `tools/engine1-faceloop.awk`: the FT4/GT4 face loops of engine1 `800459D4` (blocks 80045B94..80045F70) rewritten as compact native C (same guest RAM reads/writes and same primitive order; only dead stack temporaries are dropped, scratchpad read directly; the PS1-packet fallback is cold code). `HERC_NO_FACELOOP=1` restores the recompiled loop. Proof: the running hash of every registered primitive (`-DHERC_PRIM_HASH`) is identical to the base at all 37 checkpoints up to frame 9250, and the angrylion captures of frames 2000 and 3000 have identical hashes. (2) New icache order (`tools/icache_layout`, simulated 908 k -> 543 k refills) for the new code: loop on = **301** calls (+3% vs 292 for the old loop with the same layout; refills 7.2 M vs 7.8 M; base 8.6 M). With the old order the loop alone gave no gain (276). (3) Tried and **left off by default** because they measured worse: `HERC_TRI_BBOX` (skip texture blocks a triangle does not touch), `HERC_ALWAYS_INLINE` (inline OT helpers), `HERC_ENTRY_CDX` (Create Dirty Exclusive on OT entries): all three together = 270 calls. Still PS1: recompiled game logic with CPUState/dispatch, OT and packets in guest RAM read by `herc_native_add_prim`, partly native GTE, LBA reads through libcd.
- **Round 3 (24/12, ares-64, same 20 s window, profile mode; DrawOTag calls; reference = 404ef36 = 301).** (a) *Isolated A/B of the round-1 flags on the new layout* (each turned back to the base behaviour, nothing else changed; the order was tuned for the reference, so these also include some layout perturbation): `HERC_AUTOVAR=pattern` 259 (-14%), `HERC_SHARED_SPILL=0` 271 (-10%), `HERC_ENTRY_PC0=0` 289 (-4%), `-DHERC_NO_FAST_PACKET` 286 (-5%), `HERC_HOT=0` (natural link order) 229 (-24%): all five stay on. (b) `src/psyq/libgpu.c` (301 -> 316, +5%, with the I-cache order now stale; the profile per call: `herc_native_ot_push` 730 -> 620 cycles, `draw_native_prim` 419 -> 358, memcpy 1511 -> 172 calls per frame): the polygon clipper (`poly_clip`/`tri_clip_to_tile`, polygons that cross a texture block) copies vertices field by field instead of calling `memcpy` for every 28-byte struct, returns the input itself when every vertex is inside and 0 vertices when all are outside (same float operations in the same order, no extra pass: unlike `HERC_TRI_BBOX` it does not add code to the hot path); the native OT record is now 64 bytes, 16-aligned (4 data-cache lines instead of 4.5 straddling), with the vertices already packed as the rdpq command words (`xy`, `st`) and `tformat/abr/blend0/shaded/passes` derived from `tpage+code`; `herc_emit_tex_tri_w` writes the 22 words of a triangle with one space check; `tex_cache_get` uses a shift instead of the ~37-cycle `divu`. Proof: HERC_PRIM_HASH identical at all 36 checkpoints (frames 250..9000) and angrylion captures of frames 2000/3000 identical to the reference (`3c96e66039a292cb`, `6cf9e1dac8d3b146`).
- **Round 3b (24/12, same window; DrawOTag calls 301 -> 332, +10%, I-cache refills 7.19 M -> 8.11 M with the order re-found by `tools/icache_layout` for the new code).** On top of round 3(b): fast paths inlined in the caller for `tex_cache_get`, `pal_cache_get` and `herc_tex_pass` (hit / state already set; the full functions stay as `*_slow`, no 280-byte stack prologue per call); data-cache `CDX` for the 64-byte OT record (+1%; `-DHERC_NO_ENTRY_CDX` turns it off); `herc_emit_tex_quad_w`: the second triangle of a quad `(v1,v3,v2)` re-sends only v1 and v3 to the RSP vertex slots (slot 2 already holds v2; the ucode only reads the slots) = 37 words instead of 44 (+3%). Measured and left off/rejected: `HERC_ALWAYS_INLINE` (worse: 294 vs 300 on the same stale layout), `GPU_OPT=-O2` (299 vs 316). Proof: HERC_PRIM_HASH identical at all checkpoints and angrylion captures of frames 2000/3000 identical (`3c96e66039a292cb`, `6cf9e1dac8d3b146`). Not changed, with reasons: `herc_project_object_vertex` (~310 cycles/call) is the sum of serial VR4300 FPU latencies in ares (12 mul x5, 11 add x3, 6 cvt, 5 floor, 1 div 29); with bit-identical float results nothing but ~5 cycles (hoisting `focal*0.5`) can be removed, batching/reordering does not help (ares and the VR4300 FPU do not overlap them), integer replacement would change rounding, and an RSP/VU version would be fixed point (different results) plus a synchronous round trip per object, so it is not promising. Per-call cost is dominated by data-cache fills (40 cycles fill + 40 write-back per 16-byte line) and I-cache refills, not by instruction count.
- **Fatia 1 (24/12, FMV / `movies.c`, Item 4.1 — `ares v148`, emulator, hidden mode, audio muted; proof in [`docs/provas/2026-12-24_fmv_oom.md`](docs/provas/2026-12-24_fmv_oom.md), status in [`docs/CHECKLIST_NATIVO.md`](docs/CHECKLIST_NATIVO.md)):** replaced `fmv_play` + `display_init` + `audio_init(32000, 4)` with `video_open(..., .buffered_pics = 0)` + `yuv_blitter_new_fmv` into the static `s_movie_fb[2]` (`320x240`, zero extra framebuffer allocation), native `18900 Hz` audio (matching all 27 `.wav64` headers), `vi_set_dedither`/`vi_set_aa_mode`/`vi_set_yscale` save/restore (0 dedither `VI WARNING`), and an Expansion Pak + `768 KiB` heap guard. `-DHERC_FMV_LEGACY` preserves the old path. Clean ELF (`HERC_DEFS=`): `4,170,704 B`, `fmv_play` not linked. Audited 8 MB build (`-DHERC_FMV_AUDIT -DHERC_FPSLOG`): `mv21538` (105 frames), `mv22625` (234 frames), `mv24992` (105 frames) all ran with `audio=1`, `audio_freq=18900`, `skipped=0`, `heap_f1`: `435,592 -> 954,024 B` (`+518,432 B`), `heap_min=915,616 B`, `delta=0`. Phase 1 A/B parity: 12/12 `[PH]` checkpoints and `shothash` frames 2000/3000 identical. `MV/MT3.` (`mv126664`) verified intact (`2193` frames, `ffmpeg -v error` clean). 4 MB halts with PIF `boot timeout` (`N64_ROM_EXPANSIONPAK = required`). Out-of-scope bug recorded: returning `EX/ENGINE1.+OV/OV1. -> EX/TITLE.` leaves `overlays_ov1` loaded and hits `ASSERTION FAILED: buf` in `dlopen`. Note: `ares-64` (`ares-test`) is not installed locally; measurements used `ares v148` with audio muted. Still PS1: `CPUState`/dispatch, 2 MB guest RAM, `s_vram`/texture cache, LBA disc layer, reverb bus, and offline-converted XA/FMV assets.
- **Fatia 2 (24/12, Real-hardware profiling OSD `-DHERC_OSD_PROF`, Item 4.2 — criterion 6.3 CLOSED with real N64 NTSC 8 MB measurement; proof in [`docs/provas/2026-12-24_osd_prof.md`](docs/provas/2026-12-24_osd_prof.md)):** opt-in HUD using `C0_COUNT()` (integer-only, zero symbols in clean builds) showing disjoint 10-frame averages (`FPS`, `TOT`, `LOG`, `PRP`, `DRW`, `RDP`, `VBL`), Expansion Pak (`8M`/`4M`), free heap (`FR`), and `P`/`T`/`C` counts. Real hardware result (N64 NTSC + Expansion Pak, commit `5615a1c`, Level 1 start, target **`33.3 ms`/frame**):

  | Metric | Real N64 NTSC (8 MB) | `ares v148` (frame 2000, fixed VBL, muted) | Delta (Real vs Ares) | % of Real Frame |
  |---|---:|---:|---:|---:|
  | **FPS** | **10** | 11 | −1 FPS | — |
  | **TOT** | **102.0 ms** | 87.1 ms | +14.9 ms (+17.1%) | 100.0% |
  | **LOG** | **58.2 ms** | 54.3 ms | +3.9 ms (+7.2%) | **57.1%** |
  | **PRP** | **12.0 ms** | 7.6 ms | **+4.4 ms (+57.9%)** | **11.8%** |
  | **DRW** | **25.1 ms** | 24.9 ms | +0.2 ms (+0.8%) | **24.6%** |
  | **RDP** | **0.3 ms** | 0.3 ms | 0.0 ms | **0.3%** |
  | **VBL** | **6.4 ms** | 0.0 ms *(fixed VBL)* | +6.4 ms | **6.3%** |
  | **RAM / Free (`FR`)** | **8M / 425 KB** | 8M / 377 KB | +48 KB | — |
  | **`P` / `T` / `C`** | **681 / 358 / 179** | 681 / 360 / 174 | matched | — |

  **Conclusion on real hardware:** the bottleneck is **VR4300 CPU (`95.3 ms` = 93.4% of frame)**, led by **`LOG` (`58.2 ms` / 57.1%)** and `DRW` (`25.1 ms` / 24.6%); **RDP/TMEM is ruled out (`0.3 ms`)**; **`PRP` suffers a +57.9% real-hardware penalty (`12.0` vs `7.6 ms`)** due to scattered guest-RAM/OT-map/pool accesses. The earlier ~4 FPS report does not occur on `5615a1c`, and opening movies passed without OOM.
- **Fatia 3A (25/12, branchless `n64_mem_*` accessors, Item 4.4 — `ares v148`, emulator, hidden mode, audio muted; proof in [`docs/provas/2026-12-25_mem_branchless.md`](docs/provas/2026-12-25_mem_branchless.md)):** replaces the scratchpad branch (`if (p & (1u << 28))`) in all 6 inline memory accessors (`n64_mem_read/write_u8/u16/u32`) with direct contiguous mapping `n64_mem_off(addr) = ((addr >> 7) & 0x200000u) | (addr & 0x1FFFFFu)` into `g_n64_ram` (2 MB RAM + 1 KB scratchpad). Audited with `-DHERC_MEM_AUDIT` (`scratch=34,019,910`, `mem_audit_oob=0` through `vbl=19500`/`frame=5575`, zero traps/asserts). In `overlays_engine1.elf`, `lui ..., 0x1000` dropped **`12,187 -> 22`** and `.text` shrank **`-388,736 B` (`-23.4%`)** (`overlays_title` `-23.1%`, `overlays_engine3` `-24.7%`, `overlays_ov1` `-25.1%`, clean `hercules_n64.elf` `-37,440 B`). A/B in `ares v148` (`HERC_HOT=1`, `n=100` windows, independently re-verified at `n=45`): **`TOT` `89.03 -> 82.19 ms` (`-7.7%`)**, **`LOG` `55.77 -> 50.01 ms` (`-10.3%`)**, **`PRP` `9.47 -> 7.84 ms` (`-17.2%`)**, `DRW` `23.55 -> 24.09 ms` (`+2.3%`), **`FPS` `11.25 -> 12.19` (`+8.4%`)**, and **`+511 KB` free heap** (`347/365 -> 858/876 KB`; consistent also at `HERC_HOT=0`: `TOT` `-6.2%`, `PRP` `-45.1%`). Equivalence: `12/12` `[PH]` checkpoints identical (`frame=3000 n=372872 h=E35D670052328793`), `quadro_3000` `0 px diff` (`60a9ab40ac1865b2`), `quadro_2000` only the 48 px of the `fps_draw` digit (`10` vs `09`). Flag `-DHERC_MEM_BRANCHED` restores the legacy branched path. *Emulator measurement only — pending revalidation on real N64 NTSC (8 MB) hardware; the 2 MB guest RAM layout and PS1 packets in `herc_native_add_prim` remain a PS1 layer.*
- **Fatia 3B (25/12, native object culling `80045FA4` + dead-body removal in `800459D4`, Item 4.3 — `ares v148`, emulator, hidden mode, audio muted; proof in [`docs/provas/2026-12-25_native_cull.md`](docs/provas/2026-12-25_native_cull.md)):** transcribes `overlays_engine1` `80045FA4` plus inline `80068EC0` (`RotMatrixZYX`) and `80068AD0` (`ScaleMatrix`, scale vector `0x80069CE0`) into native C (`-O2`) as `herc_native_80045FA4` in `src/native_hot.c` (`3,476 B` vs `7,280 B` recompiled, `-52.3%`), wired into `k_n64_dispatch_engine1` and called directly from `func_800459D4` with 14 live registers. In `tools/engine1-faceloop.awk`, drops the dead `80045B94..80045F70` loop body and its 30 switch cases (`0` CPS calls, `0` external entries), shrinking `func_800459D4` `9,484 -> 3,912 B` (`-58.8%`) and `overlays_engine1.elf` `.text` `-5,924 B` (`+5,936 B` DSO heap; main exe `+3,552 B` `.text` crosses a 16 KiB heap-alignment page). Equivalence in `ares v148` (independently re-run): `12/12` `[PH]` identical (`frame=3000 n=372872 h=E35D670052328793`), `0/81,920` px diff on frames 2000/3000 vs `nocull` (`48 px` `fps_draw` digit on frame 2000 vs `d432d0b`, `0 px` on frame 3000). Performance (`HERC_HOT=1`, `n=100`, `p>=500`, independent audit run with `vbl=0.03 ms`): **`PRP` `7.67 -> 6.98 ms` (`-0.69 ms`, `-8.97%` vs `nocull`; `-11.05%` vs `d432d0b` `7.84 ms`)**, `LOG` `50.45 ms`, `DRW` `24.41 ms`, `RDP` `0.21 ms`, active **`82.04 ms`** (`-3.17%` vs `nocull`, flat vs `d432d0b` `82.14 ms`), `TOT` **`82.08 ms`** (worker run saw transient VBlank quantization at `84.97 ms`), `FPS` `12.20`, `FR` `848/866 KB` (`-16 KB`), zero traps/asserts/`HEAPBAD`. Reversible via `-DHERC_NO_NATIVE_CULL` and `-DHERC_NO_FACELOOP`. *Emulator measurement only — pending revalidation on real N64 NTSC (8 MB) hardware; still reads/writes guest RAM/scratchpad.*
- **Still PS1 (emulated/layer):** game logic and the face loop are statically recompiled PS1 code (registers in locals or `CPUState`, PS1 RAM in `g_n64_ram`); the PS1 OT/GPU packets still exist in guest RAM and are read by `herc_native_add_prim`; GTE partly native. Numbers are from an emulator, not a console.

**PT-BR.** Medido no `ares-64` do AXDOOMER (`ares-test`, `cpuProfile`), gameplay da fase 1, `-DHERC_AUTOSTART -DHERC_FPSLOG -DHERC_FIXED_VBL`, janela de 110 a 130 s emulados. É emulador, não console.
- A lógica roda a 30 Hz (2 VBlanks), mas só ~12 quadros/s são *apresentados* (239 chamadas de `DrawOTag` em 20 s, ~84 ms de CPU por quadro apresentado; ~10 FPS na build livre). Os ~4 FPS do console não reproduzem aqui; provavelmente é RDP/TMEM (invisível no `ares`), então precisa de números no hardware real.
- Divisão da CPU por quadro apresentado (inclusivo): laço de faces dos modelos (engine1 `800459D4` e filhas) ~34 %, sendo registro na OT nativa ~10 % e projeção de vértices ~6 %; `DrawOTag`/desenho nativo ~32 % (passe de textura 7 %, emissão de triângulo 5 %, recorte 4 %); o resto (~30 %) é lógica recompilada e despacho. O preenchimento de cache de instruções é grande: ~1,7 MB por quadro apresentado.
- A/B (mesma cena, VBlank fixo): `libgpu.c` em `-O2` no lugar de `-Os` ficou **pior** (212 contra 239 quadros em 20 s; mais pressão no I-cache). Fica atrás da flag `GPU_OPT` (padrão `-Os`). Trocar os inicializadores `{0}` por escritas explícitas não mudou nada (memset 229304 contra 229310) e foi revertido.
- Contadores de RDP/TMEM (`-DHERC_PROF`, fase 1, por quadro apresentado): ~629 polígonos texturizados (~1.260 triângulos), ~364 cargas de bloco na TMEM (2 KB cada, ~0,7 MB), ~180 uploads de paleta, ~108 trocas de modo; a espera da CPU pelo RDP foi 4 ms a cada 10 quadros no ares. Hipótese (não medida no hardware): o lado do RDP é pequeno (<10 ms/quadro), então o console provavelmente também é limitado por CPU/memória; ainda falta perfil no hardware real.
- Ainda é camada PS1 (não nativo): `CPUState` e registradores em memória, despacho por endereço, RAM guest de 2 MB com acessores `n64_mem_*`, tradução de LBA na fronteira `libcd.c` usada por `SCES_008.91_full_00.c`, 4 pacotes de estado na entrada da fase 1, reverb sem barramento, XA/FMV só como assets convertidos. Nada disso é declarado "100 % nativo".
- Build: exige `gawk` como `awk` (mawk quebra `scene-quads.awk`), `tools/extract_exe_data.py` após extrair `SCES_008.91` do disco (`tools/ares64_profile/ext.py`) e o `generated_n64/` local (fora do repositório). Auxiliares de perfil em `tools/ares64_profile/`.
- **Resultado das otimizações de 24/12 (mesma cena, VBlank fixo, janela de 20 s no ares-64; quadros apresentados 239 -> 301, +26%; recargas do cache de instruções 12,1 M -> 6,6 M):** (1) `HERC_AUTOVAR`: o libdragon liga `-ftrivial-auto-var-init=pattern` (memset 0xFE em todo local); agora desligado. (2) `local_regs.awk`: saídas frias das chamadas diretas saltam para uma cauda única de spill por função (`HERC_SHARED_SPILL=0` volta à base). (3) `direct_calls.awk`: chamada ao prólogo passa `cpu->pc=0` e pula o switch do chamado (`HERC_ENTRY_PC0=0` volta). (4) `herc_native_add_prim` lê o pacote PS1 por palavra (`-DHERC_NO_FAST_PACKET` volta). (5) `tools/icache_layout/`: ordem das funções (exe + DSO engine1) achada por simulação do cache de instruções de 16 KB sobre traço do ares-64 (simulado: 1,06 M -> 0,43 M recargas); `src/heap_align.c` mantém o heap alinhado a 16 KB para o DSO não se mover; `HERC_HOT=0` desliga. Só mudam ordem/posição e código gerado equivalente. Prova: captura do quadro de jogo 2000 (renderer angrylion) com hash idêntico entre a base e esta versão. O `texture_atlas.bin` da fase 1 não ajudaria o FPS: só 266 conversões de bloco em 20 s (0,05% da CPU).
- **Rodada 2 (24/12, ares-64, mesma janela de 20 s, modo perfil; chamadas de DrawOTag):** base 75331a8 = 280. (1) `src/herc_faceloop.c` + `tools/engine1-faceloop.awk`: os laços de faces FT4/GT4 do engine1 `800459D4` (blocos 80045B94..80045F70) viraram C nativo compacto (mesmas leituras/escritas na RAM guest e mesma ordem de primitivas; só saem temporários mortos da pilha, scratchpad lido direto; o caminho de pacote PS1 é código frio). `HERC_NO_FACELOOP=1` volta ao laço recompilado. Prova: o hash corrido de toda primitiva registrada (`-DHERC_PRIM_HASH`) é idêntico ao da base nos 37 pontos até o quadro 9250 e as capturas angrylion dos quadros 2000 e 3000 têm hash idêntico. (2) Nova ordem do icache (`tools/icache_layout`, simulado 908 k -> 543 k recargas) para o código novo: laço ligado = **301** chamadas (+3% contra 292 do laço antigo com o mesmo layout; recargas 7,2 M contra 7,8 M; base 8,6 M). Com a ordem antiga o laço sozinho não ganhou (276). (3) Testados e **desligados por padrão** por piorarem: `HERC_TRI_BBOX` (pula blocos de textura que o triângulo não toca), `HERC_ALWAYS_INLINE` (inline dos auxiliares da OT), `HERC_ENTRY_CDX` (Create Dirty Exclusive nas entradas da OT): os três juntos = 270 chamadas. Ainda é PS1: lógica do jogo recompilada com CPUState/despacho, OT e pacotes na RAM guest lidos por `herc_native_add_prim`, GTE parcialmente nativo, leitura por LBA via libcd.
- **Rodada 3 (24/12, ares-64, mesma janela de 20 s, modo perfil; chamadas de DrawOTag; referência = 404ef36 = 301).** (a) *A/B isolado das flags da rodada 1 sobre o layout novo* (cada uma devolvida ao comportamento da base, mais nada muda; a ordem foi ajustada para a referência, então isso inclui um pouco de perturbação de layout): `HERC_AUTOVAR=pattern` 259 (-14%), `HERC_SHARED_SPILL=0` 271 (-10%), `HERC_ENTRY_PC0=0` 289 (-4%), `-DHERC_NO_FAST_PACKET` 286 (-5%), `HERC_HOT=0` (ordem natural do linker) 229 (-24%): as cinco continuam ligadas. (b) `src/psyq/libgpu.c` (301 -> 316, +5%, com a ordem do I-cache agora defasada; por chamada: `herc_native_ot_push` 730 -> 620 ciclos, `draw_native_prim` 419 -> 358, memcpy 1511 -> 172 chamadas por quadro): o recortador de polígonos (`poly_clip`/`tri_clip_to_tile`, polígonos que cruzam bloco de textura) copia os vértices campo a campo em vez de chamar `memcpy` para cada struct de 28 bytes, devolve a própria entrada quando todos os vértices estão dentro e 0 vértices quando todos estão fora (mesmas contas em float na mesma ordem, sem passada extra: ao contrário do `HERC_TRI_BBOX` não põe código a mais no caminho quente); o registro da OT nativa tem 64 bytes alinhados em 16 (4 linhas do cache de dados em vez de 4,5 cruzando linhas), com os vértices já empacotados como palavras de comando do rdpq (`xy`, `st`) e `tformat/abr/blend0/shaded/passes` derivados de `tpage+code`; `herc_emit_tex_tri_w` escreve as 22 palavras do triângulo com uma só checagem de espaço; `tex_cache_get` usa deslocamento no lugar do `divu` de ~37 ciclos. Prova: HERC_PRIM_HASH idêntico nos 36 pontos (quadros 250..9000) e capturas angrylion dos quadros 2000/3000 idênticas à referência (`3c96e66039a292cb`, `6cf9e1dac8d3b146`).
- **Rodada 3b (24/12, mesma janela; chamadas de DrawOTag 301 -> 332, +10%, recargas do I-cache 7,19 M -> 8,11 M com a ordem refeita pelo `tools/icache_layout` para o código novo).** Sobre a rodada 3(b): caminhos rápidos em linha no chamador para `tex_cache_get`, `pal_cache_get` e `herc_tex_pass` (acerto / estado já enviado; as funções completas ficam como `*_slow`, sem o prólogo de 280 bytes de pilha a cada chamada); `CDX` do cache de dados para o registro de 64 bytes da OT (+1%; `-DHERC_NO_ENTRY_CDX` desliga); `herc_emit_tex_quad_w`: o segundo triângulo do quad `(v1,v3,v2)` reenvia ao RSP só v1 e v3 (o slot 2 já tem v2; o ucode só lê os slots) = 37 palavras em vez de 44 (+3%). Medido e deixado desligado/rejeitado: `HERC_ALWAYS_INLINE` (pior: 294 contra 300 no mesmo layout defasado), `GPU_OPT=-O2` (299 contra 316). Prova: HERC_PRIM_HASH idêntico em todos os pontos e capturas angrylion dos quadros 2000/3000 idênticas (`3c96e66039a292cb`, `6cf9e1dac8d3b146`). Não alterado, com motivo: `herc_project_object_vertex` (~310 ciclos/chamada) é a soma das latências seriais da FPU do VR4300 no ares (12 mul x5, 11 add x3, 6 cvt, 5 floor, 1 div 29); com resultado float idêntico só dá para tirar ~5 ciclos (içar `focal*0,5`), lote/reordenação não ajuda (o ares e a FPU do VR4300 não sobrepõem), troca por inteiros mudaria o arredondamento e uma versão em RSP/VU seria ponto fixo (resultado diferente) com ida e volta síncrona por objeto, então não é promissora. O custo por chamada é dominado por preenchimentos do cache de dados (40 ciclos de fill + 40 de write-back por linha de 16 bytes) e recargas do I-cache, não pela contagem de instruções.
- **Fatia 1 (24/12, FMV / `movies.c`, Item 4.1 — `ares v148`, emulador, modo oculto, som desligado; prova em [`docs/provas/2026-12-24_fmv_oom.md`](docs/provas/2026-12-24_fmv_oom.md), estado em [`docs/CHECKLIST_NATIVO.md`](docs/CHECKLIST_NATIVO.md)):** substitui `fmv_play` + `display_init` + `audio_init(32000, 4)` por `video_open(..., .buffered_pics = 0)` + `yuv_blitter_new_fmv` nos framebuffers estáticos `s_movie_fb[2]` (`320x240`, sem alocação extra de framebuffer), áudio nativo em `18900 Hz` (todos os 27 `.wav64` confirmados), preservação/restauração de `vi_set_dedither`/`vi_set_aa_mode`/`vi_set_yscale` (0 `VI WARNING` de dedither) e guarda de Expansion Pak + `768 KiB` de heap. A flag `-DHERC_FMV_LEGACY` preserva o caminho antigo. ELF limpo (`HERC_DEFS=`): `4.170.704 B`, `fmv_play` ausente. Build auditado 8 MB (`-DHERC_FMV_AUDIT -DHERC_FPSLOG`): `mv21538` (105 quadros), `mv22625` (234 quadros) e `mv24992` (105 quadros) com `audio=1`, `audio_freq=18900`, `skipped=0`, `heap_f1`: `435.592 -> 954.024 B` (`+518.432 B`), `heap_min=915.616 B`, `delta=0`. Equivalência A/B da Fase 1: 12/12 checkpoints `[PH]` e `shothash` dos quadros 2000/3000 idênticos. `MV/MT3.` (`mv126664`) íntegro (`2193` quadros, `ffmpeg -v error` limpo). Em 4 MB o PIF encerra com `boot timeout` (`N64_ROM_EXPANSIONPAK = required`). Bug fora do escopo registrado: `EX/ENGINE1.+OV/OV1. -> EX/TITLE.` deixa `overlays_ov1` carregado e gera `ASSERTION FAILED: buf` no `dlopen`. Nota: `ares-64` (`ares-test`) não está instalado localmente; medições feitas em `ares v148` com som desligado. Ainda é PS1: `CPUState`/despacho, RAM guest de 2 MB, `s_vram`/cache de texturas, leitura por LBA, barramento de reverb e assets XA/FMV convertidos offline.
- **Fatia 2 (24/12, OSD de perfil para hardware real `-DHERC_OSD_PROF`, Item 4.2 — critério 6.3 FECHADO com medição real no N64 NTSC 8 MB; prova em [`docs/provas/2026-12-24_osd_prof.md`](docs/provas/2026-12-24_osd_prof.md)):** painel opt-in usando `C0_COUNT()` (aritmética inteira, zero símbolos no build limpo) com médias de 10 quadros (`FPS`, `TOT`, `LOG`, `PRP`, `DRW`, `RDP`, `VBL`), Expansion Pak (`8M`/`4M`), heap livre (`FR`) e `P`/`T`/`C`. Resultado real (N64 NTSC + Expansion Pak, commit `5615a1c`, início da Fase 1, alvo declarado **`33,3 ms`/quadro**):

  | Métrica | N64 NTSC Real (8 MB) | `ares v148` (quadro 2000, VBL fixo, som desligado) | Delta (Real vs Ares) | % do quadro real |
  |---|---:|---:|---:|---:|
  | **FPS** | **10** | 11 | −1 FPS | — |
  | **TOT** | **102,0 ms** | 87,1 ms | +14,9 ms (+17,1%) | 100,0% |
  | **LOG** | **58,2 ms** | 54,3 ms | +3,9 ms (+7,2%) | **57,1%** |
  | **PRP** | **12,0 ms** | 7,6 ms | **+4,4 ms (+57,9%)** | **11,8%** |
  | **DRW** | **25,1 ms** | 24,9 ms | +0,2 ms (+0,8%) | **24,6%** |
  | **RDP** | **0,3 ms** | 0,3 ms | 0,0 ms | **0,3%** |
  | **VBL** | **6,4 ms** | 0,0 ms *(VBL fixo)* | +6,4 ms | **6,3%** |
  | **RAM / Heap livre (`FR`)** | **8M / 425 KB** | 8M / 377 KB | +48 KB | — |
  | **`P` / `T` / `C`** | **681 / 358 / 179** | 681 / 360 / 174 | equivalente | — |

  **Conclusão no hardware real:** o gargalo é **CPU VR4300 (`95,3 ms` = 93,4% do quadro)**, dominado por **`LOG` (`58,2 ms` / 57,1%)** e `DRW` (`25,1 ms` / 24,6%); **RDP/TMEM descartado (`0,3 ms`)**; **`PRP` tem +57,9% de penalidade real (`12,0` vs `7,6 ms`)** por acessos dispersos em `g_n64_ram`/`s_ot_map`/`s_ot_pool`. O relato antigo de ~4 FPS não ocorre na `5615a1c`, e os vídeos de abertura passaram sem OOM.
- **Fatia 3A (25/12, acessores `n64_mem_*` sem branch, Item 4.4 — `ares v148`, emulador, modo oculto, som desligado; prova em [`docs/provas/2026-12-25_mem_branchless.md`](docs/provas/2026-12-25_mem_branchless.md)):** substitui o branch de scratchpad (`if (p & (1u << 28))`) nos 6 acessores inline (`n64_mem_read/write_u8/u16/u32`) pelo mapeamento contíguo direto `n64_mem_off(addr) = ((addr >> 7) & 0x200000u) | (addr & 0x1FFFFFu)` em `g_n64_ram` (2 MB RAM + 1 KB scratchpad). Auditado com `-DHERC_MEM_AUDIT` (`scratch=34.019.910`, `mem_audit_oob=0` até `vbl=19500`/`frame=5575`, zero traps/asserts). Em `overlays_engine1.elf`, `lui ..., 0x1000` caiu de **`12.187` para `22`** e `.text` encolheu **`-388.736 B` (`-23,4%`)** (`overlays_title` `-23,1%`, `overlays_engine3` `-24,7%`, `overlays_ov1` `-25,1%`, `hercules_n64.elf` limpo `-37.440 B`). A/B no `ares v148` (`HERC_HOT=1`, `n=100` janelas, reexecutado de forma independente em `n=45`): **`TOT` `89,03 -> 82,19 ms` (`-7,7%`)**, **`LOG` `55,77 -> 50,01 ms` (`-10,3%`)**, **`PRP` `9,47 -> 7,84 ms` (`-17,2%`)**, `DRW` `23,55 -> 24,09 ms` (`+2,3%`), **`FPS` `11,25 -> 12,19` (`+8,4%`)** e **`+511 KB` de heap livre** (`347/365 -> 858/876 KB`; consistente também em `HERC_HOT=0`: `TOT` `-6,2%`, `PRP` `-45,1%`). Equivalência: `12/12` `[PH]` idênticos (`frame=3000 n=372872 h=E35D670052328793`), `quadro_3000` `0 px diff` (`60a9ab40ac1865b2`), `quadro_2000` apenas os 48 px do dígito `fps_draw` (`10` vs `09`). A flag `-DHERC_MEM_BRANCHED` restaura o caminho legado com branch. *Medição em emulador — aguarda revalidação no N64 NTSC real (8 MB); o layout de RAM guest de 2 MB e os pacotes PS1 em `herc_native_add_prim` continuam camada PS1.*
- **Fatia 3B (25/12, culling de objetos nativo `80045FA4` + remoção de corpo morto em `800459D4`, Item 4.3 — `ares v148`, emulador, modo oculto, som desligado; prova em [`docs/provas/2026-12-25_native_cull.md`](docs/provas/2026-12-25_native_cull.md)):** transcreve `overlays_engine1` `80045FA4` e suas filhas `80068EC0` (`RotMatrixZYX`) e `80068AD0` (`ScaleMatrix`, vetor escala `0x80069CE0`) para C nativo (`-O2`) como `herc_native_80045FA4` em `src/native_hot.c` (`3.476 B` vs `7.280 B` recompilados, `-52,3%`), registrada em `k_n64_dispatch_engine1` e chamada diretamente de `func_800459D4` com 14 registradores vivos. Em `tools/engine1-faceloop.awk`, remove o corpo morto `80045B94..80045F70` e seus 30 `case` do `switch` (`0` chamadas CPS, `0` entradas externas), reduzindo `func_800459D4` de `9.484` para `3.912 B` (`-58,8%`) e `.text` de `overlays_engine1.elf` em `-5.924 B` (`+5.936 B` de heap na DSO; exe principal `+3.552 B` `.text` cruzou página de alinhamento de 16 KiB). Equivalência no `ares v148` (reexecutada de forma independente): `12/12` `[PH]` idênticos (`frame=3000 n=372872 h=E35D670052328793`), `0/81.920` px diff nos quadros 2000/3000 vs `nocull` (`48 px` do dígito `fps_draw` no quadro 2000 vs `d432d0b`, `0 px` no quadro 3000). Desempenho (`HERC_HOT=1`, `n=100`, `p>=500`, auditoria independente com `vbl=0,03 ms`): **`PRP` `7,67 -> 6,98 ms` (`-0,69 ms`, `-8,97%` vs `nocull`; `-11,05%` vs `d432d0b` `7,84 ms`)**, `LOG` `50,45 ms`, `DRW` `24,41 ms`, `RDP` `0,21 ms`, ativo **`82,04 ms`** (`-3,17%` vs `nocull`, empate vs `d432d0b` `82,14 ms`), `TOT` **`82,08 ms`** (execução do trabalhador teve quantização transitória de VBlank em `84,97 ms`), `FPS` `12,20`, `FR` `848/866 KB` (`-16 KB`), zero traps/asserts/`HEAPBAD`. Reversível por `-DHERC_NO_NATIVE_CULL` e `-DHERC_NO_FACELOOP`. *Medição em emulador — aguarda revalidação no N64 NTSC real (8 MB); ainda lê/escreve RAM/scratchpad guest.*
- **Ainda é PS1 (emulado/camada):** a lógica do jogo e o laço de faces são código PS1 recompilado estaticamente (registradores em variáveis locais ou `CPUState`, RAM do PS1 em `g_n64_ram`); a OT/pacotes de GPU do PS1 ainda existem em RAM guest e são lidos por `herc_native_add_prim`; GTE parcialmente nativo. Os números acima são de emulador, não de console.

---

# Hercules Recompiled (Upstream)

A native PC (Windows and Linux) port of the 1997 PlayStation action game *Disney's
Hercules* (all five PAL releases: English, French, German, Italian, Spanish), plus the decompilation work
behind it. The game logic runs unchanged as statically recompiled code; only
the platform layer is replaced: 1080p, true 16:9, HD sprites, level textures
and HUD, a CRT simulation, save states, and a launcher styled after the
game's own title menus (in German, English, French, Spanish and Italian)
that boots straight into the level you pick.

**This repository contains no game data.** You need your own copy of the
game. Every graphic, sound and code byte of the game is read from your disc
image at build or run time, and everything made from it (extracted files,
disassembly, HD texture packs, launcher artwork) stays out of git. The
prebuilt downloads contain the game's program code translated to x86-64, but
no graphics, sound, video or level data: those still come from your disc.
The optional HD texture packs (upscaled from the game's graphics) are
published separately as the [hd-packs](https://github.com/obaidr1/hercules-recompiled/releases/tag/hd-packs)
release; the launcher can also make them from your disc instead.

Fan project, not affiliated with or endorsed by Disney or Sony.

## Download

Prebuilt for players who don't want to build it themselves:

| System | Download |
|--------|----------|
| Windows 10/11 (x64) | [**hercules-recompiled-windows-x64.zip**](https://github.com/obaidr1/hercules-recompiled/releases/latest/download/hercules-recompiled-windows-x64.zip) |
| Linux (x64, glibc 2.35+: Ubuntu 22.04, Debian 12, Fedora 36 or newer) | [**hercules-recompiled-linux-x64.zip**](https://github.com/obaidr1/hercules-recompiled/releases/latest/download/hercules-recompiled-linux-x64.zip) |

Checksums and release notes: [latest release](https://github.com/obaidr1/hercules-recompiled/releases/latest).

1. Unzip into a folder of its own (the archive has no top-level folder).
2. Start `Hercules_Recompiled.exe` (Windows) or `./Hercules_Recompiled` (Linux).
3. On first start, pick your disc image (`.cue` + `.bin`, `.chd`, `.bin`,
   `.img` or `.iso`) of one of the **PAL releases** SCES-00891 (English),
   -00892 (French), -00893 (German), -00894 (Italian) or -00895 (Spanish).
   The US release (SLUS-01029) is not supported. The launcher's
   language picks the release; it asks for that release's disc and remembers
   it (`disc.cfg`, `disc-<id>.cfg`) next to the program.
4. Choose a level in the launcher. Keyboard, mouse and gamepads work; F11
   toggles fullscreen.
5. In the game, **Esc** (gamepad: **Select + Start**) opens the menu:
   HD on/off, CRT picture, 16:9 or 4:3, volume, the controls and more,
   all switched live. Every key is listed in [CONTROLS.md](port/CONTROLS.md).

Windows shows a SmartScreen warning because the program is not signed:
click **More info → Run anyway**.

**Updates come by themselves** (from 0.5.0 on): on start the launcher checks
for a new release, shows its changelog and installs it on request. Settings,
saves, the disc path and the HD graphics stay. *Options → General → Auto
updates* turns the check off. Coming from 0.4.0 or older: unzip the new
download over your existing folder once, so your HD graphics and saves stay.

**HD graphics are downloaded after your first game** (from 0.5.1 on): the
launcher fetches the pack for your release from the
[hd-packs](https://github.com/obaidr1/hercules-recompiled/releases/tag/hd-packs)
release in the background, about 1.6 GB, checked against SHA256SUMS.txt; a
second language then only needs the difference, a few to 40 MB. The
progress shows on the main menu and under *Options → Graphics → HD
graphics*; once done, HD is switched on.

If that release has no pack for your disc, the launcher **makes the pack on your PC,
from your disc**, at low priority: about 4 hours on a laptop CPU, while you
play in the original graphics. It stops when you close the launcher and
continues on the next start. For this it downloads, once, about 400 MB from the official sources, each
checked against a fixed SHA-256: a portable Python
([python-build-standalone](https://github.com/astral-sh/python-build-standalone)),
PyTorch (CPU), [spandrel](https://github.com/chaiNNer-org/spandrel) and
chaiNNer's image helpers, and the upscaling models from their authors'
releases ([IllustrationJaNai](https://github.com/the-database/MangaJaNai),
CC BY-NC-SA 4.0; [HDcube](https://github.com/Venomalia/HDcube)). It needs
6 GB of free disk space while it runs; afterwards only the finished pack
(in `mods/texture-packs/`) stays next to the program.

## Good to know

- **Speed and frame rate.** From 0.5.5 the PAL releases run at the speed of
  the US release (SLUS-01029) by default: 60 Hz timing, so the game takes 30
  steps and draws 30 pictures per second instead of 25. Music and movies keep
  their speed. On a 60 Hz screen every picture now stays exactly two
  refreshes, so the slight stutter of 25 pictures on 60 Hz is gone. For the
  original PAL speed set *General → Game speed → PAL* in the launcher.
  60 fps is not possible: both the PAL and the US game wait a fixed two video
  frames per step, and generated in-between frames (blending, optical flow,
  AI interpolation) were tried and looked worse than the original pictures.
- **Widescreen.** In 16:9 and 21:9 the game draws the extra width itself:
  scenery, far background and the HUD at the screen edges, and from 0.5.4
  also the characters and objects in the side margins. The Hydra arena is
  shown at 16:10 at most, because its walls end there.
- **Privacy.** From 0.5.7 the game writes what happens while you play (items
  collected, levels finished, game overs, difficulty) to
  `hercules_events.jsonl` in the game folder; we use it to add achievements.
  From 0.5.8 it is sent to us to improve the game and to find errors
  automatically, unless you switch it off under *General → Send game data*
  (an answer "no" given in 0.5.7 stays). What is sent: those
  events, the game version, your disc's ID, Windows/Linux and a random number
  made for your installation. No name, no account, no IP address is stored.
  It goes to our own server in Germany and is not shared with anyone.
- **Problems?** Open an [issue](https://github.com/obaidr1/hercules-recompiled/issues)
  with the version (shown in the launcher), your disc's ID (SCES-0089x),
  Windows or Linux, and a screenshot if you can.

## Layout

| Folder | What |
|--------|------|
| [`decomp/`](decomp) | Decompilation of the main executable and the overlays (splat + GCC 2.7.2 / maspsx, byte-identical rebuild), file-format notes (levels, sprites, videos), tools for extraction, HD upscaling and texture packs |
| [`port/`](port) | The PC port, built on [psxrecomp](https://github.com/RetroPortingToolKit/psxrecomp): game configuration, game-specific mods (HD sprites, widescreen, level select, skip intro / direct start, NTSC speed) and the launcher |
| `port/psxrecomp` | Submodule: the upstream framework |
| [`port/patches/psxrecomp`](port/patches/psxrecomp) | Thirty framework changes this port uses that are not upstream (F3/F4 debug overlays and texture-pack tracking across save states; CRT simulation in the GL present path; a hook that lets the game build in its own launcher; a hook for the game's own in-game menu with live settings; the keyboard alongside the gamepad for Player 1; extra builds per disc release sharing one toolchain; a clean debug-server shutdown; the CRT simulation on blended frames; freezing the F4 inspector's picture to mark objects; semi-transparent draws keeping the original texture; NTSC timing for a PAL game as a mod option; the Android build (runtime as an app library, touch controls and their settings, haptics, back gesture, the GL renderer on OpenGL ES 3.2, runtime files installed from the APK); mod calls to return to the launcher and to change the display aspect while running; an aarch64 overlay-toolchain Python for Linux arm64 releases; saving and loading from the game's own menu; touch buttons straight into the pad with a minimum press, also in the low-latency re-sample) |

## Getting started

The five **PAL releases** (SCES-00891 to -00895) work: the root of `port/`
builds the German one, `port/versions/<id>/` each of the others
(`cmake -S versions/<id> -B build-<id>`). US and Japanese versions are not
supported. Tested on Linux (Fedora) and Windows (Wine);
`port/scripts/build_windows.sh` cross-builds the Windows release with MinGW-w64.

Needs GCC/G++, CMake ≥ 3.20, Ninja, pkg-config, git, Python 3 with numpy and
Pillow, and for the launcher PyGObject with GTK 4, libadwaita and
WebKitGTK 6.0.

```sh
git clone --recursive https://github.com/obaidr1/hercules-recompiled
cd hercules-recompiled/port
cd psxrecomp && for p in ../patches/psxrecomp/*.patch; do git apply "$p"; done && cd ..
mkdir -p disc   # copy your dump here, Redump names:
                # "Disneys Hercules Action-Spiel (Germany).cue" + ".bin"
./psxrecomp/tools/ci/build_emitters.sh
python3 psxrecomp/psxrecomp_cli.py generate --config game.toml --project-root . \
    --disc "disc/Disneys Hercules Action-Spiel (Germany).cue"
cmake -S . -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-release --target psx-runtime
python3 launcher/build_assets.py --sd   # launcher art from your disc
./hercules-launcher
```

**Linux arm64** (ARM handhelds, single-board computers): one script matches
your disc(s) to their releases, generates, builds and packages
`dist/hercules-<version>-linux-arm64.zip`. It builds natively on an aarch64
Linux machine; on an x86-64 one it runs itself in an arm64 Debian container
(docker or podman with qemu binfmt).

```sh
git clone --recursive https://github.com/obaidr1/hercules-recompiled
cd hercules-recompiled/port
scripts/build_linux_arm64.sh "/path/to/Disneys Hercules Action-Spiel (Germany).cue"
```

**HD graphics** are made from your disc on your PC (first start of the
launcher asks; about 4 hours on a laptop CPU). They need a Python with torch
and spandrel (e.g. the one bundled with [chaiNNer](https://chainner.app)) and
three upscaling models you download yourself (their licences forbid
redistribution), placed in `~/psx-decomp/models/` (or `$HERC_MODELS`):

- `IllustrationJaNai/4x_IllustrationJaNai_V1_DAT2_190k.pth`
- `Models/HDcube/4xHDCube4Compact.pth`
- `Models/HDcube/4xHDcube-Alpha.pth`

`decomp/tools/hd_pack_build.py` runs the same build from the command line.

## Licenses

The framework in `port/psxrecomp` and the patches against it are under the
PolyForm Noncommercial License 1.0.0 (see the framework's `LICENSE`).
Third-party tools the decomp uses (splat, maspsx, m2c, the GCC 2.7.2 PSX
toolchain) are not included here and keep their own licenses. The repository's
own code has no license file yet.
