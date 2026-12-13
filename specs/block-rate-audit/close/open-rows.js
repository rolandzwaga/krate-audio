// One-off closing script of T7.2 (not a repo tool): writes open-rows.md, the rows still listed per plugin grouped by label.
const fs = require('fs');
const path = require('path');
const root = path.resolve(__dirname, '../../..');
const plugins = ['iterum', 'disrumpo', 'ruinae', 'innexus', 'gradus', 'membrum', 'seraphis', 'vorago', 'profundum'];
const md = ['# Open baseline rows after T7.2 (measured, NOT closed)', '',
  'Rows still listed in each plugins/<p>/tests/block_rate_baseline.txt, grouped by the label on the line.', ''];
const totals = {};
for (const p of plugins) {
  const lines = fs.readFileSync(path.join(root, 'plugins', p, 'tests', 'block_rate_baseline.txt'), 'utf8').split(/\r?\n/);
  const t = {};
  let n = 0;
  for (const l of lines) {
    if (!l.trim() || l.startsWith('#')) continue;
    n++;
    const m = l.match(/\s+# (.*)$/);
    const lab = (m ? m[1] : '(none)').replace(/ @(windows|linux|macos)$/, '');
    t[lab] = (t[lab] || 0) + 1;
  }
  totals[p] = n;
  md.push(`## ${p}: ${n} rows`, '', '| rows | label |', '|---|---|');
  for (const [k, v] of Object.entries(t).sort((a, b) => b[1] - a[1])) md.push(`| ${v} | ${k} |`);
  md.push('');
}
md.push('Lint ratchet: tools/lint-block-rate-probe-baseline.json keeps plugins/gradus/src/processor/processor.cpp processContext:1 (open).', '');
fs.writeFileSync(path.join(__dirname, 'open-rows.md'), md.join('\n'));
console.log(JSON.stringify(totals));
