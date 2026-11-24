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


- F1 validada 24/11: ELF residente .text 3,69 MB -> 410 KB. Heap livre: 3,83 MB no boot; 2,28 MB com o titulo; 0,59 MB com engine1+ov1+titulo retido (titulo ocupa 1,55 MB e engine1 1,37 MB carregados, mais que o .text). 254 s no Ares sem trap; FPS igual a base (inicio da fase 6-9, depois 9-11). Pendente F1b: liberar a imagem anterior num ponto seguro (trampolim sem aninhamento).
