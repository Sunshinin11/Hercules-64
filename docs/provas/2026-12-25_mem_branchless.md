# Prova — Fatia 3A (Item 4.4): `n64_mem_*` sem branch para RAM/scratchpad contíguos

- **Data:** 2026-12-25
- **Base:** `main @ ffd5517` (working tree local, **sem commit nem push** — aguardando auditoria do `SUPERVISOR`)
- **Ambiente de execução:** `ares v148 (emulador, modo oculto, som desligado)` (`--settings-file settings_muted.bml` com `Audio/Driver=None`, `Audio/Mute=true`, `Audio/Volume=0.0`, `Nintendo64/ExpansionPak=true`, `CREATE_NO_WINDOW`)
- **Flag de reversão (desligada por padrão):** `-DHERC_MEM_BRANCHED`
- **Flag opt-in de auditoria (desligada por padrão):** `-DHERC_MEM_AUDIT`
- **Arquivos alterados:**
  - `port/n64/include/n64_rt.h` (acessores branchless `n64_mem_off`, fallback `-DHERC_MEM_BRANCHED`, wrappers opt-in `-DHERC_MEM_AUDIT`; `369 CRLF`, `0 LF-only`, `0 CR-only`)
  - `port/n64/src/mem.c` (implementação opt-in `#ifdef HERC_MEM_AUDIT`; `124 CRLF`, `0 LF-only`, `0 CR-only`)
  - `port/n64/src/psyq/libetc.c` (log `[MEM_AUDIT]` apenas sob `#ifdef HERC_MEM_AUDIT`; `333 CRLF`, `0 LF-only`, `0 CR-only`)
  - `port/n64/src/psyq/libgpu.c`: **não modificado**

## 1. Hipótese

Como `g_n64_ram[0..0x1FFFFF]` (2 MB) e `g_n64_scratchpad` (`g_n64_ram[0x200000..0x2003FF]`, 1 KB) são contíguos em memória, o branch condicional `if ((p & (1u << 28)) != 0)` nos 6 acessores inline `n64_mem_read/write_u8/u16/u32` pode ser substituído pelo mapeamento direto sem branch:

```c
static inline __attribute__((always_inline)) uint32_t n64_mem_off(uint32_t addr) {
    return ((addr >> 7) & 0x200000u) | (addr & 0x1FFFFFu);
}
```

- `u8`: `n64_mem_off(addr) ^ 3u`
- `u16`: `n64_mem_off(addr) ^ 2u`
- `u32`: `((addr >> 7) & 0x200000u) | (addr & 0x1FFFFCu)`
- `HERC_PRODUCERS_HOOK` / `HERC_PRODUCERS_HOOK_ALL` preservados (mantendo guarda `((addr & 0x10000000u) == 0u)` para não disparar em scratchpad).

Redução esperada: eliminação de milhares de branches, menor `.text` (melhor pressão de I-cache e mais heap livre ao carregar DSOs), mantendo semântica idêntica para todo acesso válido.

## 2. Etapa 1 — Auditoria prévia de segurança (`-DHERC_MEM_AUDIT`)

- Condição verificada nos 6 acessores (`read`/`write` `u8`/`u16`/`u32`): `((addr & 0x10000000u) != 0u) && ((addr & 0x1FFC00u) != 0u)`.
- Nota técnica: a primeira tentativa com chamada de auditoria inline dentro dos 6 acessores inchou `overlays_engine1.elf` para `1.959.564 B` (`overlays_engine1.dso` = `1,3 MB`), causando `ASSERTION FAILED: temp` em `dlopen` (`dlfcn.c:533`) por falta de heap ao abrir `engine1` (tinha `3.298.552 B` livres; até `vbl=5100 frame=1323`: `scratch=315040 oob=0`).
- Solução: sob `#ifdef HERC_MEM_AUDIT`, os 6 acessores viram wrappers externos compactos em `src/mem.c` (`overlays_engine1.elf` = `1.052.364 B`), sem custo nem símbolos quando a flag está desligada.
- Execução em `ares v148 (emulador, modo oculto, som desligado)` (`mem_audit_r2.log`, cobrindo `overlays_title` → `overlays_engine1` → `overlays_ov1` → Fase 1 até `vbl=19500` / `frame=5575`, muito além de `q=3000`):
  - Em `q≈3000` (`vbl=13500 frame=3022`): `scratch=13.140.086`, **`oob=0`**.
  - Final (`vbl=19500 frame=5575`): **`scratch=34.019.910`**, **`mem_audit_oob=0`**.
  - `0` `MMIO TRAP`, `0` `BAD PC TRAP`, `0` `FATAL`, `0` `ASSERT`, `0` `HEAPBAD`.
  - (Na tentativa anterior `mem_audit.log`, houve 1 travamento transitório do `ares v148` oculto em `vbl=2400 frame=570` com `oob=0`.)

## 3. Etapa 2 — Tamanho de `.text` e `objdump` (branchless vs `-DHERC_MEM_BRANCHED`)

Builds com `HERC_HOT=1`, `HERC_DEFS='[-DHERC_MEM_BRANCHED] -DHERC_OSD_PROF -DHERC_AUTOSTART -DHERC_FIXED_VBL -DHERC_FPSLOG'`:

| ELF | `-DHERC_MEM_BRANCHED` (`.text`) | Branchless (`.text`) | Delta | % |
|---|---:|---:|---:|---:|
| `hercules_n64.elf` | `790.268 B` | `752.860 B` | **`-37.408 B`** | **`-4,7%`** |
| `overlays_engine1.elf` | `1.662.764 B` | `1.274.028 B` | **`-388.736 B`** | **`-23,4%`** |
| `overlays_engine3.elf` | `1.354.168 B` | `1.019.976 B` | **`-334.192 B`** | **`-24,7%`** |
| `overlays_title.elf` | `1.725.428 B` | `1.327.168 B` | **`-398.260 B`** | **`-23,1%`** |
| `overlays_ov1.elf` | `337.936 B` | `253.056 B` | **`-84.880 B`** | **`-25,1%`** |

- Contagem em `build/dso_elf/overlays_engine1.elf`:
  - `lui ..., 0x1000`: **`12.187`** (branched) → **`22`** (branchless).
  - Relocações `g_n64_scratchpad`: **`0`** (`.externs` exporta apenas `g_n64_ram`).
- Exemplo em `ov_00038350_4F361AAF_4C5F778D_func_80045FA4`:
  - **Branched (`0x60ad4`):** `lui t5,0x1000` / `addiu a1,s4,-16` / `and t5,a1,t5` / `beqzl t5,610f8` (+ ramo frio fora de linha; 10 instruções por store com salto).
  - **Branchless (`0x47f50`):** `addiu t6,s3,-16` / `srl t5,t6,0x7` / `and t5,t5,a0` (`a0=0x200000` hoisted) / `and t6,t6,a1` (`a1=0x1FFFFC` hoisted) / `or t5,t5,t6` / `addu t5,v0,t5` (`v0=g_n64_ram` hoisted) / `sw s4,0(t5)`.

## 4. Etapa 3 — Provas no `ares v148 (emulador, modo oculto, som desligado)`

### 4.1 A/B Equivalência (`-DHERC_AUTOSTART -DHERC_FIXED_VBL -DHERC_PRIM_HASH -DHERC_SHOT_FRAMES=2000,3000`)
- `[PH]` (`12` pontos, `frame=250..3000`): **`12/12` idênticos** entre `equiv_branchless`, `equiv_branched` e Fatia 2 (`frame=3000 n=372872 h=E35D670052328793`).
- `shothash.py`:
  - `equiv_branched`: `2000 f87313e45edc7a91`, `3000 60a9ab40ac1865b2` (idêntico à Fatia 2).
  - `equiv_branchless`: `2000 59d744e7bcc70a2b`, `3000 60a9ab40ac1865b2`.
- Diff pixel-a-pixel direto (`320×256`):
  - **`quadro_3000.png`:** **`0` pixels diferentes** (`60a9ab40ac1865b2`).
  - **`quadro_2000.png`:** **`48` pixels diferentes**, restritos exclusivamente ao bbox `x=[14..25] y=[10..17]` — o dígito do contador `fps_draw` (sem `HERC_NO_FPS`): **`10`** (branchless) vs **`09`** (branched/Fatia 2). Todos os outros `81.872` pixels são idênticos.
- `[HEAPBAD]` pré-existente em `HERC_SHOT_FRAMES` (`bloco #0 em 80038354 ... end=801F7FF8`): presente em ambos (`vbl=9454` branchless, `vbl=9462` branched/Fatia 2). `0` `TRAP`/`FATAL`/`ASSERT`.

### 4.2 A/B Desempenho + heap (`-DHERC_OSD_PROF -DHERC_AUTOSTART -DHERC_FIXED_VBL -DHERC_FPSLOG`)

Comparação nas primeiras **`n=100` janelas de gameplay (`p >= 500`)** — cena idêntica nos 4 runs (`p=692,2`, `t=374,3`, `c=181,1`), `0` `HEAPBAD`, `0` `TRAP`, `0` `ASSERT`:

| Run (`n=100` janelas) | `TOT` média (min / med) | `LOG` média (med) | `PRP` média | `DRW` média | `RDP` média | `FPS` média | `FR` min / med |
|---|---:|---:|---:|---:|---:|---:|---:|
| `branched_hot1` | `89,03 ms` (`79,4` / `89,25`) | `55,77 ms` (`55,90`) | `9,47 ms` | `23,55 ms` | `0,19 ms` | `11,25` | `347 / 365 KB` |
| **`branchless_hot1`** | **`82,19 ms`** (`73,9` / `82,25`) | **`50,01 ms`** (`50,00`) | **`7,84 ms`** | `24,09 ms` | `0,20 ms` | **`12,19`** | **`858 / 876 KB`** |
| `branched_hot0` | `95,53 ms` (`86,0` / `95,85`) | `53,80 ms` (`54,05`) | `10,81 ms` | `30,59 ms` | `0,19 ms` | `10,50` | `347 / 365 KB` |
| **`branchless_hot0`** | **`89,63 ms`** (`81,5` / `89,95`) | **`50,94 ms`** (`51,00`) | **`5,93 ms`** | `32,54 ms` | `0,20 ms` | **`11,25`** | **`858 / 876 KB`** |

Deltas (`branchless` vs `branched`, `n=100`):
- **`HERC_HOT=1`:** `TOT` **`-6,84 ms (-7,7%)`**, `LOG` **`-5,76 ms (-10,3%)`**, `PRP` **`-1,63 ms (-17,2%)`**, `DRW` `+0,54 ms (+2,3%)`, `FPS` **`+0,94 (+8,4%)`**, `FR` **`+511 KB` (min e mediana)**.
- **`HERC_HOT=0`:** `TOT` **`-5,90 ms (-6,2%)`**, `LOG` **`-2,86 ms (-5,3%)`**, `PRP` **`-4,88 ms (-45,1%)`**, `DRW` `+1,95 ms (+6,4%)`, `FPS` **`+0,75 (+7,1%)`**, `FR` **`+511 KB` (min e mediana)**.

Totais completos coletados em cada log (sem truncar):
- `branched_hot1` (`n=104`): `tot=89,02`, `log=55,77`, `prp=9,47`, `drw=23,55`, `fps=11,25`, `free=347/365 KB`
- `branchless_hot1` (`n=245`): `tot=82,60`, `log=50,36`, `prp=7,85`, `drw=24,14`, `fps=12,12`, `free=858/858 KB` (estável em 858 KB sem vazamento)
- `branched_hot0` (`n=102`): `tot=95,52`, `log=53,80`, `prp=10,81`, `drw=30,58`, `fps=10,50`, `free=347/365 KB`
- `branchless_hot0` (`n=266`): `tot=90,04`, `log=51,38`, `prp=5,95`, `drw=32,49`, `fps=11,18`, `free=858/858 KB` (estável em 858 KB sem vazamento)

**Observações honestas:**
- O ganho é consistente em **ambos** `HERC_HOT=1` e `HERC_HOT=0`, mas foi medido no `ares v148 (emulador, modo oculto, som desligado)`. A confirmação no **Nintendo 64 NTSC real (8 MB)** deve ser feita após commit.
- O fato de `branchless_hot0` atingir `PRP=5,93 ms` (vs `7,84 ms` em `hot1`) enquanto `hot1` mantém `DRW=24,09 ms` (vs `32,54 ms` em `hot0`) indica que regenerar `hot_*.ld` para o novo layout branchless é um próximo passo promissor (fora do escopo desta fatia).

### 4.3 Build limpo (`HERC_DEFS=''`, `HERC_HOT=1`, branchless padrão)
- `mips64-elf-size build/hercules_n64.elf`: `text=744860 data=44732 bss=3343664 dec=4133256 hex=3f1188` (`-37.440 B` de `.text` vs build limpo da Fatia 2 `782300`).
- `build/hercules_n64.z64`: `63.127.552 B` (vs `64.503.808 B` da ROM anterior).
- Símbolos `osd_prof` / `mem_audit` em `hercules_n64.elf`: **`0`**.
- SHA-256 `build/hercules_n64.z64`: `e778c005b162000864d4cc9c1b6d813e37a2746c4fd443ac81054e91e07dabc8`
- SHA-256 `build/hercules_n64.elf`: `eaa165b55019a5ea0e899785f6c370f5d67c68275881bb0a4380c4570fd0acdb`
