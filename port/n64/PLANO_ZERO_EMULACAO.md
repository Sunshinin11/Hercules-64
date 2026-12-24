# Hercules N64: plano para liberar RAM e remover a emulação do PS1

Regra do projeto: **nenhuma emulação do console original em runtime**. O N64 executa o jogo (código recompilado) e usa o próprio hardware (RDP, RSP, PI, VI) para vídeo, áudio, entrada e armazenamento. Este plano vale para o branch `n64`. Cada fase vira um commit. Nada aqui é meta de FPS: FPS só é reportado depois de medido.

## 1. Estado medido (24/11/2026)

### RAM (ELF de teste, 8 MB com Expansion Pak)

| Item | KB | Observação |
|---|---:|---|
| `.text` | 3.602 | engine1 870, título 872, engine3 704, ov1–ov11 ~1.500, runtime ~70 |
| `.rodata` | 405 | tabelas de despacho por PC ~310 |
| `g_n64_ram` | 2.048 | RAM do PS1 (inclui o código MIPS original, que não executa) |
| `s_vram` | 1.024 | VRAM do PS1 simulada |
| `s_fb_pixels` | 320 | 2 framebuffers 320x240x16 (legítimo) |
| `s_tex_cache` + mapas/paletas | ~330 | só existem por causa da VRAM simulada |
| outros bss | ~110 | caches de CD e de despacho |
| **Heap livre** | **~35–80** | |

No PS1 só uma imagem (engine + um overlay) fica residente. Aqui as 14 ficam ao mesmo tempo. O código gerado é ~3x o MIPS original (engine1: ~294 KB → 870 KB) porque cada instrução vira acesso ao `CPUState` e chamada `n64_mem_*`.

### Camadas de emulação ainda presentes

1. CPU virtual: `CPUState` em memória, trampolim, despacho por PC (`psx_game_find_entry`, cache de 4096 entradas, `n64_overlay_dispatch`).
2. Memória do PS1: `n64_mem_*` com teste de faixa e trap de MMIO (hoje congela em silêncio).
3. GTE em C (`gte.c`). Uso real: **36 funções no engine1, 31 no engine3, 19 no título**, só 4 comandos (`rtps`, `rtpt`, `nclip`, `mvmva`). No engine1, a projeção já foi trocada por float nos commits de 24/11 (`engine1-native.awk`, `native_hot.c`).
4. VRAM do PS1 (`s_vram`, `LoadImage`/`MoveImage`/`StoreImage`/`ClearImage` copiando pixels) e decodificação de textura por quadro.
5. GPU do PS1: OT em RAM guest, `DrawOTag`, `draw_primitive` interpretando códigos de pacote.
6. Overlays detectados por assinatura de memória (`n64_check_dirty_images`).
7. Disco por LBA (`libcd.c`, `cd_pack.bin`).

Conteúdo ausente (não é emulação, mas é regressão): áudio mudo (`libspu`/`libsnd`), filmes MDEC e XA pulados.

### Desempenho (medidor `[FPS]`, ROM de teste, Ares oculto, HEAD `b275c32`)

Menus 14 FPS. Começo da fase 5–7 FPS (o usuário vê ~6). Não há número "típico de jogabilidade": medir sempre por cena.

## 2. Alvo de RAM

| Fase | Libera (estimativa, a confirmar) | Heap livre esperada |
|---|---:|---:|
| F1 imagem ativa por vez | ~2.600 KB | ~2,6 MB |
| F6 sem VRAM/cache de textura | ~1.100 KB líquidos | ~3,7 MB |
| F2/F3 código mais enxuto e sem tabelas | 30–50% do código (hipótese) + ~310 KB de tabelas | a medir |

Meta: heap livre acima de 3 MB sem perder nada de conteúdo.

## 3. Fases

Cada fase: mudar → compilar → rodar a sequência de teste → comparar com a base → commitar com os números. Se qualquer critério falhar, reverter só aquela fase e anotar o motivo no fim deste arquivo.

### F0 – Base e instrumentação
- Série `[FPS]` por cena do HEAD, com autostart (`-DHERC_AUTOSTART=1 -DHERC_FPSLOG=1`).
- Traps ruidosos nas builds de teste (`HERR` ligado em `HERC_FPSLOG`): imprimir PC, `ra` e endereço antes de congelar.
- Investigar o congelamento do início do jogo: o log da base parou após ~31 s. Descobrir se é trap, laço de espera do jogo (VSync/CdSync) ou outra causa **antes** de otimizar mais.

### F1 – Uma imagem por vez (libera RAM sem tocar na lógica)
1. Compilar cada imagem (`overlays_engine1`, `engine3`, `title`, `ov1..ov11`) como DSO libdragon (`n64dso`, `dso.ld`; o SDK já tem as ferramentas). O executável principal exporta os símbolos do runtime (`n64_mem_*`, `g_n64_ram`, `herc_*`, `n64_gte_*`).
2. Cada DSO contém suas funções e a sua tabela de despacho; `n64_overlay_dispatch` passa a usar ponteiros trocados na troca de imagem.
3. Trocar a imagem com `dlopen`/`dlclose` quando a assinatura de engine/overlay mudar (hoje feito em `n64_check_dirty_images`).
4. Validar: troca título → engine → fase → menu → fase sem vazar heap; `dlclose` libera; tempo de carga medido.
- Risco: relocações e chamadas entre imagens e o executável base. Se o DSO não servir, alternativa: paginação manual de código por overlay do linker.
- Critério: mesma sequência de teste chega à jogabilidade, sem trap, heap livre ≥ 2 MB.

### F2 – Memória sem emulação de faixa
- Mapa único, acesso direto e inline; sem teste de faixa nem trap de MMIO (verificado: o código gerado não toca registradores 0x1F801xxx).
- Pré-requisito: folga de RAM da F1, porque o inline aumenta o código.
- Medir tamanho do ELF e FPS por cena.

### F3 – Registradores locais e chamadas diretas
- Pós-processador `tools/lower_gen.py` no Makefile (substitui o `sed`): registradores do guest viram variáveis locais da função, carregadas na entrada e gravadas antes de chamadas e retornos.
- Chamada direta entre funções recompiladas (sem voltar ao trampolim); despacho por tabela só para saltos indiretos.
- Remove: tabelas de despacho (~310 KB), cache de despacho, `psx_game_find_entry`.

### F4 – GTE removida
- Estender ao engine3 e ao título o que existe no engine1: biblioteca nativa de projeção (`rtps`/`rtpt`/`mvmva`/`nclip`) em float, aplicada por patch nas funções geradas.
- Teste diferencial em build de debug: executar a GTE antiga e a nova nas mesmas entradas e contar divergências acima de 1 pixel.
- No fim, `gte.c` deixa de ser linkado.

### F5 – Desenho nativo
- Nas funções de geometria (as ~25 maiores com GTE por engine), no ponto em que o pacote ficaria completo, chamar `herc_emit_*` que gera o triângulo/sprite já no formato do RDP, no estilo `psyx_rdp` do Driver 2.
- OT nativa: o sort por profundidade é algoritmo do jogo e permanece, mas como lista de buckets de primitivas nativas (não pacotes PS1 na RAM guest).
- Remove `DrawOTag`, `draw_primitive`, `herc_tex_pass` por pacote e a reinterpretação de códigos GPU.

### F6 – Texturas offline, sem VRAM
- Passada de captura: registrar cada `LoadImage` (origem, retângulo, bpp, CRC dos dados). O repositório já tem toolchain de pacote de texturas por hash (`decomp/tools/*texpack*`, `pack_rekey.py`, `xxh3.py`).
- Builder: converter cada textura e CLUT para blocos prontos de TMEM no DFS.
- Runtime: `LoadImage` vira registro (retângulo → bloco no ROM), sem cópia para VRAM; blocos entram na TMEM por DMA. CLUTs em tabela pequena.
- Casos especiais (`MoveImage`/`StoreImage`/cópias do framebuffer, fades): tratar um a um com buffers de região.
- Remove: `s_vram` (1 MB), decodificação por quadro, caches de bloco e de paleta.

### F7 – Disco e overlays nativos
- Carga por identificador de arquivo em vez de LBA; imagem ativa decidida pelo carregador, sem assinatura de memória.

### F8 – Áudio e filmes
- Converter VAB/SEQ offline para o mixer do libdragon (sequenciador nativo, amostras VADPCM); filmes MDEC/XA para formato nativo. Validar com audição real.

## 4. Protocolo de validação (todas as fases)

1. Compila limpo; ROM única `build/hercules_n64.z64`; um log `telemetria.log`.
2. Sequência de teste: autostart até a jogabilidade (~330 s no Ares oculto, sem roubar foco).
3. Sem trap e sem congelamento (série `[FPS]` contínua).
4. Capturas das mesmas cenas, conferidas visualmente (HUD, Hercules, inimigos, cenário).
5. `[FPS]` por cena, comparado com a base: menus, começo da fase, jogabilidade.
6. RAM: `size` do ELF e heap livre no log.
7. Commit com identidade `Sunshinin11` e os números no corpo da mensagem.

## 5. Riscos conhecidos

- Resultado visual não é bit a bit entre builds de velocidades diferentes (o jogo depende de VSync); a validação é por cena.
- DSO: relocações e símbolos compartilhados podem exigir ajustes no Makefile e no `dso.ld`.
- F5/F6 mexem no desenho inteiro; fazer uma classe de primitiva por vez (sprites, polígonos texturizados, sombreados, tiles).
- O congelamento do início do jogo pode ser independente da emulação; tratar na F0.

## 6. Registro

### F1 – Uma imagem por vez (DSOs sob demanda)
- **Implementação**:
  - As 14 imagens recompiladas (`overlays_title`, `overlays_engine1`, `overlays_engine3`, `overlays_ov1`..`ov11`) foram desvinculadas do ELF principal e transformadas em 14 Dynamic Shared Objects (`.dso`) do libdragon, armazenados na pasta `filesystem/` e empacotados no DragonFS (`rom:/`).
  - O executável principal agora contém apenas o runtime N64 (`src/`), a camada PsyQ nativa (`src/psyq/`) e o código base do executável PS1 (`SCES_008.91_full_00.c` e `SCES_008.91_dispatch.c`).
  - `generated_n64/overlays_static.c` foi substituído por `port/n64/src/overlays.c`. O despacho agora é dinâmico através de ponteiros de função para a engine ativa (`s_engine_curr`) e o overlay de fase ativo (`s_overlay_curr`).
  - No `port/n64/src/trampoline.c` (`n64_check_dirty_images`), a detecção por assinatura de engine ou de fase chama `n64_load_engine` e `n64_load_overlay`, carregando os DSOs correspondentes via `dlopen("rom:/NOME.dso", RTLD_LOCAL)` e obtendo os pontos de entrada via `dlsym`.
  - Política de slots (máximo atual + anterior por tipo): ao trocar uma imagem, o handle da imagem anterior permanece residente e só é fechado com `dlclose` na troca seguinte, garantindo que retornos ou callbacks na pilha C não acessem memória liberada. Imagens já carregadas ou presentes no slot anterior são reutilizadas sem reabertura ou realocação.
  - Telemetria de memória: cada carga de imagem mede o heap livre antes e depois usando `sys_get_heap_stats` do libdragon e emite uma linha no formato `[IMG] nome, heap livre antes=..., depois=...` quando `HERR` estiver habilitado (ex.: `-DHERC_FPSLOG=1`).
  - Tratamento de erro: falhas de `dlopen` ou `dlsym` são emitidas com `HERR` e travam a CPU imediatamente com `n64_trap_bad_pc`.
  - Makefile:
    - Regra separada `$(BUILD_DIR)/dso/%.o` compila objetos DSO com `-G 0 -DN64_DSO` e aplica a preparação de `restrict cpu` e otimizações nativas de projeção (`engine1-native.awk` e `herc_native_mesh.h`) para `overlays_engine1`.
    - Geração de `$(BUILD_DIR)/hercules_n64.externs` a partir dos 14 DSOs via `n64dso-extern`, garantindo que os símbolos do runtime usados pelos DSOs sejam exportados pelo linker no ELF principal (`-Wl,-T"hercules_n64.externs"`).
    - Geração de `$(BUILD_DIR)/hercules_n64.msym` a partir do ELF principal e do arquivo de externs via `n64dso-msym`.
    - Empacotamento de `hercules_n64.dfs` com os 14 DSOs e incorporação do ELF, DFS e MSYM na ROM final `hercules_n64.z64`.


- F1 validada 24/11: ELF residente .text 3,69 MB -> 410 KB. Heap livre: 3,83 MB no boot; 2,28 MB com o titulo; 0,59 MB com engine1+ov1+titulo retido (titulo ocupa 1,55 MB e engine1 1,37 MB carregados, mais que o .text). 254 s no Ares sem trap; FPS igual a base (inicio da fase 6-9, depois 9-11).

### F1b – Fechamento imediato de imagem sobrescrita e guarda de retorno por geração
- **Implementação**:
  - Diagnóstico com `n64_dump_trampoline_pcs`: na troca `overlays_title` -> `overlays_engine1`, a pilha de níveis do trampolim continha `8001305C` (base) -> `80038358` (main do título, suspenso) -> `8001305C` (carregador do executável base). O título invoca o carregador base, que lê `engine1` do disco por cima da região `0x80038350` (onde estava o código do título) e executa `Exec`. No PS1 o quadro do título está morto (seu código foi fisicamente sobrescrito em RAM).
  - Fechamento imediato: uma imagem cuja região foi sobrescrita por outra imagem da mesma região é fechada imediatamente via `dlclose` em `load_dso_slot` e `n64_unload_overlay` antes do `dlopen` da nova imagem. Foram removidos o slot anterior retido (`prev`), a lista/flag de pendência (`g_dso_close_pending`) e a checagem no laço do trampolim. Com isso, os ~2,25 MB de memória são liberados antes da nova alocação, deixando o heap livre em ~3,78 MB.
  - Guarda de geração crescente:
    - Cada imagem carregada recebe um número de geração sequencial (`g_engine_generation` e `g_overlay_generation`).
    - Em `n64_run_trampoline`, além de `s_trampoline_pcs`, são gravadas por nível as gerações ativas da engine e do overlay no momento exato do despacho (`s_trampoline_engine_gen` e `s_trampoline_overlay_gen`, tamanho 32 com bounds check).
    - Em `call_by_address`, após o retorno do trampolim aninhado: se o nível externo chamador tiver `pc >= 0x80038350` e a geração gravada for diferente da geração atual da região correspondente (engine para `pc < overlay_base`, overlay para `pc >= overlay_base`), emite `HERR` com `FATAL [DSO]: retorno para imagem fechada!`, descarrega 48 linhas de enchimento `[pad ....]` e aciona `n64_trap_bad_pc`.
  - Preservadas as funções de diagnóstico (`n64_dump_trampoline_pcs`), verificação de `min_heap` antes de `dlopen`, e descarga com padding de 48 linhas em erros fatais.

### F2 – Memória sem emulação de faixa (bloco contíguo e acessores inline)
- **Implementação**:
  - Bloco contíguo unificado em `port/n64/src/mem.c`: `g_n64_ram[(0x200000 + 0x400) / 4]` alinhado a 16 bytes (2 MB de RAM do guest seguidos diretamente por 1 KB de scratchpad).
  - Em `port/n64/include/n64_rt.h`, `g_n64_scratchpad` foi definido como macro apontando para o fim da RAM (`&g_n64_ram[0x200000 / 4]`) e mantido como símbolo ponteiro const em `mem.c` para compatibilidade com código nativo e símbolos DSO.
  - Mapeamento direto de endereço sem teste de faixa e sem `n64_mmio_trap`: `p = addr & 0x1FFFFFFF`. Teste único do bit 28 (`p & (1u << 28)`) com `__builtin_expect(..., 0)` para desviar ao scratchpad `[(p & 0x3FF) ...]`; caso contrário, acessa RAM `[(p & 0x1FFFFF) ...]`.
  - Preservadas as trocas de byte (`^3` para u8, `^2` para u16) e alinhamento de 32 bits (`& ~3` / `0x1FFFFC`).
  - Todos os 6 acessores (`n64_mem_read/write_u8/u16/u32`) e as 4 funções de acesso desalinhado (`n64_lwl`, `n64_lwr`, `n64_swl`, `n64_swr`) foram marcados com `__attribute__((always_inline))`, garantindo expansão inline completa pelo GCC mesmo sob `-Os` e eliminando ~15.600 chamadas de função por quadro.
  - `n64_mmio_trap` permanece implementado e declarado caso outras camadas precisem dele.

- F1b+F2 validadas 24/11: acessos a memoria do guest inline (always_inline), sem teste de faixa nem trap; RAM+scratchpad em bloco unico. Troca de imagem fecha a imagem sobrescrita antes do dlopen (o titulo chama o carregador do executavel base, que grava o engine1 por cima dele: quadro morto, como no PS1), com guarda de geracao no retorno do call_by_address. Carga: titulo 2,25 MB, engine1 1,99 MB, ov1 0,45 MB; heap livre na fase 1,33 MB. 254 s sem trap; FPS inicio da fase 8-10 (antes 6-9), depois 10-11.

### F3a – Chamadas diretas intra-imagem (pós-processador direct_calls.awk)
- **Implementação**:
  - Pós-processador `tools/direct_calls.awk` aplicado na regra `$(BUILD_DIR)/dso/%.o` do Makefile como último passo antes da compilação de cada uma das 14 imagens DSO (`overlays_title`, `overlays_engine1`, `overlays_engine3`, `overlays_ov1`..`ov11`). Para `overlays_engine1`, roda após a substituição das funções de projeção por `engine1-native.awk`, herdando os nomes nativos `herc_native_*` da tabela de despacho.
  - Passada 1 (`NR == FNR`): indexa as entradas da tabela de despacho da imagem `k_n64_dispatch_X` (mapeamento endereço MIPS `0xTu` -> nome de função C), cataloga rótulos `block_XXXXXXXX:` existentes em cada função compilada, e registra declarações existentes no topo do arquivo.
  - Passada 2 (`NR > FNR`):
    - Emite `extern int g_herc_direct_depth;` no topo do arquivo gerado (após `#include "n64_rt.h"`) e protótipos `extern void NOME(CPUState* cpu);` para símbolos de destino referenciados em chamadas diretas que ainda não possuam declaração prévia na unidade de tradução.
    - Para cada chamada `cpu->pc = 0xTu; return; /* CPS jal */` que possui `cpu->gpr[31] = 0xRu; /* jal link */` registrado na mesma função, onde o alvo `T` existe na tabela de despacho da imagem e o rótulo `block_R` existe na função chamadora, substitui a linha por chamada direta com guarda de profundidade:
      `{ if (__builtin_expect(g_herc_direct_depth < 48, 1)) { g_herc_direct_depth++; cpu->pc = 0xTu; NOME_T(cpu); g_herc_direct_depth--; if (cpu->pc == 0xRu) { cpu->pc = 0; goto block_R; } return; } cpu->pc = 0xTu; return; }`
    - Caso qualquer condição não seja atendida (ex.: alvo pertencente a outra imagem ou ao executável base, retorno indireto, ou salto para fora da função), a instrução original de retorno ao trampolim é integralmente mantida.
    - Bloco `END`: reporta em `stderr` o total de chamadas convertidas e mantidas por DSO durante a compilação.
  - Runtime: `int g_herc_direct_depth = 0;` definido em `src/trampoline.c` e declarado em `include/n64_rt.h`. Exportado para os DSOs através do linker e da tabela de símbolos `.externs`.
  - Semântica: chamadas diretas preservam integralmente a semântica de CPS caso ocorra retorno a outro endereço ou transferência de controle entre imagens; se a profundidade ultrapassar 48 quadros, o chaveamento regride transparentemente ao despacho via trampolim.

- F3a validada 24/11: chamadas diretas na mesma imagem (tools/direct_calls.awk): engine1 1352/1604, titulo 2131/2788, engine3 895/1077; overlays de fase quase nada (chamam a engine, outra imagem). engine1 carregado 2,15 MB; heap na fase 1,16 MB. 254 s sem trap; FPS inicio 9-10, depois 11-12.

### F3b – Registradores do guest em variáveis locais (pós-processador local_regs.awk)
- **Implementação**:
  - Pós-processador `tools/local_regs.awk` aplicado na regra `$(BUILD_DIR)/dso/%.o` do Makefile como último passo antes da compilação de cada uma das 14 imagens DSO (`overlays_title`, `overlays_engine1`, `overlays_engine3`, `overlays_ov1`..`ov11`), executando após `direct_calls.awk` (e após `engine1-native.awk` no `overlays_engine1`).
  - Passada 1 (`NR == FNR`):
    - Escaneia cada função `void NOME(CPUState* [restrict] cpu)`.
    - Determina o conjunto `U` de registradores guest (1..31) referenciados como `cpu->gpr[N]` e o conjunto `W` dos que são escritos (lado esquerdo de atribuição: `=`, `+=`, etc., excluindo comparações).
    - Registrador `cpu->gpr[0]` (hardwired zero) é excluído de `U` e `W`.
    - Detecta construções inseguras (`&cpu->gpr`, índices não constantes ou macros) marcando a função para ser mantida intacta.
  - Passada 2 (`NR > FNR`):
    - Logo após a chave de abertura `{` de cada função segura (antes de `if (cpu->pc != 0u)` e da tabela de saltos de continuação), declara e carrega `uint32_t rN = cpu->gpr[N];` para todo `N` pertencente a `U`.
    - Atribuições a `cpu->gpr[0]` são descartadas mantendo efeitos colaterais com `(void)(RHS);` e todos os usos residuais de `cpu->gpr[0]` como rvalue são substituídos por `0u`.
    - Substitui todas as referências `cpu->gpr[N]` (1..31) no corpo da função pelas variáveis locais `rN`.
    - Sincronização nas fronteiras:
      - Em saídas (`return;`, `cpu->pc = X; return;`, `default: cpu->pc = _cont; n64_trap_bad_pc(_cont); return;`): grava `cpu->gpr[N] = rN;` para todo `N` em `W` antes do retorno.
      - Em instruções simples que chamam funções passando `cpu` (`herc_*`, `call_by_address`, funções nativas de projeção/origem/continuação): encapsula a chamada em bloco `{ spill; instrucao; reload; }`, gravando `W` antes da chamada e recarregando `U` de `cpu->gpr` logo após a chamada.
      - No bloco de chamada direta de `direct_calls.awk` (`{ if (__builtin_expect(g_herc_direct_depth < 48, 1)) { ... TARGET(cpu); ... goto block_R; } return; } cpu->pc = ...; return; }`): insere o spill antes e o reload logo após a chamada interna `TARGET(cpu)` (garantindo que o desvio `goto block_R` execute com as variáveis locais já atualizadas), e insere o spill antes de cada um dos dois `return;` do bloco.
    - Bloco `END`: reporta em `stderr` o total de funções convertidas, funções mantidas intactas e o número de pontos de sincronização por imagem.

- F3b validada 24/11: registradores do guest em variaveis locais (tools/local_regs.awk): engine1 8792/8913 funcoes, titulo 11405/11579, engine3 7002/7079. 251 s sem trap. FPS sem mudanca mensuravel (inicio 9-10, depois 11-12): o restrict ja dava quase o mesmo. Heap na fase 1,12 MB.

### F5a – Desenho nativo das malhas do engine1 (OT nativa)
- **Implementação**:
  - `include/herc_native_mesh.h`: definido `HercNativePrim` (`x[4]`, `y[4]`, `tpage`, `clut`, `u[4]`, `v[4]`, `colors[4][3]`, `n_verts`, `code`, e `guest_addr` sob `-DHERC_NATIVE_OT_CHECK`), declaração de `herc_native_ot_push` e helpers inline `herc_native_mesh_ft4` / `herc_native_mesh_gt4` (compartilhando `herc_native_mesh_fill_prim_uv_xy`).
  - `src/psyq/libgpu.c`:
    - Pool fixo por quadro (`NATIVE_OT_POOL_SIZE = 2048`) e tabela hash aberta (`NATIVE_OT_HASH_SIZE = 4096`) com bitset de presença de 512 bytes (`s_ot_present`), faixa `[s_ot_min_key, s_ot_max_key]` e contador de geração (`s_ot_gen`), ligando cada slot da OT do guest a uma lista LIFO em `s_ot_next`. Se o pool encher, emite `HERR` uma única vez e cai no caminho do guest.
    - Em `herc_DrawOTag`, ao visitar cada nó do guest, `native_ot_take(p_addr)` retira a lista nativa do slot e `draw_native_prim` desenha os registros via `draw_textured_poly` (aplicando `s_cur_drawenv.ofs` e atualizando `s_prim_hist` / `s_prims_since_present`, sem ler pacotes da RAM do guest) **antes** de seguir para `next`. Ao final de `herc_DrawOTag` (se desenhou registros nativos) e em `herc_ClearOTag`/`herc_ClearOTagR` (quando o intervalo limpo sobrepõe `[s_ot_min_key, s_ot_max_key]`), `native_ot_reset` esvazia o pool.
    - Modo `-DHERC_NATIVE_OT_CHECK`: `herc_native_ot_push` insere o registro nativo e retorna `false` para que `800459D4` também grave e ligue o pacote no guest; `herc_DrawOTag` compara campo a campo cada registro nativo com o pacote correspondente na cadeia do mesmo slot e imprime o total de verificações e divergências por `HERR` a cada 300 quadros.
    - Contadores `HERC_PROF`: `pf_ot_native` e `pf_ot_guest` impressos no resumo de 10 quadros (`[PROF] ot/quadro`).
  - `tools/engine1-native.awk` e `Makefile`:
    - Patch por PC em `800459D4` nos pontos `0x80045D08` (`POLY_FT4`) e `0x80045E74` (`POLY_GT4`) antes do `direct_calls.awk` e `local_regs.awk`, desviando para `block_80045DB4` / `block_80045F58` quando `herc_native_ot_push` aceita o registro (mantendo o avanço do ponteiro de buffer `r7`/`r8` e a gravação final em `0x800748AC`) e caindo no caminho original do guest se o pool encher ou sob `-DHERC_NATIVE_OT_CHECK`. (`80046C54` apenas projeta vértices/cores no scratchpad e não gera pacotes nem toca a OT).
    - `$(BUILD_DIR)/psyq/libgpu.o` depende agora de `include/herc_native_mesh.h`.

- F5a validada 24/11: malhas 800459D4 (FT4/GT4) do engine1 gravam registros numa OT nativa por slot (sem pacote PS1 nem ligacao na OT do guest); DrawOTag desenha os registros do slot ao visitar o no. Perfil: 436 poligonos/quadro pela OT nativa, 248 pelo caminho antigo (sprites, HUD, outras malhas); desenho 45 -> 38 ms/quadro. Capturas dos quadros 2500 e 3500 identicas bit a bit as da F3b. 313 s sem trap. Bss +140 KB (pool/hash), heap na fase 0,98 MB. Diagnostico antigo do quadro 541 agora so com -DHERC_DIAG; perfil ganhou histograma de primitivas, tamanhos e partes do desenho.

### F5b – Caminho enxuto para registros nativos (pré-cálculo em push)
- **Análise de `80046C54`**:
  - Conferido [build/ref/engine1_80046C54.c](build/ref/engine1_80046C54.c): a função `80046C54` apenas projeta vértices e calcula cores no scratchpad (`0x1F800040+`), não grava pacotes nem escreve na OT; as faces sombreadas (`POLY_GT4`) já são emitidas na própria `800459D4` (`0x80045E74`), coberta na F5a.
- **Implementação**:
  - `src/psyq/libgpu.c`:
    - `s_ot_pool` passa a armazenar `NativeOtEntry` com pré-cálculo único em `herc_native_ot_push`: `tformat`, origem de bloco `bu`/`bv`, flag `single_block`, `shaded`, `passes`, `abr`, `blend0`, coordenadas inteiras `px`/`py` (`*4` com `push_ofx`/`push_ofy` vigentes no push), `ps`/`pt` (`*32` relativos a `bu`/`bv`) e `rgba` empacotado.
    - Em `herc_DrawOTag`, `NativeDrawCtx` acompanha mudanças de `DRAWENV` por `s_drawenv_gen` (atualizado em `ResetGraph`, `SetDefDrawEnv`, `PutDrawEnv` e `0xE2..0xE5`), recalculando `ofx`/`ofy` e limites de recorte `*4`.
    - `draw_native_prim` testa recorte em `px`/`py` (ajustando por `(ctx->ofx - push_ofx)*4`, `(ctx->ofy - push_ofy)*4` caso o offset tenha mudado após o push) e, para `single_block`, chama diretamente `tex_cache_get`, `pal_cache_get`, `herc_tex_pass` e `herc_emit_tex_tri_i` sem passar por `draw_textured_poly`. Polígonos que cruzam mais de um bloco (`!single_block`) caem em `draw_textured_poly`.

- F5b validada 24/11: registros nativos pre-calculados no push (bloco, coordenadas inteiras, cores, passes), desenho direto sem draw_textured_poly; 80046C54 nao precisou (so projeta e sombreia no scratchpad; os GT4 saem pela 800459D4). Desenho 38 -> 36 ms/quadro. Capturas 2500/3500: 0 pixels diferentes fora do medidor de FPS (tools: comparador cmp_png no scratchpad). Quadro na fase ~88-93 ms: desenho 36, logica ~52 (agora a maior parte). Restante do desenho: troca de estado ~9 ms (~389 cargas de TMEM/quadro por causa da VRAM em blocos), emissao ~8, cache ~2, caminho do guest (sprites/HUD/outras malhas, ~250 prims/quadro).

- Medicao 24/11 apos F5b (perfil com HERC_PROF_GTE, fase do engine1): GTE emulada restante ~70 rtps + 14 rtpt por quadro (~1,1 ms); o grosso da GTE do engine1 ja e nativo. Quadro ~92 ms: atualizacao do jogo 800386E8 ~33 ms, desenho ~35 ms (dentro de 80038774), 8003E480 ~6,6 ms. VRAM estatica durante a fase (0 invalidacoes): o custo de textura por quadro e a troca de TMEM (~389 cargas/quadro), nao a VRAM em si.

### F5c (1) – 8003EDD0 (sprites 2E) na OT nativa
- Mudancas: `tools/engine1-prims.awk` (novo, roda depois de engine1-native.awk) troca as escritas do pacote da `8003EDD0` por atribuicoes a locais e chama `herc_native_ft4_emit` (include/herc_native_mesh.h), que registra o FT4 na OT nativa e, se o pool encher, grava o pacote exatamente como o original. A OT nativa passou a indexar cada registro pelo valor que o slot guardava no push (o no do guest mais novo ja ligado): `DrawOTag` desenha o registro imediatamente antes desse no, entao a ordem entre pacotes nativos e do guest no mesmo slot e exata; registros cujo predecessor e o terminador saem depois do laco.
- Validacao: modo `-DHERC_EMIT_AUDIT` mantem as escritas originais e compara a captura com o pacote no `DrawOTag`: 79.376 pacotes, 0 divergencias. Variante nativa x variante que grava no guest: 0 pixels diferentes nos quadros 2500 e 3500. A troca de chave sozinha (sem o awk) mantem 0 pixels diferentes da referencia F3b.
- Perfil: nativo 436 -> ~464 poligonos/quadro, guest ~250 -> ~225.
- **Achado (anterior a F5c): a imagem depende do layout de memoria.** Com o awk ligado as capturas da referencia F3b diferem em 1005 pixels no quadro 2500 (regiao x97-159, y37-123: manchas semitransparentes). Um build SEM nenhuma alteracao de codigo, so com 5000 bytes de enchimento no bss, da exatamente os mesmos 1005 (e 1344 no 3500). Ou seja, a referencia so batia por coincidencia de layout. Hipotese, nao verificada: dado que a CPU escreve com cache e o RDP le da RDRAM, falta um `data_cache_hit_writeback` em algum buffer lido pelo RDP, e o resultado depende de quais linhas de cache foram despejadas por acaso. O tempo de quadro tambem varia ~10-20% so por mudanca de layout, entao diferencas pequenas de FPS entre builds nao sao atribuiveis a uma mudanca isolada. Pendente: achar o buffer (candidatos: TLUT/paletas opq/stp, TMEM, vertices) e consertar; depois regravar as capturas de referencia.

### F6a – Captura e conversão offline de texturas

- Compile com `-DHERC_TEXTURE_TRACE=1` para registrar cargas, limpezas, cópias e leituras com retângulos em palavras. As cargas incluem o CRC32 dos dados em ordem big-endian. Some `-DHERC_TEXTURE_PAYLOADS=1` para registrar os dados completos em sessões de extração.
- `python tools/texture_trace.py LOG MANIFESTO [--payload-dir PASTA]` valida os dados completos por tamanho e CRC. `python tools/build_texture_atlas.py MANIFESTO PASTA SAIDA --after EVENTO --tile PAGINA FORMATO U V` reproduz o estado offline e exporta um bloco RDP de 2 KiB. Use `--palette CLUT FORMATO` para exportar as variantes normal, opaca e semitransparente da paleta.
- No ares, a ROM de rastreio carregou título, engine1 e ov1. Os quadros 2500 e 3500 coincidiram com a referência fora do contador de FPS. Um bloco RGBA16 dos dados capturados no boot foi convertido e verificado byte a byte (`88fa1213`). A rota também registrou cargas durante o menu de pausa da fase.
- A captura e o conversor preparam os dados. O jogo ainda usa `s_vram` e os caches atuais. A próxima etapa precisa mapear os blocos consumidos por cena e ligar os dados convertidos ao renderizador.

### F6b – Requisições de textura verificadas

- Some `-DHERC_TEXTURE_READS=1` a `-DHERC_TEXTURE_TRACE=1 -DHERC_TEXTURE_PAYLOADS=1`. O log registra os blocos e as paletas decodificados pelo runtime, o índice da última operação de imagem e o CRC dos bytes enviados ao RDP.
- Extraia o manifesto com `--payload-dir` e execute `python tools/build_texture_atlas.py MANIFESTO PASTA ATLAS --pack`. O empacotador reproduz cargas, cópias e limpezas, verifica cada requisição contra o CRC do runtime e grava `tiles.bin` e `index.json`. Blocos iguais compartilham o mesmo offset.
- A captura inicial no ares validou 160 requisições reais de blocos e produziu um conjunto de 122.880 bytes. Os testes dirigidos verificaram a deduplicação, as paletas e a rejeição de CRC divergente. Falta capturar todas as cenas e vincular o atlas ao runtime.

- O log de dados passou a compactar palavras repetidas. Nos primeiros 80 blocos, o volume de dados no log caiu de 441.028 para 169.228 caracteres, com o mesmo atlas byte a byte.

### F6c – Uso do atlas no renderizador

- Gere o arquivo com `python tools/build_texture_atlas.py MANIFESTO PAYLOADS filesystem/texture_atlas.bin --direct`. O empacotador inclui somente uploads RGBA16 alinhados, com dados de origem para associação exata e blocos RDP para leitura direta do DragonFS.
- O renderizador usa o bloco pré-convertido quando a carga de origem coincide palavra a palavra. Escritas sobrepostas invalidam o vínculo. Carregamentos sem correspondência seguem pelo conversor já existente.
- Validação no ares: dois uploads RGBA16 de 320×256 vinculados, 160 leituras de blocos do atlas e zero pixels diferentes fora do contador de FPS nos quadros 2500 e 3500. A região de VRAM legada ainda é reservada e continua atendendo os formatos e as operações pendentes.

### F6d – Uploads do atlas sem cópia inicial

- O jogo faz o upload RGBA16 validado por referência ao atlas. A cópia bruta só é reconstruída no primeiro acesso de compatibilidade que precisa dos dados, como uma leitura de região ou uma escrita parcial. Uma substituição integral descarta o vínculo diretamente.
- No ares, os dois uploads empacotados tiveram 160 leituras de blocos e uma reconstrução da região bruta. Os quadros 2500 e 3500 ficaram iguais fora do contador. O teste dirigido cobriu igualdade exata, leitura bruta, escrita parcial, sobrescrita completa e rejeição de uma origem alterada.

### F6e – Blocos indexados e uploads desalinhados

- O gerador seleciona o formato a partir das requisições vistas no ares. Empacota os blocos inteiros contidos na região da carga. Um bloco que atravessa o limite da região usa os dados de compatibilidade. O runtime ainda aceita o formato RGBA16 anterior do arquivo.
- Com dez uploads no atlas, o ares usou 24 blocos CI8 e 1.136 blocos RGBA16. Uma segunda execução comparou todas as palavras dos 1.160 blocos com a conversão de referência dentro da mesma ROM, com zero divergências, e chegou a engine1 e ov1.
- A inspeção entre builds mostrou a diferença já registrada nas manchas semitransparentes no quadro 2500 e outra pose de animação no quadro 3500. Ainda não há equivalência visual completa entre builds. Paletas independentes, regiões montadas por vários uploads e a retirada da reserva da VRAM seguem abertas.

### F6f – Paletas no atlas

- O empacotador inclui as três tabelas da paleta, normal, opaca e semitransparente. O runtime usa o conjunto pronto quando as palavras de origem coincidem exatamente. Paletas ausentes ou que mudaram continuam pelo caminho atual.
- Nove localizações de paleta foram verificadas por CRC e pela separação do bit STP. A ROM no ares registrou 212 leituras de paleta e chegou à primeira fase. As capturas em 2500 e 3500 ficaram em posições de câmera diferentes das da referência, portanto não constituem comparação visual equivalente.

### F6g – Armazenamento de compatibilidade sob demanda

- A reserva fixa de 1 MiB de `s_vram` foi removida. Regiões que ainda recebem uploads e leituras legadas usam blocos sob demanda. Regiões zeradas dispensam alocação, e um apagamento integral devolve os blocos.
- Na primeira fase, o pico foi de 351 blocos, com 718.848 bytes de dados. No carregamento do ov1, o heap livre passou de 841.000 para 1.168.128 bytes, diferença de 327.128 bytes. Os quadros 2500 e 3500 ficaram iguais à referência fora do contador.
- O teste dirigido comparou duas mil operações com o modelo linear, incluindo sobreposição, coordenadas que cruzam as bordas e transferência com a memória do jogo. As operações de compatibilidade ainda precisam ser eliminadas para concluir a migração da VRAM.

### F5c (3) – Produtores FT4 projetados

- `80044228` e `8004459C` emitem FT4 completos na OT nativa. A ordem é preservada no ponto em que a coordenada do quarto vértice está pronta. Entradas de continuação no meio de um pacote mantêm o caminho de compatibilidade.
- Com as escritas antigas preservadas na ROM de auditoria do ares, a comparação acumulou 92.866 pacotes e zero divergências. Os outros produtores de FT4 e SPRT continuam no roteiro.

### F7a – Leitura de dados do cartucho por trecho

- Cada solicitação copia os setores contíguos a partir do bloco descomprimido, com validação do índice e da quantidade transferida. Um erro de leitura passa a interromper a solicitação no ponto da falha.
- O ares carregou o título, o engine1 e a primeira fase e produziu as capturas 2500 e 3500. As diferenças de 1005 e 1344 pixels em relação à referência são as mesmas observadas na variação anterior de layout.
- A resolução dos arquivos do jogo por nome ou ID continua no roteiro.

### F5c (4) – FT4 de sprites escalados

- O produtor 8003F1AC envia os quatro vértices, UVs, paleta e cores à OT nativa. Entradas que retomam uma emissão iniciada no meio do pacote preservam o caminho anterior.
- Na primeira fase, a auditoria no ares chegou a 27.511 pacotes, incluindo 1.110 deste produtor, com zero divergências.

### F6h – Vida útil dos dados enfileirados para a TMEM

- Uma busca de textura ou paleta pode drenar o RDP depois de buscar outra entrada e antes de enfileirar sua leitura. Marcamos o uso ao enfileirar a leitura de cada entrada, impedindo que a memória seja reciclada antes de o DMA terminar.
- Até o quadro 1280, o ares encontrou oito uploads de paleta após a espera que já havia expirado as marcas anteriores. A execução chegou à primeira fase. A equivalência das silhuetas em movimento continua em validação.

### F4 – Testes de orientação no título e no engine3

- Os seis pontos que usavam NCLIP nas malhas do título e do engine3 calculam a área diretamente a partir das coordenadas de tela. As outras operações da GTE dessas imagens ainda precisam ser migradas.
- Cem mil triângulos com coordenadas de 16 bits coincidiram com a fórmula do caminho anterior. As duas imagens compilaram. O ares percorreu o título até o engine1 e a primeira fase. A execução de cenas do engine3 ainda está pendente.

- A auditoria `-DHERC_SCENE_QUADS_AUDIT -DHERC_FPSLOG` calcula a projeção separadamente em dois produtores de quadriláteros por imagem e registra a diferença em pixels. As projeções originais ainda determinam os pacotes. Os objetos do título e engine3 compilaram com a auditoria ativa. O percurso até a primeira fase não exercitou esses produtores.

- O build com `-DHERC_TEST_LEVEL=2 -DHERC_AUTOSTART -DHERC_SCENE_QUADS_AUDIT -DHERC_FPSLOG` entra na segunda fase pela transição normal do menu. O ares confirmou ENGINE3 e OV2 pela origem do cartucho, com 1.206.576 bytes livres após OV2. A projeção em float teve 241 diferenças de até um pixel nas primeiras 33.793 coordenadas comparadas. A substituição continua em auditoria.

- A variante de auditoria em ponto fixo igualou 57.857 coordenadas medidas em ENGINE3 e 100.000 projeções determinísticas no host, incluindo saturação. O desenho continua usando os resultados do caminho atual enquanto as dependências do estado da GTE são verificadas.

### F5c (5) – SPRT do produtor 80049FB0

- O HUD e os sprites desse produtor entram na OT nativa com dimensões, UV e CLUT. O desenho mantém a página de textura ativa no momento em que visita o registro.
- No ares, a auditoria comparou os campos logo após a escrita original. Os primeiros 9.903 SPRT tiveram zero divergências. O fluxo sem auditoria ainda precisa de teste em movimento.

### F8 – Filmes e áudio no cartucho

- O título toca filmes H.264 de 320 × 240 com os quadros de referência limitados e duas superfícies de vídeo RGBA16. A conversão mantém a cadência original e a trilha em WAV64. A conversão padrão do SDK excedia a RAM em um dos filmes que antecedem a primeira fase.
- Os 27 filmes e suas trilhas, 24 bancos de efeitos, 17 sequências MID64, 12 bancos SF64 e 113 faixas XA únicas caberam na ROM de teste de 67.043.328 bytes. O ares reproduziu até o final os quatro filmes chamados pelo roteiro e carregou a primeira fase. O mixer submeteu PCM com pico não nulo e a música tocou no título e na fase.
- Os conversores usam o disco local e escrevem em `filesystem`: `tools/build_movies.py`, `tools/build_sound_banks.py`, `tools/build_music.py` e `tools/build_xa.py`. A mídia gerada fica fora do Git. O build rastreia as opções usadas pelos objetos e as atualizações nos diretórios de mídia.
- Ainda faltam comparar as envoltórias e os pontos de loop com o original, conferir retomada de música após pausa e exercitar todas as chamadas de efeitos e falas no jogo.

- O roteiro reproduziu a falha na primeira fala de jogo. As faixas comprimidas exigiam registrar o decodificador Opus e configurar o canal do mixer para a frequência do WAV64, 48 kHz nesse caso. Com ambos os ajustes o ares iniciou a faixa XA do LBA 150152 e passou do quadro 4200, depois do ponto que gerava a exceção. A ROM sem instrumentação tem 66.060.288 bytes.

- O carregador do jogo cria a tabela de efeitos usando o identificador do programa e o volume do primeiro tom do VAB. As duas consultas retornavam sem preencher a estrutura. Com os atributos retornados, o ares abriu efeitos do título e da primeira fase, incluindo os programas 51 e 52 do banco 3. A cópia dos atributos reduziu o heap disponível em cerca de 70 KB na carga do primeiro overlay.

- As 36 tabelas compactas de atributos ocupam 138.672 bytes no cartucho. O ares confirmou a leitura por DMA nos bancos do título e da primeira fase e continuou tocando os efeitos do banco 3. O heap após carregar OV1 passou de 702.336 para 769.496 bytes entre essas ROMs de teste.

### F5c (6) – Faixas do cenário

- O produtor 8003D35C escolhe entre SPRT e FT4 a partir dos atributos das faixas. O caminho nativo mantém a ordem nas duas listas de desenho, as coordenadas e o avanço do buffer necessários ao código restante.
- No ares, as primeiras 46.932 faixas FT4 e 24.136 SPRT dos dois produtores tiveram zero divergências contra os campos originais.

### F5c (7) – Modelos da fase

- O produtor `80039D34` registra as faces na lista nativa com a cor, os quatro vértices, a textura e a paleta de profundidade. A ordem de inserção e o avanço do buffer seguem os pontos originais. O caminho por pacotes cobre reentradas intermediárias e esgotamento do pool.
- No ares, 37.951 FT4 desse produtor integraram uma amostra com 66.495 comparações e nenhuma divergência de campos.

### F6i – Leitura parcial de texturas no cartucho

- Nas consultas de textura e paleta, o atlas sobrepõe somente as palavras pedidas. As escritas, cópias e descargas de regiões continuam cobertas pelo caminho de compatibilidade.
- No roteiro do ares, o log deixou de registrar reconstruções de uploads para renderizar o título e a primeira fase. Em trechos do título apareceram 344.064 bytes de blocos, ante 507.904 bytes no teste anterior. O pico de 718.848 bytes no fluxo completo ainda precisa baixar.

### F6j – Descarga parcial de texturas

- StoreImage lê os dados pedidos no atlas ou nos blocos esparsos, conforme a origem de cada trecho. Ler uma sub-região deixou de reconstruir o upload inteiro na RAM. As leituras de diagnóstico de sprites usam a mesma busca.
- A validação no host conferiu uma região que atravessa o atlas, a ordem das palavras no destino, o wrap nas bordas e a ausência de alocação no bloco esparso.

- No ares, o quadro 2400 coincidiu pixel a pixel com a captura anterior. O roteiro avançou até o quadro 4200 e iniciou a fala XA de 48 kHz.

### F7b – Arquivo comprimido e identidade dos executáveis

- A janela LZ4 de 32 KiB reduz o pacote de 27.969.920 para 26.906.960 bytes. A descompressão dos 1.341 blocos das duas versões produziu os mesmos 43.931.648 bytes do disco.
- O índice passa a validar os limites e tamanhos de cada bloco antes da primeira leitura. O loader associa os executáveis à entrada do cartucho após conferir o cabeçalho e a realocação. O ares confirmou o caminho por origem para TITLE e ENGINE1 e carregou a primeira fase. A tabela gerada também carrega os endereços e tamanhos de cada overlay. O ares confirmou OV1 pela origem do cartucho após a realocação de 53.808 bytes, alinhada a partir dos 53.806 bytes do arquivo. A segunda fase confirmou ENGINE3 e OV2 pela mesma origem.

### F4 – Quadriláteros do título e do ENGINE3 sem GTE

- Os quatro produtores de quadriláteros (`800582C8`/`8005863C` no título, `80040E38`/`800411B8` no ENGINE3) calculam os quatro pontos em ponto fixo no VR4300 e gravam as coordenadas direto no pacote. Saíram 16 cargas de vértice, duas RTPT e duas RTPS por produtor. A câmera continua nos registradores de controle, que o código seguinte ainda lê.
- A auditoria `-DHERC_GTE_TAINT` marca os resultados que o caminho nativo deixa de produzir e conta leituras posteriores antes de outra operação. Na fase 2 apareceram 118 leituras de SXY2 em `800437EC`: o laço desse produtor grava o último ponto da FIFO antes da primeira projeção. O caminho nativo passou a deixar a FIFO de tela como RTPT+RTPS deixariam (segundo, terceiro e quarto pontos). Com isso, 84.993 quadriláteros até o quadro 4300 da fase 2 tiveram zero leituras obsoletas.
- Capturas da fase 2 (quadros 1250, 1700 e 2150) iguais pixel a pixel entre o caminho antigo e o nativo.
- `tools/extract_shots.py` passou a remover as linhas do pulso do VI que caem no meio de uma captura.

### F4 – Nenhuma operação da GTE emulada na ROM normal

- Quatro famílias de projeção presentes nas três imagens viraram C nativo inteiro (`src/native_hot.c`, instaladas na tabela de despacho por `tools/native-points.awk`): lista de vértices compactados, lista indexada, ponto de objeto e ponto em círculo. Os registradores de saída, o LO/HI e as escritas na pilha seguem o código original.
- `tools/gte-rtps.awk` troca as demais operações por chamadas nativas em ponto fixo: título 8 RTPS; ENGINE3 30 RTPS e 1 MVMVA; ENGINE1 31 RTPS, 2 RTPT e 2 NCLIP. Quando as cargas do vértice vêm logo antes da operação, elas viram argumentos da chamada (128 cargas removidas). As leituras do ponto e da profundidade no mesmo bloco usam o valor devolvido.
- Os registradores continuam como estado compartilhado: a câmera nos registradores de controle; a FIFO de tela e de profundidade, MAC1–3 e IR1–3 do último ponto, porque `800437EC` e `8003A4D8` (ENGINE3) os leem depois. MAC0/IR0 (profundidade para neblina) e FLAG não são mais produzidos.
- As operações emuladas de `gte.c` só são compiladas com `NATIVE_GTE=0` (comparação) ou nas auditorias. O ELF normal não tem mais `n64_gte_rtps/rtpt/nclip/mvmva`; os DSOs importam só `n64_gte_read_data`, `n64_gte_write_data` e `n64_gte_write_ctrl`.
- Auditoria de valor (`-DHERC_NATIVE_GTE_AUDIT`, operação antiga e nova lado a lado): fase 1 com 417.793 pontos e 165.889 áreas, fase 2 com 1.388.545 pontos, zero divergências. A MVMVA (`0x4A480012`, RT·V0+TR) não foi exercitada nesses roteiros.
- Auditoria de dependência (`-DHERC_GTE_TAINT`): fase 1 com 321.537 operações até o quadro 5700 e fase 2 com 1.556.481 até o quadro 2600, zero leituras de resultados não produzidos.
- **Defeito antigo encontrado:** `n64_gte_init()` só rodava na build de perfil. O caminho rápido da RTPS emulada dividia com a tabela de recíprocos vazia até algo inicializá-la, e as projeções saíam deslocadas em até ~5 px (ex.: x 0x1F3 em vez de 0x1F8, conferido pela fórmula). Isso aparecia como diferença de imagem na fase 1. O boot agora inicializa a tabela.
- Capturas com `-DHERC_FIXED_VBL`, caminho anterior (`NATIVE_GTE=0`, já com a tabela inicializada) × nativo: fase 1 nos quadros 1500, 2200 e 3000 e fase 2 nos quadros 1250, 1700 e 2150, todas iguais pixel a pixel.
- A/B de tempo com o mesmo estado de jogo (VBlank fixo): fase 1 entre 0 % e 3 % mais rápida; fase 2 cerca de 4,5 % mais rápida (201 contra 210 ms por quadro no início, 255 contra 266 depois). A diferença fica dentro da variação por layout.

### F5c (8) – Malhas e quadriláteros do ENGINE3 e do título na lista nativa

- Antes, a fase 2 desenhava 0 primitivas nativas e 841 pacotes PS1 por quadro (todos FT4).
- `tools/engine3-prims.awk`: as faces FT4 e GT4 da malha `80042730` vão para a lista nativa, com os registradores desta imagem. O GT4 do ENGINE3 grava o código exatamente como 0x3C/0x3E (`herc_native_mesh_gt4_plain`).
- `tools/scene-quads.awk`: os quatro produtores de quadriláteros do título e do ENGINE3 capturam UV, cor, página, CLUT e os quatro pontos, e chamam `herc_native_ft4_emit` com o quarto vértice. O pacote só é escrito se o pool encher.
- `-DHERC_LEGACY_PACKETS` volta aos pacotes PS1 nesses produtores, para comparação.
- Entradas da lista nativa mais compactas: a primitiva inteira só fica guardada para sprites e polígonos que cruzam blocos de textura. O registro caiu de 24 para 16 µs por primitiva (medido com `HERC_PROF`). O custo é dominado pelos acessos à memória.
- Fase 2 com perfil, quadros 1300–2400: 537 primitivas nativas e 270 pacotes PS1 por quadro. Desenho em 88,0 ms contra 92,1 ms com pacotes; quadro em 214 contra 210 ms, dentro da variação.
- Capturas com VBlank fixo iguais pixel a pixel: título (300, 900) e fase 2 (1250, 1700, 2150) contra a variante com pacotes PS1; fase 1 (1500, 2200, 3000) contra a referência aprovada.
- Produtores de sprites FT4 `8003E8DC` e `8003E5A4` (equivalentes a `8003EDD0`/`8003EA8C` do ENGINE1): tabela de campos por função em `tools/engine3-prims.awk`. O FT4 é enviado no último registro da OT. Encontrados com `-DHERC_GUEST_ADDRS` (endereços dos pacotes PS1 desenhados) e `-DHERC_WATCH` com `-DHERC_WATCH_FROM`; o rastreador de produtores não cabe no heap da fase 2.
- `8003C228` (faixas de cenário, mesmo produtor de `8003D35C` do ENGINE1) foi ligado a `herc_native_strip_push`, mas não roda no trecho medido da fase 2. Falta validar quando aparecer.
- Fase 2 depois disso: 652 primitivas nativas e 154 pacotes PS1 por quadro; desenho em 85,5 ms; quadro em 211 ms. Capturas do título e da fase 2 iguais pixel a pixel à variante com pacotes PS1.
- Modelos `80039640` (equivalente a `80039D34`; três caminhos de XY, slot guardado na ligação, FT4 enviado na junção `800399B8`), sprites escalados `8003DE6C` (equivalente a `8003F1AC`) e sprite de tela `80046D64` (equivalente a `80049FB0`, via `herc_native_sprt_push`).
- **Fase 2: 800 primitivas nativas e 5,5 comandos PS1 por quadro** (só comandos de modo E1). Desenho em 83,9 ms contra 92,1 ms com pacotes. O quadro total ficou em 222 contra 210 ms: os ~800 registros nativos a ~16 µs cada (medidos no ares, com acessos dispersos à memória: tabela de espalhamento e leitura do slot da OT) custam mais do que o desenho economiza. O próximo passo de desempenho é baratear o registro, sem a tabela de espalhamento por quadro. Capturas do título e da fase 2 iguais pixel a pixel à variante com pacotes PS1.
- `tools/extract_shots.py` e a captura no ROM: as interrupções ficam desligadas durante o despejo, para que o pulso do VI não corte os dados.

- Lista nativa indexada pelo slot da OT (`f1d205c`): os vetores registrados por `ClearOTag`/`ClearOTagR` dão acesso direto à cabeça de cada slot. A tabela de espalhamento fica para pacotes PS1 já ligados. O registro caiu de ~16 para ~13 µs. Gravar menos bytes por entrada (pré-cálculo no desenho) não mudou o custo e foi descartado.
- Estado da GPU depois desta etapa: fase 1 com ~5 pacotes PS1 por quadro, fase 2 com 5,5 (comandos de modo E1) e título com ~27 (sprites de menu, ainda não migrados).

### Ferramentas de comparação

- `-DHERC_FIXED_VBL`: o jogo vê um número fixo de VBlanks por VSync. O estado num dado quadro deixa de depender da velocidade da build. A "dependência de layout" registrada na F5c era, na verdade, dependência de tempo: com VBlank fixo, 5.000 bytes de enchimento no bss e 6 ms de atraso por quadro não mudam nenhum pixel.
- `-DHERC_RAM_HASH=primeiro,último,passo`: hash da RAM do jogo em blocos de 64 KiB, para achar o quadro e a região onde duas builds divergem.
- `-DHERC_WATCH=endereço` (com `DIRECT_CALLS=0`): mostra qual função alterou uma palavra da RAM do jogo.
- `NATIVE_GTE`, `NATIVE_POINTS`, `NATIVE_OPS`, `NATIVE_IMAGES` e `NATIVE_ONLY` permitem fazer bisseção da migração da GTE por etapa, por imagem e por função.

### Medição controlada 26/11 (mesmo roteiro, mesma instrumentação)

- `-DHERC_FPSLOG` grava `[FT] q=N us=...`: média por chamada de VSync nos últimos 100 quadros do jogo, quadros apresentados e VBlanks. O roteiro é indexado pelo mesmo contador, então as janelas são comparáveis entre ROMs.
- Base = HEAD com `engine1-prims.awk` de `f1f211d`; candidato = `8555bc7`. Ambos com `-DHERC_AUTOSTART -DHERC_FPSLOG -DHERC_GAMEPLAY_AUDIT`.

| Trecho (quadros do jogo) | Base | Modelos nativos |
|---|---:|---:|
| Início da fase (1300–1900) | 10,07 FPS (99,3 ms) | 10,45 FPS (95,7 ms) |
| Movimento (2000–2500) | 7,13 FPS (140,3 ms) | 7,05 FPS (141,8 ms) |
| Depois do movimento (2600–7700) | 8,39 FPS (119,2 ms) | 8,64 FPS (115,7 ms) |

- As diferenças (+3,8 %, −1 %, +3 %) estão dentro da variação de 10–20 % que só o layout já produz. Não há ganho atribuível à migração dos modelos.
- Perfil exclusivo por função (`DIRECT_CALLS=0 -DHERC_PROF -DHERC_PROF_TOP=40`, trecho estável da fase 1): `80038414` com o `DrawOTag` ≈ 47 ms/quadro; `800459D4` (faces dos modelos) ≈ 30; `80045FA4` (culling) ≈ 12; `80046318` (projeção) ≈ 11; `80039014` ≈ 11; `80045284` ≈ 8. Os números incluem o custo do próprio perfil. São cerca de 206 objetos por quadro. O laço de faces já é C enxuto; o custo está no registro nativo, nas trocas de registradores das chamadas diretas e no desenho (~990 primitivas e ~1.850 triângulos por quadro).

### F7c – Frente C fechada: disco por `file_id`, imagem decidida pelo carregador e save SRAM persistente

- **Disco por `file_id` (CDPK v2)**: `tools/build_disc_pack.py` gera `cd_index.bin` v2 (**20.980 B**, 307 arquivos: 274 Form 1 empacotados, 3 engines, 11 overlays, 27 `MV/*`, 6 `XA/*`; `cd_pack.bin` mantido em **26.906.960 B**). `src/herc_fs.c` e `src/psyq/libcd.c` resolvem todas as leituras por `file_id` + `pack_sector_offset` (removendo faixas LBA fixas de filmes/XA). Os 13 gaps ISO pós-arquivo (incluindo `LBA 5656` após `LD/LD.0`) são diretórios ISO 9660 reais já no pack e são aceitos somente como *trailing* de leitura iniciada em `file_id` válido; leituras iniciadas em LBA não mapeado disparam `FATAL [FS ASSERT]` sob `-DHERC_NO_LBA_ASSERT`.
- **Imagem decidida pelo carregador (zero assinaturas de memória)**: `-DHERC_NO_LEGACY_SIGNATURES` ligado por padrão em `port/n64/Makefile`; `src/trampoline.c` perdeu 135 linhas de varredura de `word0..word3`/`mid_word` e delega diretamente para `herc_loader_*` (`src/overlays.c`, `include/image_signatures.h` gerado direto do ISO `SCES-00891`). Confirmado no `ares v148 (emulador, modo oculto)`: `EX/TITLE. (file_id=1)`, `EX/ENGINE1. (file_id=2)` e `OV/OV1. (file_id=5)` ativados pelo carregador sem trap até `q=1700`.
- **Save persistente em SRAM (`sram256k`, 32 KiB)**: `src/herc_sram.c` (volume `HCSV` v1 em streaming com apenas **2 KiB** de RAM estática, 15 slots, 31 chunks de 1 KiB, CRC32 de metadados e payload, rollback em falha de `PSX_O_CREAT`/escrita/`erase`) e `src/psyq/libcard.c` / `libapi.c`. Testes host: **11/11 PASS** + bônus de realocação fragmentada. No `ares v148 (emulador, modo oculto)`: ciclo real `auto-format (seq=1) -> open CREAT -> write 1024 B (crc=0x042CFB38) -> read 512 B (crc=0x042CFB38) -> erase OK (seq=4, crc=0xA9354574)` e persistência em 2 sessões (`audit_c_r2_fs_card.ram` 32.768 B remontado na sessão 2 com `SRAM mounted OK` sem reformatar).
- **Makefile**: regra `herc-assets.list` corrigida com `$(file ...)` para evitar o limite de 32 KB de linha de comando no Windows.
- **Desempenho e variação de layout (`ares v148`, emulador, não console)**: no mesmo commit `b958672`, `fs_card` (17,457 ms em `q=1200`) foi **mais rápida que a baseline** (17,998 ms) enquanto `perf` (+4.184 B de strings mortas deslocando heap DSO em −4.224 B) marcou 18,732 ms (+7,30%), comprovando aliasing de cache/layout VR4300 no emulador. `.bss` reduzido em −36.272 B na R2 (heap antes de `TITLE`: `4.159.032 B` no `perf` vs `4.124.152 B` na R1; `+34.880 B` recuperados).
- **Ainda emulado / fronteira restante**: `SCES_008.91_full_00.c` (Frente A) ainda chama a API PsyQ `CdIntToPos`/`CdControl`/`CdRead`, traduzida uma única vez na fronteira `libcd.c` via `herc_fs_find_by_lba()`. Gravação/leitura de slot via menu interativo no console real ainda pendente (modo oculto sem injeção de input).

### F8b – Frente D fechada: fidelidade de áudio e filmes, pausa/retomada real e ADSR/pan/mvol/RPN

- **Pausa/retomada real (`SsSeqPause`/`SsSeqReplay`)**: sequenciador no padrão exato do `mid64.o` da libdragon (1 hard event `music_event_cb` para MIDI + 1 soft event `music_soft_cb` para `process()` uma vez por round do mixer), usando `mid64player_decode_next` + `CC120` (*All Sound Off*). Na pausa, ambos os callbacks são removidos (custo zero) e a posição exata é preservada. Aritmética de ticks em `uint64_t` puro (`0` símbolos `soft-fp`/`debugf` em `sound.o`).
- **Fidelidade musical (`tools/build_music.py`)**: conversão dos 177 pares hardware `(ADSR1, ADSR2)` dos 577 tons musicais para geradores SF2 `34/36/37/38`, `VAB header mvol` (`100..120`), combinação `ProgAtr.mpan` + `VagAtr.pan` (114 tons) e RPN `0,0` de pitch bend range por *Program Change* (`pbmax != 2`). Volume de música via `CC11` (preserva rampas ADSR e `CC7`). Delta em `filesystem/music`: `+3.706 B` (`2.667.286 → 2.670.992 B`). Flag opcional `--legacy-adsr` para A/B.
- **Correções de SFX/API**: bug crítico de pilha em `SsUtGetDetVVol` corrigido (`overlays_engine1.c:23355-23370`), `SsUtGetVVol`/`SsUtSetVVol` e `SsSeqGetVol` com estado real, reciclagem da voz mais antiga em `sound_choose_voice(-1)`, `mixer_ch_set_limits` preguiçoso nas vozes SFX e `SpuGetAllKeysStatus` reportando `SPU_OFF` nas vozes `16..23` (protege canais de música e XA). `docs/audio_fmv_audit.md` inventaria todo o disco (17 SEQs/12 bancos, 24 bancos SFX, 6 XA/186 faixas, 27 filmes).
- **Auditoria em `ares v148 (emulador, modo oculto)`**: `0` crashes/asserts, **4/4 FMVs** (`mv21538`, `mv22625`, `mv24992`, `mv83634`) com `audio=1` e retorno limpo, **22/22 pares `pause/replay`** preservando `pos` exato (`1840..40432 ms`), **8/8 submits PCM** com `peak > 0` (`783..1832`) e `music_ms` monotônico, `keyon=30`, `vvol_bad=0`.
- **Desempenho Fase 1 (mediana de 3 rodadas, `ares v148`, emulador — não confirma hardware real)**: `titulo` `129,76 ms/t` (`+1,17%` vs Base), `fase1_inicio` `32,59 ms/t` (`1/7 >33,33`, `−5,84%` vs R2 `34,61`), `fase1_mov` `44,16 ms/t` (`+1,45%` vs Base, `−1,23%` vs R1), `fase1_pos` `38,65 ms/t` (`−5,04%` vs R2 `40,70`, `−1,73%` vs R1). Delta residual vs Base (`+0,63..+1,64 ms/t`) explicado pelo ADSR autêntico (`+0,30..+0,51 ms/t` medido via `--legacy-adsr`) + variação de layout `.text`/`.bss`.
- **Limitações restantes**: reverb sem barramento no mixer RSP da libdragon; loop points internos NRPN (`CC99=20/30`) não suportados por `mid64player`; `SsSeqCalledTbyT` no-op; erro residual de tick em mudanças de tempo (6 SEQs). Faixas XA e `[MUSIC] loop`/`steal`/`keyoff` não foram disparados nesta rota de autostart.

### F5d/F6k – Frente B fechada: zero pacotes PS1 em jogo/título e atlas HTA3 O(1)

- **Pacotes PS1 eliminados**: `herc_native_add_prim()` + `herc_AddPrim`/`herc_AddPrims` (`src/psyq/libgpu.c`), `tools/title-prims.awk`, `tools/ov-prims.awk` (`ov2`, `ov6`, `ov8`, `ov9`), e extensões em `engine1-prims.awk`/`engine3-prims.awk` (incluindo segunda forma de `addPrim` inline com `<< 8 >> 8` e pool de OT ampliado `2048 → 4096`, hash `8192`, `full` `1024`). Censo `[CENSUS]` em `ares v148 (emulador, modo oculto)`: **`guest:` vazio e `prim=0`** no Título (`q=612`), Transição (`q=1186`), Fase 1 estável (`q=2659`, `q=3559`) e **100% da Fase 2** (`q=1726`, `q=2326`; `2c:28` e `64:600` eliminados). Resta apenas `e3:4(1a0e8c-1b4f2c)` (4 pacotes de estado na entrada da Fase 1 `q=1759`, zero primitivas de desenho).
- **Atlas HTA3 compacto (`tools/build_texture_atlas.py`, `src/texture_atlas.c`, `src/texture_store.c`)**: pixels `raw` removidos (matching por `(crc32, fnv1a)` + dimensões/formato), deduplicação global de tiles de 2 KiB e paletas, compressão LZ4-HC inline, filtros O(1) por bitmask Y + hash de 256 buckets + tabela CRC32 de 256 entradas + ring cache de 4 tiles + `herc_atlas_rect_shadowed()` 1×/bloco. `texture_atlas.bin`: **`1.868.676 B → 205.061 B` (−9,11× / −1,59 MiB)**; `--merge` e `--budget-bytes` prontos.
- **Equivalência visual Fixed-VBL (`ares v148`, nativo vs `-DHERC_LEGACY_PACKETS` no mesmo commit `a61908b`)**: **`0 px diff`** em F1 (`300`, `900`, `1500`, `2200`, `3000`) e F2 (`1700`), fora dígito do contador `[FPS]`.
- **Desempenho (mediana de 3 rodadas, `ares v148`, emulador — não confirma hardware real)**: a otimização O(1) eliminou a regressão de R1 (`+18%/+25%`): `titulo` `133,26 ms/t` (`+2,7%` vs C+D), `fase1_inicio` `31,27 ms/t` (**−1,5% vs Base, −4,1% vs C+D, −8,6% vs R1**), `fase1_mov` `45,50 ms/t` (**−11,5% vs R1**, `+3,0%` vs C+D), `fase1_pos` `38,79 ms/t` (**−11,4% vs R1**, `+0,4%` vs C+D), `fase2` alinhada `113,83 ms/t` (**−17,9% vs R1**, `+2,7%` vs Base). Heap livre caiu ~268–274 KB (`ov1`: `537.104 B`, `ov2`: `968.000 B`) pelo aumento de `NATIVE_OT_POOL_SIZE` (`2048 → 4096`) e tabelas O(1) do atlas.
- **Pendente / ressalvas honestas**: o atlas HTA3 atual contém apenas os 19 assets do Título (`peak_compat_blocks=350` F1 / `352` F2, `runtime_block_converts=2021` F1 / `18040` F2). A captura `textrace_f1.log` parcial (`q=1000`) encontrou divergência de CRC de paleta em wrap (`frame 866, clut=0x38, x=896, width=256, got=d0ffbeb3, want=7961a5ee`) que precisa ser corrigida antes do empacotamento completo de F1+F2 dentro dos ~2,42 MiB de folga.

## 7. Próximos passos

Estado em 27/11 (c1ac72f): nenhuma operação da GTE emulada na ROM normal. Na fase 1 sobram ~5 pacotes PS1 por quadro e na fase 2 sobram 5,5, todos comandos de modo. O título envia ~27 pacotes de menu por quadro.

1. Desempenho do registro nativo. Na fase 2 a lista nativa deixou o quadro ~5 % mais lento que os pacotes PS1 no ares (222 contra 210 ms; registro de ~13 µs por primitiva). Medir no N64 real antes de mexer: o custo vem de acessos dispersos à memória, que o ares pode não modelar como o hardware.
2. Comandos de modo ligados pelos overlays de cada fase (OV2 80068554, ENGINE1/OV1 8006827C) e sprites de menu do título: os últimos pacotes PS1 em jogo.
3. Texturas. A fase 2 envia ~900 texturas distintas (~3 MB) durante o jogo, em sua maioria quadros de sprite. Não cabem pré-convertidas na ROM (63,1 MiB de 64). O custo restante é a conversão por bloco (~6 ms/quadro na fase 2).
4. CPU e memória: CPUState, despacho por endereço e layout de memória do PS1. A lógica recompilada é o maior custo (cerca de metade do quadro na fase 1). As trocas de registradores nas chamadas diretas (local_regs.awk grava e recarrega todos os registradores usados) são um ponto de partida medido.
5. F8 (fidelidade): testar loops, pausa e retomada de música e as demais combinações de efeitos, falas e filmes em jogo, com audição.