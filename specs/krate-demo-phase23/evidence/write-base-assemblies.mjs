// Stores what the preview, the export and the export with a preset make before Phase 23 changes any code
// (specs/krate-demo-phase23/tasks.md T010; plan 7.1; SC-010). Run ONCE:
//   node specs/krate-demo-phase23/evidence/write-base-assemblies.mjs
//
// Writes into apps/krate-demo/tests/fixtures/assembly/phase23-base/, beside projects.ts, which holds the projects:
//   <project>/<run>/<text>   see README.md there
//   README.md                names the phase base
// The projects are made in a new temporary folder with a fake FFmpeg. Everything is made before the first byte is written.
//
// Exit 0: written. 1: a run failed; nothing was written. 2: usage, no phase base, apps/krate-demo/src is not that of the
// phase base, or the texts are there already; nothing was started.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

import { abs, errText, git, loadApp, phaseBase18 } from '../../krate-demo-phase18/evidence/lane-common.mjs';

const NAME = 'write-base-assemblies';
const START_RECORD = 'specs/krate-demo-phase23/evidence/records/start.md';
const SOURCES = 'apps/krate-demo/src';
// Relative to apps/krate-demo, as loadApp wants it.
const FOLDER = 'tests/fixtures/assembly/phase23-base';

export const readmeText = (base) => `# Texts of the assembly without shots

Written once by \`specs/krate-demo-phase23/evidence/${NAME}.mjs\` with the code of this commit, the phase base of
Krate Demo Phase 23:

    ${base}

- \`projects.ts\`: the four projects, and how their texts are made. The test and the script share it.
- \`<project>/<run>/\`: the texts of one run. A run is \`preview\`, \`export\` or the ID of a publishing preset; the runs of a
  project are made one after the other, in this order.
  - \`assembly.json\`, \`subtitles.srt\`: as the run writes them. A preview writes no subtitles: its file holds the text that
    its cues would give.
  - \`project.json\`: the manifest after the run. A preview records nothing.
  - \`graph.txt\`, \`text.ass\`, \`chapters.txt\`: the filter graph, the drawn texts and the chapters that FFmpeg gets.
  - \`thumbnail-plan.json\`: only for a preset, what \`planThumbnail\` gives.

Fixed words stand in place of what varies: the hash of a file that is generated sound, is made from it, or holds a folder or
the limits (in the assembly and the plan: every hash), and in the manifest the times, the plugin's folder and the sizes of
the files that hold a folder or the limits.

\`tests/unit/assembly-unchanged.test.ts\` compares them with today's code, byte for byte. A difference means that the output
of a project without shots and without a template has changed. These files are never written again to make the test pass.
`;

/** The phase base. Throws when the script must not run. */
function preconditions(argv, folder) {
  if (argv.length > 0) throw new Error(`usage: node specs/krate-demo-phase23/evidence/${NAME}.mjs (no arguments)`);
  const base = phaseBase18(START_RECORD);
  if (git(['diff', '--quiet', base, '--', SOURCES]).status !== 0) throw new Error(`${SOURCES} is not that of the phase base ${base}`);
  if (fs.existsSync(path.join(folder, 'README.md'))) throw new Error(`${folder} has its texts already; they are written once`);
  return base;
}

/** The texts of every project by path in the folder. */
async function projectTexts(say) {
  const { BASE_PROJECTS, baseTextsOf } = await loadApp({ [`${FOLDER}/projects.ts`]: ['BASE_PROJECTS', 'baseTextsOf'] });
  const made = new Map();
  const temp = fs.realpathSync.native(fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p23-write-base-assemblies-')));
  try {
    for (const entry of BASE_PROJECTS) {
      const root = path.join(temp, entry.name);
      fs.mkdirSync(root);
      const texts = await baseTextsOf(entry, root);
      for (const [file, text] of texts) made.set(file, text);
      say(`${entry.name}: ${texts.size} texts`);
    }
  } finally {
    fs.rmSync(temp, { recursive: true, force: true });
  }
  return made;
}

/** The seams are for tests. */
export async function main(argv, { folder = abs(`apps/krate-demo/${FOLDER}`), say = console.log } = {}) {
  let base;
  try {
    base = preconditions(argv, folder);
  } catch (err) {
    say(`${NAME}: refused: ${errText(err)}`);
    return 2;
  }
  try {
    const files = await projectTexts(say);
    files.set('README.md', readmeText(base)); // the last one: it says that the others are there
    for (const [file, text] of files) {
      const to = path.join(folder, ...file.split('/'));
      fs.mkdirSync(path.dirname(to), { recursive: true });
      fs.writeFileSync(to, text);
    }
    say(`${NAME}: PASS ${files.size}/${files.size} checks (files written from ${base.slice(0, 9)})`);
    return 0;
  } catch (err) {
    say(`${NAME}: FAIL ${errText(err)}`);
    return 1;
  }
}

if (import.meta.main) process.exitCode = await main(process.argv.slice(2));
