// uso: ares-test trace.js ROM SAIDA.trace INICIO_S DURACAO_S  -- traco de execucao (blocos de PC) da janela, sem renderizador
const [rom, out, t0, dur] = ares.args;
ares.setHomebrew(true); ares.setRenderer("none"); ares.setRecompiler(false); ares.loadRom(rom); ares.resume();
for (let s = 0; s < Number(t0); s += 5) ares.wait(5);
ares.cpuTraceStart(out, {maxBytes: 2 ** 31}); ares.wait(Number(dur)); console.log(JSON.stringify(ares.cpuTraceStop()));
