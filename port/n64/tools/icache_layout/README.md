# icache_layout — ordem do código para o cache de instruções do VR4300 (Hercules 64)

O cache de instruções do VR4300 tem 16 KB, mapeamento direto, linhas de 32 bytes: duas funções cujos endereços diferem de um
múltiplo de 16 KB disputam as mesmas linhas. O laço de faces do engine1 (funções recompiladas de 6 a 13 KB cada) mais o
registro/desenho nativo tocam ~300 KB de código por segundo emulado; só a ordem das funções muda o número de recargas.
Estas ferramentas pegam um traço exato do **ares-64** (`cpuTraceStart`), simulam o cache para qualquer ordem das seções `.text`
da imagem principal (exe) e do DSO engine1, e procuram (recozimento simulado) a ordem com menos recargas. O resultado são os
arquivos `hot_exe.ld` e `hot_overlays_engine1.ld` (`--section-ordering-file`), usados pelo Makefile (`HERC_HOT=0` desliga).
O simulador reproduz a contagem de recargas do próprio traço com erro de ~0,02%.

Os DSOs são carregados no heap; `src/heap_align.c` mantém o início do heap alinhado a 16 KB para o endereço do DSO (módulo
16 KB) não mudar quando o executável muda de tamanho. Só muda **ordem e posição**: nada de código, dado ou comportamento.

## Passos (a partir de `port/n64`, com a ROM de medição já compilada sem `hot_*.ld`, ou com, desde que o `.map` seja o dela)

1. Traço (fase 1, 110 s de jogo, 1,5 s de janela): `ares-test tools/icache_layout/trace.js ROM.z64 x.trace 110 1.5`
2. `python3 tools/icache_layout/mapsec.py build/hercules_n64.map exe.json` e
   `python3 tools/icache_layout/mapsec.py build/dso_elf/overlays_engine1.map e1.json` (alinhamento de cada seção vem dos objetos).
3. Base do DSO no traço (perfil `prof.js` + `symmap.py`): `BASE`.
4. `python3 tools/icache_layout/prep.py ic x.trace exe:exe:exe.json:80000400 engine1:dso:e1.json:BASE`
5. `cc -O3 -o icsim tools/icache_layout/icsim.c -lm && ./icsim ic opt 900 11 full` (modo `full`: toda função executada entra
   na lista, então mudar código que não roda no quadro não desloca o código do quadro). `./icsim ic rep ic.best` lista as seções
   que mais recarregam.
6. `python3 tools/icache_layout/mkld.py ic ic.best 0 > hot_exe.ld` e `... 1 > hot_overlays_engine1.ld`; recompile e meça de novo.

---

# icache_layout — code order for the VR4300 instruction cache (Hercules 64)

The VR4300 instruction cache is 16 KB, direct-mapped, 32-byte lines: two functions whose addresses differ by a multiple of
16 KB fight for the same lines. The engine1 face loop (recompiled functions of 6 to 13 KB each) plus the native OT
registration/drawing touch ~300 KB of code per emulated second; only the function order changes the number of refills. These
tools take an exact **ares-64** trace (`cpuTraceStart`), simulate the cache for any order of the `.text` sections of the main
image (exe) and of the engine1 DSO, and search (simulated annealing) for the order with the fewest refills. The result is
`hot_exe.ld` and `hot_overlays_engine1.ld` (`--section-ordering-file`), used by the Makefile (`HERC_HOT=0` turns it off). The
simulator reproduces the trace's own refill count within ~0.02%.

DSOs are loaded into the heap; `src/heap_align.c` keeps the heap start 16 KB-aligned so the DSO address (mod 16 KB) does not move
when the executable changes size. Only **order and position** change: no code, data or behaviour. The steps are the same as above.
