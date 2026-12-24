/* Alinha o inicio do heap a 16 KB (= tamanho do cache de instrucoes do VR4300).
 *
 * Os DSOs do jogo sao carregados no heap; o endereco deles (modulo 16 KB) decide quais funcoes disputam as mesmas linhas
 * do cache de instrucoes. Sem isto, qualquer mudanca no tamanho do executavel desloca os DSOs e a ordem achada pelo
 * simulador (tools/icache_layout) deixa de valer. Um objeto COMMON com alinhamento de 16 KB e o ultimo do .bss do
 * n64.ld, entao __bss_end (inicio do heap) fica sempre no mesmo lugar dentro da janela de 16 KB. */
__attribute__((common, aligned(16384), used)) char herc_heap_align_pad[16];
/* Referencia a partir do main: sem ela o --gc-sections descarta o objeto. */
void herc_heap_align_touch(void) { *(volatile char *)herc_heap_align_pad = 0; }
