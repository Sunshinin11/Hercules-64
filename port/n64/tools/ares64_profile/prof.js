// uso: ares-test prof.js ROM INICIO_S DURACAO_S SAIDA.json [HIST]
const [rom, t0, dur, out, hist] = ares.args;
ares.setHomebrew(true); ares.setRenderer("none"); ares.loadRom(rom); ares.resume();
for (let s = 0; s < Number(t0); s += 5) ares.wait(5);
ares.cpuProfileStart(); if (hist) ares.dcacheHistStart();
const c0 = ares.cpuCacheStats().cpuCycles;
for (let s = 0; s < Number(dur); s += 5) ares.wait(5);
const cyc = ares.cpuCacheStats().cpuCycles - c0;
const rows = ares.cpuProfile(); if (hist) ares.dcacheHistWrite(hist);
console.log("JANELA ciclos=" + cyc);
ares.writeFile(out, JSON.stringify(rows.map(r => ({name: r.name, addr: r.addr, size: r.size || 0, calls: r.calls, excl: r.exclTicks, incl: r.inclTicks, ifill: r.iFillBytesOwn, dfill: r.dFillBytesOwn}))));
