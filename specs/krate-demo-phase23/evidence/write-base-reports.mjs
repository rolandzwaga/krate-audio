// Stores the validation reports of the phase base (specs/krate-demo-phase23/tasks.md T011; plan section 7.1; spec SC-001,
// FR-022): node specs/krate-demo-phase23/evidence/write-base-reports.mjs
//
// It runs the application's code of the phase base. tests/unit/demo-versions.test.ts compares today's reports with these; no
// later task writes them again. Below apps/krate-demo/tests/fixtures/demo-files/phase23-base-reports/, beside reports.ts, which
// says how a report is made and which words stand in it:
//   index.json                             the phase base, and the demo files by path from the repository root
//   examples/<plugin>/<name>.{json,text}   the report and its text for every example that the phase base has
//   trials/<trial>.{json,text}             the same for the demo file of every accepted trial
// Every report is made before the first byte is written.
//
// Exit 0: written. 1: a report could not be made or written. 2: usage, no phase base, or the code or a file that it reads is not
// that of the phase base; nothing was written.
import fs from 'node:fs';
import path from 'node:path';

import { abs, errText, git, loadApp, phaseBase18 } from '../../krate-demo-phase18/evidence/lane-common.mjs';

const NAME = 'write-base-reports';
const START_RECORD = 'specs/krate-demo-phase23/evidence/records/start.md';
const APP = 'apps/krate-demo';
// Relative to apps/krate-demo, as loadApp wants it.
const FOLDER = 'tests/fixtures/demo-files/phase23-base-reports';

/** The phase base. Throws when the script must not run. */
function preconditions(argv, app) {
  if (argv.length > 0) throw new Error(`usage: node specs/krate-demo-phase23/evidence/${NAME}.mjs (no arguments)`);
  const base = phaseBase18(START_RECORD);
  const unchanged = [
    `${APP}/src`, `${APP}/contracts`, app.EXAMPLES,
    `${APP}/tests/fixtures/demo-files/profundum`, `${APP}/tests/fixtures/demo-files/seraphis`,
    ...app.TRIAL_FILES.map((file) => path.posix.join(file, '../../..')),
  ];
  const { status } = git(['diff', '--quiet', base, '--', ...unchanged]);
  if (status !== 0) throw new Error(`the code or a file that it reads is not that of the phase base ${base} (git diff exit ${status})`);
  return base;
}

/** The demo files of the phase base, by path. */
function demoFiles(base, app) {
  const { status, stdout } = git(['ls-tree', '-r', '--name-only', base, '--', app.EXAMPLES, ...app.TRIAL_FILES]);
  if (status !== 0) throw new Error(`git ls-tree of ${base} failed`);
  const files = stdout.split('\n').filter((file) => file.endsWith('.json')).sort();
  const missing = app.TRIAL_FILES.filter((file) => !files.includes(file));
  if (missing.length > 0) throw new Error(`the phase base has no ${missing.join(', ')}`);
  return files;
}

/** The seams are for tests. */
export async function main(argv, { folder = abs(`${APP}/${FOLDER}`), say = console.log } = {}) {
  let app;
  let base;
  let files;
  try {
    app = await loadApp({ [`${FOLDER}/reports.ts`]: ['EXAMPLES', 'TRIAL_FILES', 'TEXT_EXTENSION', 'pairName', 'reportPair'] });
    base = preconditions(argv, app);
    files = demoFiles(base, app);
  } catch (err) {
    say(`${NAME}: refused: ${errText(err)}`);
    return 2;
  }
  try {
    const made = new Map();
    for (const file of files) {
      const { json, text } = app.reportPair(file);
      made.set(`${app.pairName(file)}.json`, json);
      made.set(`${app.pairName(file)}${app.TEXT_EXTENSION}`, text);
    }
    made.set('index.json', `${JSON.stringify({ schemaVersion: 1, phaseBase: base, files }, null, 2)}\n`);
    for (const [file, text] of made) {
      const to = path.join(folder, ...file.split('/'));
      fs.mkdirSync(path.dirname(to), { recursive: true });
      fs.writeFileSync(to, text);
    }
    say(`${files.length} file pairs written from ${base.slice(0, 9)}`);
    say(`${NAME}: PASS ${files.length}/${files.length} checks`);
    return 0;
  } catch (err) {
    say(`${NAME}: FAIL ${errText(err)}`);
    return 1;
  }
}

if (import.meta.main) process.exitCode = await main(process.argv.slice(2));
