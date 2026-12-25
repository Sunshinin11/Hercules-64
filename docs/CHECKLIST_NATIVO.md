# Checklist Nativo — Hercules 64 (`port/n64/`)

Fonte da verdade do estado de cada camada PS1 no port nativo de Nintendo 64 (`SCES-00891`).

> **Nota de ambiente:** `ares-64` (`ares-test`) **não** está instalado localmente neste PC. As provas executadas a partir de 2026-12-24 usam **`ares v148 (emulador, modo oculto, som desligado)`** (`--settings-file settings_muted.bml`, `Audio/Driver=None`, `Audio/Mute=true`, `Audio/Volume=0.0`, `CREATE_NO_WINDOW`). Números de emulador não substituem perfil em console real.

Legenda de estado:
- `PS1` — ainda depende de camada/layout do PlayStation original.
- `parcial` — parte migrada para código/hardware N64 nativo, com caminho ou dados PS1 remanescentes.
- `nativo-provado` — executado via subsistema N64 nativo (`libdragon` / VR4300 / RSP / RDP / VI), com prova reproduzível auditada.
- `bug aberto` — falha reproduzida e documentada, aguardando fatia própria.

## Camadas PS1 e estado atual

| # | Camada / Subsistema | Estado | Detalhe honesto | Prova / Referência |
|---|---|---|---|---|
| 1 | **CPU guest (`CPUState` + despacho por PC)** | `PS1` | Lógica recompilada estaticamente usa `CPUState`, registradores em locais/memória e despacho por endereço (`direct_calls.awk`, `local_regs.awk`, `HERC_SHARED_SPILL`, `HERC_ENTRY_PC0`). | `README.md` (rodadas 1–3b); `port/n64/Makefile` |
| 2 | **RAM guest (`g_n64_ram`, 2 MB) e acessores `n64_mem_*`** | `PS1` | Mapa inline sem traps de faixa/MMIO (F2), mas a RAM de 2 MB do PS1 e o scratchpad ainda existem como buffer guest; `herc_native_add_prim` lê pacotes PS1 da RAM guest. | `port/n64/PLANO_ZERO_EMULACAO.md` (F2); `README.md` |
| 3 | **GTE (projeção geométrica)** | `parcial` | Build padrão usa `NATIVE_GTE=1` (projeção VR4300 em `src/native_hot.c` + `tools/native-points.awk` / `tools/gte-rtps.awk`), mas `HERC_LEGACY_GTE` / `NATIVE_GTE=0` ainda existem e `herc_project_object_vertex` opera em float serial. | `README.md` (F4, rodada 3b) |
| 4 | **Laço de faces de `engine1` (`800459D4`)** | `parcial` | Blocos FT4/GT4 (`80045B94..80045F70`) reescritos em C nativo compacto (`src/herc_faceloop.c`), mas ainda leem/escrevem RAM guest e preservam fallback PS1 (`HERC_NO_FACELOOP=1`). | `README.md` (rodada 2) |
| 5 | **GPU / Ordering Table (OT) / emissão de primitivas** | `parcial` | F5c + rodadas 3/3b usam OT nativa com registros de 64 B alinhados a 16 B, `herc_emit_tex_tri_w` / `herc_emit_tex_quad_w`, fast paths de cache e `CDX`. Ainda restam comandos de modo PS1 (~5–5,5/quadro nas fases 1/2, 4 pacotes de estado na entrada da fase 1) e leitura dos pacotes PS1 em RAM guest. | `README.md` (F5c, rodadas 3/3b) |
| 6 | **VRAM PS1 (`s_vram`, 1 MB) e texturas/CLUTs** | `PS1` | `s_vram`, `LoadImage`/`MoveImage`/`StoreImage`/`ClearImage` e conversão/cache de blocos de textura e paletas em runtime ainda existem (sem migração offline completa F6). | `port/n64/PLANO_ZERO_EMULACAO.md` (F6); `port/n64/src/psyq/libgpu.c` |
| 7 | **Overlays / DSO dinâmicos (`dlopen`/`dlclose`)** | `parcial` | As 14 imagens foram separadas em `.dso` (F1, um slot de engine + um slot de overlay), mas há **bug aberto** na volta ao título (linha 12). | `port/n64/src/overlays.c`; `docs/provas/2026-12-24_fmv_oom.md` §4.3 |
| 8 | **Disco / CD por LBA (`libcd.c`, `cd_pack.bin`)** | `PS1` | `SCES_008.91_full_00.c` ainda traduz LBA na fronteira `libcd.c` usando `cd_pack.bin` (LZ4), em vez de IDs de arquivo nativos (F7 pendente). | `README.md`; `port/n64/PLANO_ZERO_EMULACAO.md` (F7) |
| 9 | **Áudio SPU / SEQ / VAB / reverb** | `PS1` | Sem barramento de reverb nativo; camada `libspu`/`libsnd` não é declarada 100% nativa. | `README.md` |
| 10 | **Áudio XA** | `parcial` | Apenas como assets convertidos offline do disco PS1 (não testado em audição real nesta auditoria; `ares v148` rodou com som desligado). | `README.md` |
| 11 | **FMV / vídeos (`port/n64/src/movies.c`) — Fatia 1** | `nativo-provado` | Reprodução via `video_open` (`.buffered_pics = 0`) + `yuv_blitter_new_fmv` (RDP/RSP) nos framebuffers estáticos `s_movie_fb[2]` (`320x240`, sem `display_init`), áudio nativo em `18900 Hz` (todos os 27 `.wav64` verificados), restauração de `vi_set_dedither` / `vi_set_aa_mode` / `vi_set_yscale` e guarda de RAM (`is_memory_expanded()` + `768 KiB`). Flag `-DHERC_FMV_LEGACY` preservada. **Ressalva honesta:** assets `.h264`/`.wav64` são convertidos offline do disco PS1; apenas os 3 vídeos de abertura (`mv21538`, `mv22625`, `mv24992`) foram executados fim-a-fim no `ares v148` (som desligado), `heap_f1` subiu de `435.592 B` para `954.024 B` (`+518.432 B`), `heap_min=915.616 B`, `delta=0`, A/B Fase 1 `12/12` `[PH]` e `shothash` `2000`/`3000` idênticos. `MV/MT3.` (`mv126664`) íntegro na extração (`2193` frames, `rc=0`). **`mv83634` não disparou automaticamente** até `vbl=18000` e 4 MB falha no boot (`N64_ROM_EXPANSIONPAK = required`). | [`docs/provas/2026-12-24_fmv_oom.md`](provas/2026-12-24_fmv_oom.md) |
| 12 | **Bug fora do escopo: retorno `EX/ENGINE1.+OV/OV1. -> EX/TITLE.`** | `bug aberto` | Ao retornar da demo para `EX/TITLE.`, `load_dso_slot` em `port/n64/src/overlays.c` fecha apenas `s_engine_curr` (`overlays_engine1`), deixando `s_overlay_curr` (`overlays_ov1`) carregado. O `dlopen` de `overlays_title` então aborta com `ASSERTION FAILED: buf` (`src/asset.c:296`, `asset_loadfd`, `Out of memory`). | [`docs/provas/2026-12-24_fmv_oom.md`](provas/2026-12-24_fmv_oom.md) §4.3; `port/n64/src/overlays.c` |
| 13 | **Perfil em hardware real / OSD CP0 (`-DHERC_OSD_PROF`) — Item 4.2 (Fatia 2)** | `parcial` | **Provado no emulador, aguardando medição no console real.** Auditoria estática das hipóteses (Expansion Pak/RAM, acessos uncached, RDP/TMEM/VI, sincronização e cache) e painel OSD via `C0_COUNT()` com partição disjunta (`LOG + PRP + DRW + RDP + VBL ≈ TOT`), `RAM`, `FR` (1×/janela) e `P/T/C`, opt-in (`0` símbolos `osd_prof` no build limpo). Reexecutado em `ares v148 (emulador, modo oculto, som desligado)`: equivalência desligado idêntica (`[PH frame=3000 n=372872 h=E35D670052328793]`, `shothash` `2000`/`3000`), OSD ligado com `OVF=0`, `RAM=8M`, `MAX_DIFF=0,20 ms (0,78%)`, `free` estável em `365 KB` (30 janelas finais) e PNGs `2000`/`3000` idênticos ao log. **Ressalva honesta:** a causa da diferença de ~4× no console real ainda **não** foi medida em hardware. | [`docs/provas/2026-12-24_osd_prof.md`](provas/2026-12-24_osd_prof.md) |

## Próximas verificações pendentes

- Corrigir o bug de `overlays_ov1` não descarregado em `EX/ENGINE1.+OV/OV1. -> EX/TITLE.` (fatia própria).
- Validar áudio FMV/XA com audição real e reproduzir `mv83634` / `mv126664` (`MV/MT3.`) no emulador/console.
- Rodar a ROM de diagnóstico compilada com `-DHERC_OSD_PROF` em **hardware real N64** para medir a causa da diferença de ~4× (não medida apenas em emulador).
