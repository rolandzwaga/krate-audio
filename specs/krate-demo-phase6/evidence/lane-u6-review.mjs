// lane-u6-review.mjs -- lane U6: the user's review of the Profundum sidecar (specs/krate-demo-phase6 tasks.md T018;
// plan §10 row U6, binding; spec SC-021 and the review half of SC-026). The user runs it; never an agent. Reads no
// stdin, asks nothing, opens no socket.
//
// CLI:
//   node specs/krate-demo-phase6/evidence/lane-u6-review.mjs           writes records/lane-u6/judgement.md
//   node specs/krate-demo-phase6/evidence/lane-u6-review.mjs --check   the pass rule (SC-021)
//
// Precondition (both forms): records/lane-p6/result.json exists, passed, and names the current SHA-256 of
// plugins/profundum/demo/metadata.json (zero drift: the user reviews a file the plugin agrees with), else exit 2
// "run lane P6 first".
//
// Without --check: writes records/lane-u6/judgement.md holding the sidecar's SHA-256 and one section per part of the
// file (parameters, pages, features, presets, hints), each with `Verdict: ` left empty. The user reads the sidecar beside
// plugins/profundum/MANUAL.md and fills each verdict: `accepted`, or the corrections wanted. Corrections go into the
// sidecar; lane P6 then runs again and this lane restarts (the new SHA-256 gives a fresh judgement file). A judgement
// that already names the current SHA-256 is left as it is, so filled verdicts are never overwritten.
//
// With --check: exits 0 only when every verdict is `accepted` and the recorded SHA-256 equals the committed file's. The
// committed file's bytes are taken with `git cat-file --filters HEAD:<path>` (the blob with the checkout's filters
// applied, so the bytes a checkout of HEAD writes): with core.autocrlf=true, as on the dev box, the working-tree file
// is CRLF while `git show HEAD:<path>` prints the LF blob, so a hash of `git show` could never equal the working-tree
// hash lane P6 and this script record (measured 2026-12-18 on plugins/profundum/MANUAL.md: working tree and
// `cat-file --filters` 11b1c6dd..., `git show` a2b3f4b2...). Both hashes are printed.
//
// Exit codes: 0 judgement written (or kept) / check passed; 1 check failed (each reason printed); 2 usage or a failed
// precondition (nothing written).

import { spawnSync } from 'node:child_process';
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';

import { RECORDS_DIR, REPO_ROOT, sha256File } from './lane-common.mjs';

const SIDECAR = 'plugins/profundum/demo/metadata.json';
const MANUAL = 'plugins/profundum/MANUAL.md';
const P6_RESULT = `${RECORDS_DIR}/lane-p6/result.json`;
const JUDGEMENT = `${RECORDS_DIR}/lane-u6/judgement.md`;
// One section per part of the sidecar (plan §10 row U6): heading, sidecar member.
const PARTS = [
  ['Parameters', 'parameters'],
  ['Pages', 'pages'],
  ['Features', 'features'],
  ['Presets', 'presets'],
  ['Hints', 'scenarioHints'],
];
const SHA_LINE = /^## Sidecar SHA-256:\s*`?([0-9a-f]{64})`?\s*$/m;

const USAGE = 'usage: node specs/krate-demo-phase6/evidence/lane-u6-review.mjs [--check]';

const abs = (p) => path.resolve(REPO_ROOT, p);
const sha256 = (bytes) => crypto.createHash('sha256').update(bytes).digest('hex');

function gitBytes(args) {
  const r = spawnSync('git', args, { cwd: REPO_ROOT, windowsHide: true, maxBuffer: 64 << 20 });
  return r.status === 0 && !r.error ? r.stdout : null;
}

// Lane P6's record for the current sidecar, else throws "run lane P6 first: <why>".
function requireLaneP6() {
  const why = (detail) => new Error(`run lane P6 first (${detail})`);
  if (!fs.existsSync(abs(P6_RESULT))) throw why(`${P6_RESULT} missing`);
  let result;
  try {
    result = JSON.parse(fs.readFileSync(abs(P6_RESULT), 'utf8'));
  } catch {
    throw why(`${P6_RESULT} is not JSON`);
  }
  if (result.pass !== true) throw why(`${P6_RESULT} did not pass: ${result.lastLine ?? 'no last line'}`);
  if (!fs.existsSync(abs(SIDECAR))) throw why(`${SIDECAR} missing`);
  const current = sha256File(SIDECAR);
  const recorded = result.sidecar?.sha256 ?? null;
  if (recorded !== current) throw why(`${P6_RESULT} names sidecar ${recorded}, the file is ${current} now`);
  return { result, sha: current };
}

// The recorded SHA-256 and each part's verdict text (null when its section or Verdict line is absent).
function parseJudgement(text) {
  const m = SHA_LINE.exec(text);
  const sections = new Map();
  for (const block of text.split(/^## /m).slice(1)) {
    const nl = block.indexOf('\n');
    const heading = (nl < 0 ? block : block.slice(0, nl)).trim();
    const v = /^Verdict:[ \t]*(.*)$/m.exec(nl < 0 ? '' : block.slice(nl + 1));
    sections.set(heading, v ? v[1].trim() : null);
  }
  return { sha: m ? m[1] : null, verdicts: PARTS.map(([heading]) => [heading, sections.has(heading) ? sections.get(heading) : null]) };
}

function writeJudgement(sha, p6) {
  const sidecar = JSON.parse(fs.readFileSync(abs(SIDECAR), 'utf8'));
  const lines = [
    '# Lane U6: Profundum sidecar review (SC-021)',
    '',
    `## Sidecar SHA-256: ${sha}`,
    '',
    `- File: \`${SIDECAR}\`, read beside \`${MANUAL}\`.`,
    `- Lane P6 record: \`${P6_RESULT}\` (HEAD \`${p6.head ?? 'unknown'}\`, ${p6.lastLine ?? 'passed'}).`,
    `- Written: ${new Date().toISOString()} by \`node specs/krate-demo-phase6/evidence/lane-u6-review.mjs\`.`,
    '',
    'Fill each `Verdict: ` with `accepted`, or with the corrections wanted. Corrections go into the sidecar; lane P6',
    'then runs again and this review restarts. The pass rule:',
    '`node specs/krate-demo-phase6/evidence/lane-u6-review.mjs --check` (every verdict `accepted`, and the SHA-256',
    'above equals the committed file\'s).',
    '',
  ];
  for (const [heading, member] of PARTS) {
    const entries = Array.isArray(sidecar[member]) ? sidecar[member] : [];
    lines.push(`## ${heading}`, '', `\`${member}\`: ${entries.length} entries.`, '', 'Verdict: ', '');
  }
  fs.mkdirSync(path.dirname(abs(JUDGEMENT)), { recursive: true });
  fs.writeFileSync(abs(JUDGEMENT), lines.join('\n'));
}

function main(argv) {
  const checkMode = argv.length === 1 && argv[0] === '--check';
  if (!(argv.length === 0 || checkMode)) {
    process.stderr.write(`lane-u6-review: unexpected argument "${argv[0]}"\n${USAGE}\n`);
    return 2;
  }

  let p6;
  try {
    p6 = requireLaneP6();
  } catch (err) {
    console.log(`lane-u6-review: refused: ${err.message}`);
    return 2;
  }

  const existing = fs.existsSync(abs(JUDGEMENT)) ? fs.readFileSync(abs(JUDGEMENT), 'utf8') : null;

  if (!checkMode) {
    if (existing !== null) {
      const prior = parseJudgement(existing).sha;
      if (prior === p6.sha) {
        console.log(`lane-u6-review: ${JUDGEMENT} already names sidecar ${p6.sha}; kept as it is (fill its verdicts)`);
        return 0;
      }
      console.log(`lane-u6-review: ${JUDGEMENT} named sidecar ${prior ?? 'none'}; restarting the review for ${p6.sha}`);
    }
    writeJudgement(p6.sha, p6.result);
    console.log(`lane-u6-review: wrote ${JUDGEMENT} for sidecar ${p6.sha}`);
    return 0;
  }

  // ---- --check ---------------------------------------------------------------------------------------------------
  if (existing === null) {
    console.log(`lane-u6-review: refused: ${JUDGEMENT} missing (run node specs/krate-demo-phase6/evidence/lane-u6-review.mjs first)`);
    return 2;
  }
  const judgement = parseJudgement(existing);
  const failures = [];
  for (const [heading, verdict] of judgement.verdicts) {
    const accepted = verdict !== null && /^accepted$/i.test(verdict);
    console.log(`${accepted ? 'PASS' : 'FAIL'} ${heading}: Verdict: ${verdict === null ? '(section or Verdict line missing)' : verdict || '(empty)'}`);
    if (!accepted) failures.push(heading);
  }
  const filtered = gitBytes(['cat-file', '--filters', `HEAD:${SIDECAR}`]);
  const blob = gitBytes(['show', `HEAD:${SIDECAR}`]);
  const committed = filtered === null ? null : sha256(filtered);
  console.log(`recorded sidecar SHA-256:              ${judgement.sha ?? '(missing)'}`);
  console.log(`committed (git cat-file --filters HEAD): ${committed ?? `(${SIDECAR} not in HEAD)`}`);
  console.log(`committed blob (git show HEAD):        ${blob === null ? `(${SIDECAR} not in HEAD)` : sha256(blob)}`);
  const shaPass = judgement.sha !== null && committed !== null && judgement.sha === committed;
  console.log(`${shaPass ? 'PASS' : 'FAIL'} SHA-256: the recorded SHA-256 equals the committed file's`);
  if (!shaPass) failures.push('SHA-256');

  if (failures.length === 0) {
    console.log(`lane-u6-review: PASS ${PARTS.length + 1}/${PARTS.length + 1} checks (every verdict accepted, SHA-256 equals the committed sidecar)`);
    return 0;
  }
  console.log(`lane-u6-review: FAIL ${failures.join(', ')}`);
  return 1;
}

process.exitCode = main(process.argv.slice(2));
