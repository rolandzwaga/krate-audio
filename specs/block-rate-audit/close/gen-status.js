// One-off closing script of T7.2 (not a repo tool): writes baseline-status.md from the baselines in the tree.
const fs = require('fs');
const path = require('path');
const cp = require('child_process');
const root = path.resolve(__dirname, '../../..');
process.chdir(root);
const plugins = ['iterum', 'disrumpo', 'ruinae', 'innexus', 'gradus', 'membrum', 'seraphis', 'vorago', 'profundum'];
// owner task of each finding
const owner = {};
const status = {};
for (const f of fs.readdirSync('specs/block-rate-audit/tasks')) {
  const t = fs.readFileSync('specs/block-rate-audit/tasks/' + f, 'utf8');
  const m = t.match(/"task_id":\s*"([^"]+)"[\s\S]*?"finding_ids":\s*\[([^\]]*)\]/);
  if (!m) continue;
  for (const id of m[2].match(/BR-\d+/g) || []) (owner[id] = owner[id] || []).push(m[1]);
}
const log = cp.execSync('git log --format=%s', { maxBuffer: 1 << 26 }).toString();
const committed = (tid) => new RegExp('\\b' + tid.replace('.', '\\.') + '\\b').test(log);
const exceptions = { 'BR-183': 'T5.45 (user, 2026-12-07): rows kept as accepted exceptions', 'BR-049': 'T5.46 R2 (a) (user, 2026-12-06): BR-049 stays open as a recorded exception' };
const md = ['# Baseline status at the close of the block-rate fix plan (T7.2)', '',
  'Source: closing run of every `[block-rate]` case of the nine plugins, `[long]` included (`rows-compare.md` for the measurements).',
  'Classes: **tied** = the row is a recorded accepted exception (BR-183 T5.45, BR-049 T5.46) or carries a `ruled <date>` label (a user ruling recorded in the plan table, incl. R-RATE); **not closed** = every other row (its owning task is committed and the row still fails, or it is `# unassigned`, or its ruling chose to fix and the fix did not close it).', ''];
const notClosedBr = {};
let totAll = 0, totTied = 0;
for (const p of plugins) {
  const lines = fs.readFileSync(`plugins/${p}/tests/block_rate_baseline.txt`, 'utf8').split('\n').filter((l) => l.trim() && !l.startsWith('#'));
  let tied = 0, ruled = 0, nc = 0;
  const byLabel = {};
  for (const l of lines) {
    const lab = (l.match(/ # (.*)$/) || [, '(none)'])[1].replace(/ @(windows|linux|macos)$/, '');
    const ids = lab.match(/BR-\d+/g) || [];
    const isRuled = /ruled \d{4}-\d\d-\d\d/.test(lab);
    const isExc = ids.length > 0 && ids.every((i) => exceptions[i]);
    if (isExc) tied++; else if (isRuled) ruled++; else { nc++; for (const i of ids.length ? ids : ['unassigned']) notClosedBr[i] = (notClosedBr[i] || 0) + 1; }
    byLabel[lab] = (byLabel[lab] || 0) + 1;
  }
  totAll += lines.length; totTied += tied + ruled;
  md.push(`## ${p}`, '', `Rows left: ${lines.length}. Tied to an accepted exception: ${tied}. Carrying a user ruling label: ${ruled}. Not closed: ${nc}.`, '');
}
md.push('## Not-closed rows by finding (all plugins; the row keys are the baseline files)', '', '| finding | rows | owning task(s) | task named in a commit subject |', '|---|---|---|---|');
for (const [id, n] of Object.entries(notClosedBr).sort((a, b) => b[1] - a[1])) {
  const o = owner[id] || [];
  md.push(`| ${id} | ${n} | ${o.join(', ') || '-'} | ${o.map((t) => t + (committed(t) ? ' yes' : ' no')).join(', ') || '-'} |`);
}
md.push('', '## Accepted exceptions', '');
for (const [k, v] of Object.entries(exceptions)) md.push(`- ${k}: ${v}`);
md.push('', `Totals: ${totAll} rows left over the nine baselines; tied or ruled ${totTied}; not closed ${totAll - totTied}.`);
fs.writeFileSync(path.join(__dirname, 'baseline-status.md'), md.join('\n') + '\n');
console.log(md.slice(-3).join('\n'));
