// One-off closing script of T7.2 (not a repo tool).
// usage: node close-compare.js <rowsDir> [--apply]
// Reads the closing CSVs, classifies every baseline line (stale / still failing), lists unlisted failing rows,
// compares with the audit's rows-<key>.csv, and with --apply deletes the stale lines from the baselines.
const fs = require('fs');
const path = require('path');
const root = path.resolve(__dirname, '../../..');
const rowsDir = process.argv[2];
const apply = process.argv.includes('--apply');
const plugins = ['iterum', 'disrumpo', 'ruinae', 'innexus', 'gradus', 'membrum', 'seraphis', 'vorago', 'profundum'];

function parseCsv(text) {
  const rows = [];
  let i = 0, field = '', row = [], inq = false;
  while (i < text.length) {
    const c = text[i];
    if (inq) {
      if (c === '"') { if (text[i + 1] === '"') { field += '"'; i++; } else inq = false; }
      else field += c;
    } else if (c === '"') inq = true;
    else if (c === ',') { row.push(field); field = ''; }
    else if (c === '\n') { row.push(field); rows.push(row); row = []; field = ''; }
    else if (c !== '\r') field += c;
    i++;
  }
  if (field || row.length) { row.push(field); rows.push(row); }
  return rows;
}
const isBad = (v) => v === 'bad' || v === 'error';
const out = [];
const summary = [];
const notClosed = {};
for (const p of plugins) {
  const closing = new Map(); // caseKey -> {verdict,value,bar,detail}
  const closingNoCase = new Map();
  const files = fs.readdirSync(rowsDir).filter((f) => f.startsWith(p + '-') && f.endsWith('.csv'));
  for (const f of files) {
    const cname = f.slice(p.length + 1, -4);
    const rs = parseCsv(fs.readFileSync(path.join(rowsDir, f), 'utf8'));
    for (const r of rs.slice(1)) {
      if (r.length < 10) continue;
      const [, scenario, check, config, metric, value, unit, bar, verdict, detail] = r;
      const k = [cname, scenario, check, config, metric].join('|');
      closing.set(k, { verdict, value, bar, detail, check });
      closingNoCase.set([scenario, check, config, metric].join('|'), { verdict, value });
    }
  }
  const bpath = path.join(root, 'plugins', p, 'tests', 'block_rate_baseline.txt');
  const lines = require('child_process').execSync('git show HEAD:plugins/' + p + '/tests/block_rate_baseline.txt', {cwd: root, maxBuffer: 1 << 26}).toString().split('\n');
  const keep = [], stale = [], still = [];
  let listed = 0;
  const listedKeys = new Set();
  for (const ln of lines) {
    if (!ln.trim() || ln.startsWith('#') || ln.startsWith('  #')) { keep.push(ln); continue; }
    const key = ln.split(' #')[0].replace(/ @(windows|linux|macos)$/, '').trim();
    listed++;
    listedKeys.add(key);
    const c = closing.get(key);
    if (c && c.verdict !== 'ok') { keep.push(ln); still.push({ ln, c }); }
    else { stale.push({ ln, c }); if (!c) console.log('STALE-NOROW', ln); }
  }
  // drop label-only comment lines that belong to deleted rows? (labels are inline in this format; keep all comments)
  const unlisted = [];
  for (const [k, c] of closing) if (isBad(c.verdict) && !listedKeys.has(k)) unlisted.push([k, c]);
  // audit comparison
  const auditPath = path.join(root, 'specs/block-rate-audit/probes', `rows-${p}.csv`);
  let auditBad = 0, nowOk = 0, stillBad = 0, gone = 0;
  const audit = parseCsv(fs.readFileSync(auditPath, 'utf8')).slice(1);
  const auditKeys = new Set();
  for (const r of audit) {
    if (r.length < 10) continue;
    const k = [r[1], r[2], r[3], r[4]].join('|');
    auditKeys.add(k);
    if (!isBad(r[8])) continue;
    auditBad++;
    const n = closingNoCase.get(k);
    if (!n) gone++; else if (isBad(n.verdict)) stillBad++; else nowOk++;
  }
  let closingBad = 0, newBad = 0;
  for (const [k, c] of closing) if (isBad(c.verdict)) { closingBad++; if (!auditKeys.has(k.split('|').slice(1).join('|'))) newBad++; }
  summary.push({ p, auditBad, nowOk, stillBad, gone, closingBad, newBad, listed, stale: stale.length, left: still.length, unlisted: unlisted.length });
  out.push(`## ${p}: listed ${listed}, stale ${stale.length}, still failing ${still.length}, unlisted failing ${unlisted.length}`);
  for (const [k, c] of unlisted.slice(0, 30)) out.push(`  UNLISTED ${k} value=${c.value} bar=${c.bar} ${c.detail}`);
  notClosed[p] = still;
  if (apply) fs.writeFileSync(bpath, keep.join('\n'));
}
fs.writeFileSync(path.join(__dirname, 'close-compare.out.txt'), out.join('\n') + '\n');
const md = ['# Rows compared with the audit (T7.2)', '',
  '| plugin | audit bad+error rows | now ok | still bad | row gone | closing bad+error | closing bad not in audit | baseline lines before | stale deleted | lines left |',
  '|---|---|---|---|---|---|---|---|---|---|'];
for (const s of summary) md.push(`| ${s.p} | ${s.auditBad} | ${s.nowOk} | ${s.stillBad} | ${s.gone} | ${s.closingBad} | ${s.newBad} | ${s.listed} | ${s.stale} | ${s.left} |`);
fs.writeFileSync(path.join(__dirname, 'rows-compare.md'), md.join('\n') + '\n');
// annotation tallies of what is left
const tally = [];
for (const p of plugins) {
  const t = {};
  for (const { ln } of notClosed[p]) {
    const m = ln.match(/ # (.*)$/);
    const lab = (m ? m[1] : '(none)').replace(/ @(windows|linux|macos)$/, '');
    t[lab] = (t[lab] || 0) + 1;
  }
  tally.push(`## ${p}`);
  for (const [k, v] of Object.entries(t).sort((a, b) => b[1] - a[1])) tally.push(`${v}\t${k}`);
}
fs.writeFileSync(path.join(__dirname, 'left-tally.txt'), tally.join('\n') + '\n');
console.log(md.join('\n'));
