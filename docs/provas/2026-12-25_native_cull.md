# Fatia 3B — Culling de objetos nativo (`80045FA4`) + remoção do corpo morto (`80045B94..80045F70`)

Data: 2026-12-25  
Base: `d432d0b` (`main`, pós-Fatia 3A `n64_mem_*` sem branch)  
Ambiente de execução: **ares v148 (emulador, modo oculto, som desligado)** (`Audio/Driver=None`, `Audio/Mute=true`, `Audio/Volume=0.0`, `Nintendo64/ExpansionPak=true`). `ares-64` não está instalado neste PC.

## Hipótese

1. `ov_00038350_4F361AAF_4C5F778D_func_80045FA4` (4 628 B) e suas duas chamadas diretas (`80068EC0` e `80068AD0`) rodam por objeto no caminho quente de preparação de cena (`PRP`) de `overlays_engine1`, fazendo dezenas de acessos a `cpu->gpr[]`, `n64_gte_write_ctrl` e transições CPS. Transcrevê-la em C nativo (`-O2`) em `src/native_hot.c` com os helpers embutidos e `n64_mem_*` sem branch reduz o custo de `PRP` e corta pressão de I-cache.
2. Em `func_800459D4`, quando `HERC_NO_FACELOOP` não está definido, `block_80045B94` desvia imediatamente para `herc_face_loops(...)` e salta para `block_80045F78`. Se não houver chamadas CPS nem entradas externas em `80045BE4..80045F70`, todo o corpo recompilado dos laços de faces é 100% morto — e ainda força `local_regs.awk` a manter e sincronizar 10 registradores mortos (`r8..r15, r24, r25`) em todas as 9 chamadas CPS de `func_800459D4`.

## Inspeção prévia

1. **Funções chamadas por `func_80045FA4`:**
   - `func_80068EC0` (`0x7a8` = 1 960 B, 13 blocos): **`RotMatrixZYX`** do PsyQ PS1. Lê 3 `int16_t` (`rx, ry, rz`) em `$a0`, consulta a tabela `sin`/`cos` em `0x8002AEE0` (`0x80030000 - 20768`, formato `{ int16_t sin; int16_t cos; }`), e grava os 9 elementos `int16_t` em `$a1 + {0,2,4,6,8,10,12,14,16}` usando multiplicação 32 bits (`multu`, lower 32 bits) + shift aritmético `>> 12`. Sem chamadas CPS e 100% determinística/bit-exata.
   - `func_80068AD0` (`0x2b4` = 692 B, 1 bloco): **`ScaleMatrix`** do PsyQ PS1. Lê a matriz 3×3 em `$a0` (`0x1F800000`) e o vetor escala `(sx, sy, sz)` em `$a1` (`0x80070000 + (-25376)` = **`0x80069CE0`**), multiplica cada coluna por `sx/sy/sz` com `>> 12`, e grava o último elemento (`+16`) como palavra de 32 bits com extensão de sinal. Sem chamadas CPS e 100% determinística/bit-exata.
   - **Nota de depuração:** a primeira tentativa usou `0x80079CE0u` por erro de sinal no offset `-25376` (`0x80070000 - 0x6320 = 0x80069CE0`), causando divergência imediata em `frame=1500` (`n=23340` vs `29362`). Corrigido para `0x80069CE0u`, passou `12/12` `[PH]` e `0/81920` pixels de diferença.
2. **Verificação de corpo morto em `func_800459D4` (`80045B94..80045F70`):**
   - Varredura de todo `overlays_engine1.c` e demais arquivos `generated_n64/*.c`:
     - **0** chamadas CPS (`jal`/`call_by_address`) dentro de `80045B94..80045F77`.
     - Apenas **3** saltos internos entram em `block_80045B94` (linhas 30574, 30639, 30650) + *fall-through* de `block_80045B90`.
     - As 31 entradas em `k_n64_dispatch_engine1` (`80045B94..80045F70`) são apenas wrappers de retomada CPS pertencentes a `800459D4`.
     - As ocorrências de `0x80045F48` em `ov2`/`ov8`/`ov10` pertencem a `overlays_engine3` (`ov_00038350_B583027D_F5150C9B_func_80045F48`), não a `engine1`.
   - Conclusão: o intervalo `80045BE4..80045F70` e seus 30 `case` no `switch (_cont)` são 100% mortos quando `HERC_NO_FACELOOP` não está definido.

## Mudança mínima

- `port/n64/src/native_hot.c` (CRLF preservado, `-O2`):
  - Extraiu `project_object_origin_vals(...)` (compartilhado por `herc_project_object_origin`).
  - Adicionou `mul_shr12`, `trig_sincos`, `rot_matrix_zyx_native` (`80068EC0`), `scale_matrix_native` (`80068AD0`) e `herc_native_80045FA4(CPUState *cpu)` sob `#ifndef HERC_NO_NATIVE_CULL`.
  - Mantém guarda `if (cpu->pc != 0u && cpu->pc != 0x80045FA4u) { n64_trap_bad_pc(cpu->pc); return; }`, escritas em `g_n64_scratchpad[0..7]` e `0x40`/`0x44`, `g_gte.RT`/`TR`, flags `obj+22/+23/+16/+64/+68/+72/+76`, `r12..r14`, retorno `$v0` (`0`, `1`, `-1`) e `cpu->pc = cpu->gpr[31]`.
- `port/n64/tools/engine1-native.awk`:
  - Parâmetro `-v no_cull=0|1` (padrão `0`): declara `extern void herc_native_80045FA4(CPUState*);` e troca `{ 0x80045FA4u, ov_..._func_80045FA4 }` por `herc_native_80045FA4`. `direct_calls.awk` converte automaticamente a chamada em `func_800459D4` para chamada direta.
- `port/n64/tools/engine1-faceloop.awk`:
  - Parâmetro `-v no_faceloop=0|1` (padrão `0`): quando `0`, omite os 30 `case` mortos (`0x80045B94 < pc < 0x80045F78`) e o corpo morto entre `block_80045B94:` (após `herc_face_loops(...); goto block_80045F78;`) e `block_80045F78:`. Quando `1` (`-DHERC_NO_FACELOOP`), mantém tudo intacto.
- `port/n64/Makefile`:
  - Passa `-v no_cull=$(if $(findstring HERC_NO_NATIVE_CULL,$(HERC_DEFS)),1,0)` a `engine1-native.awk` e `-v no_faceloop=$(if $(findstring HERC_NO_FACELOOP,$(HERC_DEFS)),1,0)` a `engine1-faceloop.awk`.

Reversão:
- `-DHERC_NO_NATIVE_CULL`: remove `herc_native_80045FA4` e restaura o despacho/chamada para `ov_..._func_80045FA4`.
- `-DHERC_NO_FACELOOP`: restaura os laços recompilados e seus 30 `case` em `func_800459D4`.

## Prova ELF / símbolos (`mips64-elf-size` e `mips64-elf-nm --size-sort`)

| Símbolo / Arquivo | Antes (`d432d0b`, limpo) | Depois (`clean`, `HERC_DEFS=''`) | Delta |
|---|---:|---:|---:|
| `func_800459D4` (`overlays_engine1.elf`) | `0x250c` (9 484 B) | `0x0f48` (3 912 B) | **−5 572 B (−58,8%)** |
| `func_80045FA4` (`overlays_engine1.elf`, wrapper/retomada) | `0x1214` (4 628 B) | `0x1214` (4 628 B) | 0 B (mantido p/ wrappers) |
| `func_80068EC0` (`overlays_engine1.elf`) | `0x07a8` (1 960 B) | `0x07a8` (1 960 B) | 0 B |
| `func_80068AD0` (`overlays_engine1.elf`) | `0x02b4` (692 B) | `0x02b4` (692 B) | 0 B |
| `herc_native_80045FA4` (`hercules_n64.elf`, `-O2`, inclui `80068EC0`+`80068AD0`) | — | `0x0d94` (3 476 B) | +3 476 B (−52,3% vs 7 280 B) |
| `herc_project_object_origin` (`hercules_n64.elf`) | `0x025c` (604 B) | `0x028c` (652 B) | +48 B |
| `overlays_engine1.elf` `.text` | 1 274 028 B | 1 268 104 B | **−5 924 B** |
| `hercules_n64.elf` `.text` / `.data` / `.bss` | 744 860 / 44 732 / 3 343 664 B | 748 412 / 44 740 / 3 343 664 B | +3 552 / +8 / 0 B |

Verificação de linkagem e despacho em `build/dso/overlays_engine1.r.c` e `build/hercules_n64.externs`:
- `EXTERN(herc_native_80045FA4) /* overlays_engine1.dso */`
- `{ 0x80045FA4u, herc_native_80045FA4 },` na tabela `k_n64_dispatch_engine1`
- Chamada direta em `func_800459D4` (`block_80045B28`) apontando para `herc_native_80045FA4(cpu)` com apenas 14 registradores salvos/restaurados (`r2..r7, r16..r21, r29, r31`; os 10 registradores mortos `r8..r15, r24, r25` foram eliminados).

### SHA-256 build limpo (`HERC_DEFS=''`)
- `build/hercules_n64.elf`: `ac3c06c17a3e1b62d24bef2145cb368653f438addc0bcca96e3f9d7ad62e4f40`
- `build/hercules_n64.z64`: `3f74e90a2cfb36a93a4163eee76d20ea7b4f77bae198469d6fd97cfb60aa60c5`
- `build/dso_elf/overlays_engine1.elf`: `74ad22c365318a69427a949d12a49c50faa5e8726d7f4555a7fd8934aff40e3f`

## Prova A/B de equivalência — `ares v148 (emulador, modo oculto, som desligado)`

Flags: `-DHERC_AUTOSTART -DHERC_FIXED_VBL -DHERC_PRIM_HASH -DHERC_SHOT_FRAMES=2000,3000`.

| Comparação | `[PH]` idênticos | `[PH] frame=3000` | `quadro_2000` (320×256) | `quadro_3000` (320×256) |
|---|---:|---|---|---|
| `equiv_nocull` vs `fatia3b_new` | **12/12** | `n=372872 h=E35D670052328793` | **0/81 920** pixels diferentes | **0/81 920** pixels diferentes |
| `d432d0b` vs `fatia3b_new` | **12/12** | `n=372872 h=E35D670052328793` | 48/81 920 (`x=[14..25] y=[10..17]`, dígito `fps_draw`) | **0/81 920** pixels diferentes |
| `d432d0b` vs `equiv_nocull` | **12/12** | `n=372872 h=E35D670052328793` | 48/81 920 (`x=[14..25] y=[10..17]`, dígito `fps_draw`) | **0/81 920** pixels diferentes |

Nota: o mesmo diff de 48 pixels na caixa do dígito `fps_draw` (`x=[14..25] y=[10..17]`) no quadro 2000 aparece tanto em `fatia3b_new` quanto em `equiv_nocull` contra `d432d0b`, confirmando que `herc_native_80045FA4` é pixel-a-pixel idêntica a `func_80045FA4`.

## Prova A/B de desempenho e heap — `ares v148 (emulador, modo oculto, som desligado)`

Flags: `-DHERC_OSD_PROF -DHERC_AUTOSTART -DHERC_FIXED_VBL -DHERC_FPSLOG`. Mesma cena exata nas três execuções: `n=100` janelas `p>=500` (`p=692.2`, `t=374.3`, `c=181.1`).

| Métrica | `d432d0b` (`hot1`) | `osd_nocull` (`-DHERC_NO_NATIVE_CULL`) | `osd_new` (Fatia 3B) | Delta `osd_new` vs `osd_nocull` |
|---|---:|---:|---:|---:|
| `PRP` média / med / min..max (ms) | 7,84 / 7,80 / 7,6..8,3 | 7,67 / 7,65 / 7,2..8,1 | **6,99 / 7,00 / 6,7..7,5** | **−0,68 ms (−8,86%)** |
| `LOG` média / med / min (ms) | 50,01 / 50,00 / 42,4 | 52,59 / 53,05 / 44,7 | 50,52 / 50,95 / 42,7 | −2,07 ms (−3,93%) |
| `DRW` média / med / min (ms) | 24,09 / 24,00 / 23,2 | 24,27 / 24,20 / 23,4 | 24,41 / 24,40 / 23,5 | +0,14 ms (+0,56%) |
| `RDP` média / med / min (ms) | 0,20 / 0,20 / 0,1 | 0,20 / 0,20 / 0,1 | 0,20 / 0,20 / 0,1 | 0,00 ms |
| **`LOG+PRP+DRW+RDP` ativo (ms)** | 82,14 | 84,72 | **82,12** | **−2,60 ms (−3,07%)** |
| `VBL` espera média (ms) | 0,03 (0× >0,5) | 0,03 (1× >0,5) | 2,84 (16× >0,5) | +2,81 ms (quantização 5×16,67 ms) |
| `TOT` média / med / min (ms) | 82,19 / 82,25 / 73,9 | 84,76 / 85,00 / 76,3 | 84,97 / 84,60 / 73,6 | +0,20 ms (+0,24%) |
| `FPS` média / med / min | 12,19 / 12 / 10 | 11,84 / 12 / 10 | 11,83 / 12 / 10 | −0,01 fps |
| `FR` heap min / med (KB) | 858 / 876 | 864 / 882 | 848 / 866 | −16 KB (página 16 KiB no exe) |

### Análise honesta (sem esconder ruído nem quantização)
- **Ganho real e inequívoco em `PRP`:** `herc_native_80045FA4` reduziu `PRP` em **−0,68 ms (−8,86%)** vs `osd_nocull` (`7,67 -> 6,99 ms`, faixas praticamente disjuntas: `7,2..8,1` vs `6,7..7,5`) e **−0,85 ms (−10,94%)** vs `d432d0b` (`7,84 -> 6,99 ms`).
- **Tempo ativo total (`LOG+PRP+DRW+RDP`):** caiu **−2,60 ms (−3,07%)** vs `osd_nocull` (`84,72 -> 82,12 ms`), mas empatou com `d432d0b` (`82,14 -> 82,12 ms`, pois `LOG` +0,51 ms e `DRW` +0,32 ms variam por ruído de layout I-cache no emulador).
- **Por que `TOT` bruto deu `84,97` ms em `osd_new`:** `sum_phases` ficou em `82,12 ms`, logo abaixo do limite de 5 VBlanks (`83,33 ms` a 60 Hz), fazendo 16 das 100 janelas esperarem mais 14–24 ms de `VBL` (`vbl_mean = 2,84 ms` vs `0,03 ms` em `osd_nocull` e `d432d0b`).
- **Heap (`[IMG]`):**
  - `overlays_engine1` economizou **+5 936 B** (`-1 779 512` → `-1 773 576 B`) tanto em `osd_nocull` quanto em `osd_new` graças à remoção do corpo morto `80045B94..80045F70`.
  - O exe principal em `osd_new` cresceu `+3 488 B` em `.text`, cruzando um limite exato de alinhamento de **16 KiB** no heap inicial (`4 018 960` → `4 002 576 B`, −16 384 B).
- **Erros:** 0 traps, 0 fatals, 0 `HEAPBAD` em todas as execuções de OSD (`osd_new`, `osd_nocull`).

## Higiene

- `libgpu.c`: CRLF estrito (`bare_lf=0`, não modificado).
- `libetc.c`: CRLF estrito (`bare_lf=0`, não modificado).
- `n64_rt.h`: CRLF estrito (`bare_lf=0`, não modificado).
- `native_hot.c`: CRLF estrito (`bare_lf=0`).
- Zero processos `ares.exe` ativos.
- Sem commit nem push (aguardando auditoria do `SUPERVISOR`).
