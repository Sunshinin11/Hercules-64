// uso: ares-test logrun.js ROM DURACAO_S SAIDA.txt  -- roda sem entrada e grava as linhas [FT]/[SHOT_*]/[HASH]/SHOT do log do jogo
const [rom, dur, out, rend] = ares.args;
ares.setHomebrew(true); ares.setRenderer(rend || "none"); ares.loadRom(rom); ares.resume();
for (let s = 0; s < Number(dur); s += 5) ares.wait(5);
const lg = String(ares.log()).split("\n").filter(l => /^\[FT\]|SHOT_|^\[HASH|^[0-9]+\*[0-9A-F]{4},/.test(l.trim()) || /\*[0-9A-F]{4},/.test(l));
ares.writeFile(out, lg.join("\n"));
console.log("LOGRUN linhas=" + lg.length);
