// One-off closing script of T7.2 (not a repo tool): applies the user's ruling of 2026-12-10 for the unlisted failing rate rows.
// Disrumpo / Ruinae rows with a listed rate sibling: R-RATE phase 7. Every other row: T7.5 regression held.
const fs = require('fs');
const path = require('path');
const root = path.resolve(__dirname, '../../..');
const out = fs.readFileSync(path.join(__dirname, 'close-compare.out.txt'), 'utf8').split('\n');
let plug = '';
const adds = {};
const report = [];
for (const l of out) {
  const m = l.match(/^## (\w+):/);
  if (m) { plug = m[1]; adds[plug] = adds[plug] || []; continue; }
  const u = l.match(/^  UNLISTED (.*?) value=(\S+) bar=(\S+)/);
  if (!u) continue;
  adds[plug].push({ key: u[1], value: u[2], bar: u[3] });
}
for (const p of Object.keys(adds)) {
  if (!adds[p].length) continue;
  const f = path.join(root, 'plugins', p, 'tests', 'block_rate_baseline.txt');
  const lines = fs.readFileSync(f, 'utf8').split('\n');
  const T7 = '# T7.5 regression under investigation, held 2026-12-10 (not accepted)';
  for (const a of adds[p]) {
    const k = a.key.split('|');
    const scen = k[1];
    const sib = [];
    lines.forEach((ln, i) => {
      if (!ln.trim() || ln.startsWith('#') || ln.startsWith('  #')) return;
      const kf = ln.split(' #')[0].split('|');
      if (kf[1] === scen && kf[2] === 'rate') sib.push(i);
    });
    const rateRule = (p === 'disrumpo' || p === 'ruinae') && sib.length > 0;
    let line, at;
    if (rateRule) {
      const ids = new Set();
      for (const i of sib) {
        const lab = (lines[i].match(/ # (.*)$/) || [, ''])[1].replace(/ ruled .*$/, '').replace(/ @\w+$/, '');
        for (const b of lab.match(/BR-\d+/g) || []) ids.add(b);
      }
      const label = ids.size ? [...ids].join(', ') : 'unassigned';
      line = `${a.key}  # ${label} ruled 2026-12-10 (R-RATE phase 7)`;
      at = sib[sib.length - 1] + 1;
    } else {
      line = `${a.key}  ${T7}`;
      at = sib.length ? sib[sib.length - 1] + 1 : lines.length;
      if (at === lines.length && lines[lines.length - 1] === '') at = lines.length - 1;
    }
    lines.splice(at, 0, line);
    report.push(`${p}\t${rateRule ? 'R-RATE' : 'T7.5'}\tsiblings=${sib.length}\t${a.key}\tvalue=${a.value}\tbar=${a.bar}`);
  }
  fs.writeFileSync(f, lines.join('\n'));
}
console.log(report.join('\n'));
