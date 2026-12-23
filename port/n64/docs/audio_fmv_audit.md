# Auditoria de Áudio e Filmes — Hercules 64 (Frente D)

Inventário completo de áudio e vídeo do disco `SCES-00891` (`Disney's Action Game featuring Hercules (Europe).bin`), matriz de auditoria estática (o que foi corrigido e o que permanece pendente/limitado) e checklist de validação em runtime para o Auditor independente no Ares.

---

## 1. Inventário Completo do Disco (`SCES-00891`)

### 1.1 Músicas (`SND/MU.*`, `SND/SEQ.*`) — 17 SEQs únicas (18 entradas), 12 bancos SF64

| Arquivo | LBA | Tamanho (B) | Banco VAB/SF64 | Progs / Amostras | SEQ (FNV-1a 64 B) | Div / Tempo inicial (µs) | Ticks | Tempo evs | PB evs | Observações |
| --- | ---: | ---: | --- | :---: | --- | :---: | ---: | ---: | ---: | --- |
| `SND/MU.0` | 665 | 317116 | `18528863` | 27 / 28 | `a09719fd` | 384 / 338980 | 172224 | 0 | 511 | `ch9` usa progs `[12,15,22]`; `pb=(7,7)` em `ch0/p1` |
| `SND/MU.1` | 820 | 211211 | `a8be05e4` | 16 / 30 | `45944610` | 384 / 333330 | 96384 | 74 | 372 | `pb=(5,5)` em `ch5/p6`; `pb=(4,4)` em `ch7/p14`, `ch10/p8` |
| `SND/MU.2` | 924 | 192593 | `5d174681` | 10 / 27 | `9149dfa4` | 384 / 495860 | 90624 | 0 | 213 | `pb=(2,2)` em todos os canais com bend |
| `SND/MU.3` | 1019 | 235587 | `e62318c8` | 23 / 42 | `40ba0623` | 384 / 379740 | 245952 | 0 | 0 | 1098 eventos CC7 |
| `SND/MU.4` | 1135 | 44671 | *(sem banco)* | — | `c9330b7b` | 384 / 428570 | 107027 | 0 | 0 | Duplicata exata de `SND/SEQ.00`; `ch9` prog `[13]` |
| `SND/MU.5` | 1157 | 206677 | `10fb7478` | 11 / 31 | `60f60a31` | 384 / 240000 | 264380 | 0 | 0 | Tempo fixo |
| `SND/MU.6` | 1258 | 180160 | `c2aa13fc` | 14 / 16 | `77290aae` | 384 / 600000 | 101376 | 1 | 0 | `ch9` prog `[5]`; 928 eventos CC7 |
| `SND/MU.7` | 1346 | 189753 | `bddc35f5` | 9 / 29 | `b22dbf47` | 384 / 379110 | 89376 | 61 | 24 | 875 eventos CC7 |
| `SND/MU.8` | 1439 | 220988 | `1db53b56` | 11 / 33 | `c3f866ba` | 384 / 456270 | 129394 | 0 | 0 | Tempo fixo |
| `SND/MU.9` | 1547 | 248198 | `f93f885b` | 14 / 26 | `f1663933` | 384 / 400000 | 166464 | 2 | 0 | `ch9` prog `[5]`; 1388 eventos CC7 |
| `SND/MU.10` | 1669 | 240214 | `10b08ae2` | 15 / 33 | `cd8fb6df` | 384 / 396015 | 141504 | 0 | 0 | Tempo fixo |
| `SND/MU.11` | 1787 | 209801 | `475dd652` | 15 / 35 | `47efea63` | 384 / 674150 | 103104 | 0 | 0 | 833 eventos CC7 |
| `SND/MU.12` | 1890 | 445480 | `c782f671` | 32 / 51 | `f47c34ec` | 384 / 379740 | 43200 | 0 | 24 | `pb=(7,7)` em `ch14/p1` |
| `SND/MU.12` | 1890 | — | `c782f671` | — | `98850673` | 384 / 500000 | 49920 | 0 | 4 | 820 eventos CC7 |
| `SND/MU.12` | 1890 | — | `c782f671` | — | `c600d911` | 384 / 333330 | 78720 | 92 | 190 | `ch9` prog `[15]`; cauda muda com mapa de tempo após tick 38784 |
| `SND/MU.12` | 1890 | — | `c782f671` | — | `3467c6af` | 384 / 508470 | 21888 | 0 | 41 | `ch9` prog `[10]` |
| `SND/MU.12` | 1890 | — | `c782f671` | — | `5a062348` | 384 / 357140 | 129408 | 2 | 291 | `ch9` prog `[10]`; `pb=(7,7)` em `ch5/p26`; 2912 eventos CC7 |
| `SND/SEQ.00` | 4295 | 44671 | *(sem banco)* | — | `c9330b7b` | 384 / 428570 | 107027 | 0 | 0 | Duplicata de `SND/MU.4` |

**Propriedades auditadas nos 12 bancos musicais:**
- Total de tons: **577**, **177** pares hardware `(ADSR1, ADSR2)` únicos.
- VAB header `mvol`: `100` (`MU.0`, `MU.10`), `110` (`MU.1`, `MU.2`, `MU.5–9`, `MU.12`), `120` (`MU.3`, `MU.11`).
- `ProgAtr.mpan`: faixa `10..125`; **114 tons** possuem `ProgAtr.mpan != 64` e `VagAtr.pan != 64` simultaneamente.
- Flags de fim ADPCM VAG: apenas `{1, 3}` (zero `noEnd`, zero `multiLoop`, zero `shortLoops`, zero flag `7`).
- CCs usados nas 17 SEQs: exclusivamente `{6, 7, 10, 98, 99}`. **Nenhuma SEQ usa CC11 (Expression).**
- `CC 99=20 / 30` e `CC 99=16 / 98=16 / 6=N` são marcadores NRPN PsyQ de loop/controle; `sf64_synth` ignora NRPN e `mid64player` não suporta loop points internos.

### 1.2 Efeitos Sonoros (`SND/SN.0`..`SND/SN.24`) — 24 bancos únicos (25 arquivos)

| Arquivo | LBA | Tamanho (B) | ID (`HSB1`) | Progs / Tons / Amostras | Loops | Observação |
| --- | ---: | ---: | --- | :---: | :---: | --- |
| `SND/SN.0` | 2108 | 120076 | `025140c9` | 7 / 7 / 6 | 2 | Header `mvol=100` |
| `SND/SN.1` | 2167 | 191724 | `649a3695` | 51 / 51 / 36 | 3 | — |
| `SND/SN.2` | 2261 | 251660 | `882acb3c` | 39 / 39 / 34 | 8 | — |
| `SND/SN.3` | 2384 | 172876 | `11158627` | 48 / 48 / 40 | 1 | — |
| `SND/SN.4` | 2469 | 154364 | `7de2510d` | 25 / 25 / 21 | 2 | — |
| `SND/SN.5` | 2545 | 221708 | `fad3f097` | 59 / 59 / 45 | 5 | — |
| `SND/SN.6` | 2654 | 236732 | `5e2d218f` | 30 / 30 / 29 | 2 | — |
| `SND/SN.7` | 2770 | 244380 | `eca193f8` | 43 / 43 / 31 | 6 | — |
| `SND/SN.8` | 2890 | 255324 | `bb449807` | 40 / 40 / 35 | 2 | — |
| `SND/SN.9` | 3015 | 187996 | `313bbc5f` | 37 / 37 / 28 | 3 | 11 tons modo `4` (reverb) |
| `SND/SN.10` | 3107 | 232332 | `6b903dae` | 40 / 40 / 31 | 3 | 38 tons modo `4` |
| `SND/SN.11` | 3221 | 194012 | `bdb14362` | 16 / 16 / 14 | 3 | 16 tons modo `4` |
| `SND/SN.12` | 3316 | 181148 | `b0a3ce47` | 33 / 33 / 29 | 4 | — |
| `SND/SN.13` | 3405 | 193628 | `8e7c9205` | 56 / 56 / 42 | 6 | — |
| `SND/SN.14` | 3500 | 129260 | `ea8bda22` | 30 / 30 / 24 | 5 | — |
| `SND/SN.15` | 3564 | 193628 | `007a6998` | 56 / 56 / 42 | 6 | — |
| `SND/SN.16` | 3659 | 193628 | `007a6998` | 56 / 56 / 42 | 6 | Duplicata exata de `SND/SN.15` |
| `SND/SN.17` | 3754 | 183132 | `cb366869` | 50 / 50 / 40 | 5 | — |
| `SND/SN.18` | 3844 | 132380 | `48dbde98` | 38 / 38 / 31 | 3 | — |
| `SND/SN.19` | 3909 | 132380 | `a4cffeb6` | 38 / 38 / 31 | 3 | — |
| `SND/SN.20` | 3974 | 109692 | `9117a25a` | 22 / 22 / 19 | 4 | — |
| `SND/SN.21` | 4028 | 146764 | `b3efd595` | 28 / 28 / 24 | 5 | — |
| `SND/SN.22` | 4100 | 109692 | `e6a59d9a` | 22 / 22 / 19 | 4 | 13 tons modo `4` |
| `SND/SN.23` | 4154 | 165916 | `2bbbfe1e` | 47 / 47 / 37 | 4 | 38 tons modo `4` |
| `SND/SN.24` | 4236 | 119948 | `1ea043e2` | 17 / 17 / 15 | 4 | — |

**Totais SFX:** 928 tons, 99 amostras com loop (`flags=3`, zero `shortLoops`, zero `noEnd`), 646 one-shots (`flags=1`). `ProgAtr.mpan == 64` em todos os 928 tons.

### 1.3 Diálogos XA (`XA/XA1`..`XA6`) — 6 arquivos, 186 faixas ativas em `rom:/xa/index.bin`

Todos os 6 arquivos têm subheader coding `0x04` (**18900 Hz, mono, 4-bit ADPCM**). `build_xa.py` decodifica para PCM 24000 Hz e comprime em `wav64` nível 3 (Opus).

| Arquivo | Intervalo LBA | Setores | Canais com áudio em `index.bin` | `.wav64` ausentes |
| --- | :---: | ---: | ---: | ---: |
| `XA/XA1.` | `148648..150152` | 1504 | 31 | 0 |
| `XA/XA2.` | `150152..152232` | 2080 | 31 | 0 |
| `XA/XA3.` | `152232..153032` | 800 | 31 | 0 |
| `XA/XA4.` | `153032..155784` | 2752 | 31 | 0 |
| `XA/XA5.` | `155784..157320` | 1536 | 31 | 0 |
| `XA/XA6.` | `157320..158504` | 1184 | 31 | 0 |

### 1.4 Filmes (`MV/M1..M26`, `MV/MT3`) — 27 filmes

Todos os 27 filmes têm trilha de áudio coding `0x04` (**18900 Hz, mono, 4-bit ADPCM**). Todos possuem `.h264` e `.wav64` presentes em `port/n64/filesystem/`.

| Filme | `movie_id` (LBA) | Setores | Tamanho STR (B) | `.h264` / `.wav64` |
| --- | ---: | ---: | ---: | :---: |
| `MV/M1.` | 21538 | 1087 | 2226176 | OK / OK |
| `MV/M2.` | 22625 | 2367 | 4847616 | OK / OK |
| `MV/M3.` | 24992 | 1087 | 2226176 | OK / OK |
| `MV/M4.` | 26079 | 1695 | 3471360 | OK / OK |
| `MV/M5.` | 27774 | 1695 | 3471360 | OK / OK |
| `MV/M6.` | 29469 | 1471 | 3012608 | OK / OK |
| `MV/M7.` | 30940 | 1823 | 3733504 | OK / OK |
| `MV/M8.` | 32763 | 1183 | 2422784 | OK / OK |
| `MV/M9.` | 33946 | 3007 | 6158336 | OK / OK |
| `MV/M10.` | 36953 | 1599 | 3274752 | OK / OK |
| `MV/M11.` | 38552 | 3039 | 6223872 | OK / OK |
| `MV/M12.` | 41591 | 5311 | 10876928 | OK / OK |
| `MV/M13.` | 46902 | 4223 | 8648704 | OK / OK |
| `MV/M14.` | 51125 | 18495 | 37877760 | OK / OK |
| `MV/M15.` | 69620 | 3519 | 7206912 | OK / OK |
| `MV/M16.` | 73139 | 10495 | 21493760 | OK / OK |
| `MV/M17.` | 83634 | 10975 | 22476800 | OK / OK |
| `MV/M18.` | 94609 | 8031 | 16447488 | OK / OK |
| `MV/M19.` | 102640 | 1791 | 3667968 | OK / OK |
| `MV/M20.` | 104431 | 703 | 1439744 | OK / OK |
| `MV/M21.` | 105134 | 2751 | 5634048 | OK / OK |
| `MV/M22.` | 107885 | 1183 | 2422784 | OK / OK |
| `MV/M23.` | 109068 | 1183 | 2422784 | OK / OK |
| `MV/M24.` | 110251 | 4255 | 8714240 | OK / OK |
| `MV/M25.` | 114506 | 2847 | 5830656 | OK / OK |
| `MV/M26.` | 117353 | 9311 | 19068928 | OK / OK |
| `MV/MT3.` | 126664 | 21983 | 45021184 | OK / OK |

---

## 2. Matriz de Auditoria Estática e Correções Aplicadas

| Área | Achado | Estado | Arquivo(s) |
| --- | --- | --- | --- |
| Pausa / retomada de música | `herc_SsSeqPause` chamava `herc_music_stop` (destruindo player/banco/synth) e `herc_SsSeqReplay` reiniciava do zero. A API `mid64.h` da libdragon não possui `pause`, `resume` ou `seek`. | **Corrigido** — sequenciador dirigido via API pública `mid64player_decode_next` + `mixer_add_event` + `mixer_add_soft_event` + `midi_target_t`. Pausa congela cursor, tick, tempo, atraso em amostras e todos os 16 canais MIDI; envia CC120 (*All Sound Off*) e retoma do ponto exato sem rewind/reload. | `sound.c`, `libsnd.c`, `herc_sound.h` |
| Volume de música (`SsSeqSetVol` / `SsSetMVol`) | `herc_music_volume` chamava `mixer_ch_set_gain` nos canais `16..30`, cancelando rampas de envelope ADSR do `sf64_synth` e ignorando `master_left`/`master_right`. | **Corrigido** — volume de música aplicado via CC11 (`sf64_synth_set_expression`), preservando rampas ADSR e CC7 da SEQ (nenhuma das 17 SEQs usa CC11), e respeitando `SsSetMVol`. | `sound.c` |
| `SsSeqGetVol` | Retornava `0x7F7F` fixo e não preenchia `*voll`/`*volr`. | **Corrigido** — lê `vol_left`/`vol_right` reais via `herc_music_get_volume` e escreve nos ponteiros `a1`/`a2` se não nulos. | `sound.c`, `libsnd.c`, `herc_sound.h` |
| Envoltórias ADSR musicais | `build_music.py` descartava todos os 177 pares hardware `(ADSR1, ADSR2)` dos 577 tons musicais. | **Corrigido** — simulação PSX-SPX a 44100 Hz convertida para geradores SF2 `34 (attackVolEnv)`, `36 (decayVolEnv)`, `37 (sustainVolEnv)` e `38 (releaseVolEnv)`, incluindo decaimento de sustain quando `SL=15, Sd=1, Sr<127`. | `build_sound_banks.py`, `build_music.py` |
| Pan/volume VAB musical | `build_music.py` ignorava `VAB header mvol` (`100..120`) e `ProgAtr.mpan` (`10..125`, afetando 114 tons com ambos `!= 64`). | **Corrigido** — atenuação inclui `vab_mvol`; pan combina `clamp(prog_pan + tone_pan - 64, 0, 127)`. | `build_sound_banks.py`, `build_music.py` |
| Pitch bend range musical | `pbmax` de até ±7 semitons (`MU.0`, `MU.12`) e ±4/±5 (`MU.1`) era perdido (SF64 usa ±2 por padrão). | **Corrigido** — emite RPN `0,0` (`CC101=0, CC100=0, CC6=pbmax, CC38=0, CC101=127, CC100=127`) após cada *Program Change* com `pbmax != 2`. | `build_music.py` |
| Impacto de tamanho em ROM | Limite de 64 MiB apertado (`filesystem/` ~62.5 MiB). | **Validado** — regeneração de `music/` aumentou apenas **+3706 bytes** (`2667286` → `2670992` bytes, +0,14%). | `filesystem/music/*` (ignorado pelo git) |
| `SsUtGetDetVVol` / `SsUtGetVVol` / `SsUtSetVVol` | `herc_SsUtGetDetVVol` era no-op, deixando lixo de pilha em `sp+44`/`sp+46` que `overlays_engine1.c` gravava e depois repassava a `SsUtSetDetVVol`! `SsUtGetVVol`/`SsUtSetVVol` eram no-ops. | **Corrigido** — `herc_sound_get_voice_volume` preenche `*left`/`*right` reais (ou `0, 0` com retorno `-1` se voz inativa); `SsUtSetVVol` delega para `herc_sound_set_voice_volume`. | `sound.c`, `libsnd.c`, `herc_sound.h` |
| Alocação/reciclagem de vozes SFX | `sound_choose_voice(-1)` retornava `-1` e descartava SFX quando todas as 16 vozes estavam ocupadas. | **Corrigido** — `start_seq` monotônico recicla a voz ativa mais antiga quando as 16 vozes estão ocupadas. | `sound.c` |
| Realocação de buffers de mixer SFX | `mixer_ch_set_limits(voice, 16, 88200.0f, 0)` era chamado em todo `herc_sound_key_on`. | **Corrigido** — movido para `sound_init()` (executado uma única vez). | `sound.c` |
| `SsSeqOpen` em erro | Retornava `0` (índice válido!) em erro de ponteiro/banco/magic; o jogo testa `== -1`. | **Corrigido** — retorna `-1`. | `sound.c` |
| `SpuGetAllKeysStatus` | Consultava índices `0..23` em `herc_sound_voice_playing` (apenas `0..15` são SFX). | **Documentado/explícito** — `0..15` retornam status real, `16..23` retornam `0` (`SPU_OFF`), protegendo os canais de música (`16..30`) e XA (`31`). | `libspu.c` |
| Volume master em XA | `herc_sound_set_volume` não atualizava o canal XA se estivesse tocando. | **Corrigido** — atualiza `XA_CHANNEL` imediatamente quando `xa_open`. | `sound.c` |
| Instrumentação de auditoria | Logs mínimos e sem pausa/replay/loop/steal/keyoff/fim de XA/contagem de quadros FMV. | **Corrigido** — `-DHERC_SOUND_AUDIT` e `-DHERC_FMV_AUDIT` ampliados (custo zero quando desligadas). | `sound.c`, `movies.c` |
| Reverb SPU / PsyQ (`SsUtReverb*`, `SsUtSetReverb*`) | Sem barramento de reverb no mixer RSP da libdragon. | **Permanece sem efeito (stub)** — mantém retornos compatíveis e `HLOG`. | `libsnd.c`, `libspu.c` |
| Loop points internos NRPN (`CC99=20/30`) | `mid64player` só suporta loop de sequência inteira (0 até fim). | **Limitação da libdragon** — documentada; loop atual reinicia do tick 0. | `sound.c`, `build_music.py` |
| Transições de tempo sem callback em `mid64player_decode_next` | As 6 SEQs com eventos de tempo (`MU.1`, `MU.6`, `MU.7`, `MU.9`, `MU.12/c600d911`, `MU.12/5a062348`) usam o tempo do segmento anterior até o próximo evento de canal e aplicam o novo tempo logo após. | **Limitação conhecida da API pública `mid64.h`** — erro residual pequeno (< 15 ms em passagens densas) e evita corromper a cauda silenciosa de `MU.12/c600d911`. | `sound.c` |
| `libcd.c` (arquivo compartilhado — NÃO editado) | `CdlSetfilter` ignora `param+0` (file byte; todos os arquivos XA do jogo usam `file=1`) e `herc_cd_poll` dispara `s_cd_ready_cb` uma única vez ao iniciar XA (sem callback de fim). | **Observação** — fora da propriedade da Frente D; não requer patch urgente. | `libcd.c` |

---

## 3. Checklist de Validação em Runtime (Auditor no Ares)

Compilar com:
```bash
make -C port/n64 HERC_DEFS='-DHERC_SOUND_AUDIT -DHERC_FMV_AUDIT -DHERC_AUTOSTART=1 -DHERC_FPSLOG=1'
```

Verificar no log do Ares:
1. **Música — abertura, reprodução e envoltórias/pitch bend**:
   - Presença de `[MUSIC] open track=...`, `[MUSIC] play rom:/music/xxxxxxxx.mid64 bank=xxxxxxxx duration=... ppqn=384 tempo=... loop=1`.
   - Presença de `[AUDIO] PCM submitted, samples=... peak=... music_ms=... paused=0` com `peak > 0` e `music_ms` avançando monotonicamente.
   - Audição: instrumentos com ataque/decay/release naturais (sem cortes secos/estalos), balanço estéreo e pitch bends corretos (especialmente `MU.0`, `MU.1` e `MU.12`).
2. **Música — pausa e retomada reais**:
   - Pausar o jogo (Start): verificar `[MUSIC] pause track=... pos=T ms remaining_samples=N`.
   - Enquanto pausado: verificar silêncio da música (SFX de menu ainda podem tocar).
   - Despausar: verificar `[MUSIC] replay(resume) track=... pos=T ms delay_samples=N` com **mesmo `pos`** (não voltou para `0 ms`!).
3. **Música — volume**:
   - Alterar volume no menu: verificar `[MUSIC] vol track=... L=... R=... master=.../...` sem cancelar envelopes nem estourar volume.
4. **Música — loop**:
   - Ao final de faixa com `loop=1`, verificar `[MUSIC] loop track=...` sem travamento nem silêncio permanente.
5. **SFX**:
   - Verificar `[SFX] bank=... key=... found=1`, `[SFX] keyon b=... p=... t=... n=... f=... v=... rate=... vol=.../...`.
   - Verificar eventual `[SFX] steal voice=...` em cenas densas (não deve haver falha por falta de voz).
   - Verificar que não há `[SFX] vvol out of 0..127 range` inesperado.
   - Verificar ausência de estouro ou mutação aleatória de volume ao pausar/despausar (correção de `SsUtGetDetVVol`).
6. **XA**:
   - Ao disparar fala XA, verificar `[XA] play rom:/xa/xxxxxxxx.wav64 LBA=... channel=... rate=24000 bits=16 length=...`.
   - Ao término natural, verificar `[XA] ended LBA=... channel=...`.
7. **Filmes (FMV)**:
   - Ao reproduzir intro/cutscene: verificar `[FMV] play rom:/mvXXXXX.h264 id=... flags=0x... video_bytes=... audio_bytes=...`.
   - No frame 1: verificar `[FMV] rendered frame 1, sound track=present`.
   - Ao pular ou terminar: verificar `[FMV] returned id=... frames=... time=...s audio=1 skip_keys=0x...`.
   - Após `herc_after_movie()`: verificar que vídeo volta corretamente e o áudio/música reinicializa limpo na próxima chamada (`[MUSIC] play ...` / `[SFX] keyon ...`).
