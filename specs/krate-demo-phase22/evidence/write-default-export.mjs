// Stores what the default export and the preview write before Phase 22 changes any code (specs/krate-demo-phase22/tasks.md
// T011; plan 7.1; SC-019, SC-036). Run ONCE: node specs/krate-demo-phase22/evidence/write-default-export.mjs
//
// Writes into apps/krate-demo/tests/fixtures/assembly/default-export/, beside projects.ts, which holds the projects:
//   <project>/{assembly.json, preview-assembly.json, subtitles.srt}   the hashes in `files` replaced by one word
//   render-configuration.schema.json                                 the bytes of the phase base
//   README.md                                                        names the phase base
// The projects are made in a new temporary folder with a fake FFmpeg. Everything is made before the first byte is written.
//
// Exit 0: written. 1: a project could not be exported or previewed; nothing was written. 2: usage, no phase base,
// apps/krate-demo/src is not that of the phase base, or the texts are there already; nothing was started.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

import { abs, errText, git, loadApp, phaseBase18 } from '../../krate-demo-phase18/evidence/lane-common.mjs';

const NAME = 'write-default-export';
const START_RECORD = 'specs/krate-demo-phase22/evidence/records/start.md';
const SOURCES = 'apps/krate-demo/src';
const SCHEMA = 'apps/krate-demo/contracts/assembly/render-configuration.schema.json';
// Relative to apps/krate-demo, as loadApp wants it.
const FOLDER = 'tests/fixtures/assembly/default-export';

export const readmeText = (base) => `# Texts of the default export and the preview

Written once by \`specs/krate-demo-phase22/evidence/write-default-export.mjs\` with the code of this commit, the phase base
of Krate Demo Phase 22:

    ${base}

- \`projects.ts\`: the projects, and how their texts are made. The test and the script share it.
- \`<project>/\`: \`render/assembly.json\`, \`render/preview-assembly.json\` and \`media/subtitles.srt\` of that project. The
  hashes in \`files\` are digests of generated sound files, so one fixed word stands in their place.
- \`render-configuration.schema.json\`: the bytes of \`contracts/assembly/render-configuration.schema.json\` at that commit.

\`tests/unit/assembly-default-unchanged.test.ts\` compares them with today's code, byte for byte. A difference means that the
default export or the preview has changed. These files are never written again to make the test pass.
`;

/** The phase base. Throws when the script must not run. */
function preconditions(argv, folder) {
  if (argv.length > 0) throw new Error(`usage: node specs/krate-demo-phase22/evidence/${NAME}.mjs (no arguments)`);
  const base = phaseBase18(START_RECORD);
  if (git(['diff', '--quiet', base, '--', SOURCES]).status !== 0) throw new Error(`${SOURCES} is not that of the phase base ${base}`);
  if (fs.existsSync(path.join(folder, 'README.md'))) throw new Error(`${folder} has its texts already; they are written once`);
  return base;
}

/** The texts of every project by path in the folder. */
async function projectTexts(say) {
  const { DEFAULT_EXPORT_PROJECTS, textsOf } = await loadApp({ [`${FOLDER}/projects.ts`]: ['DEFAULT_EXPORT_PROJECTS', 'textsOf'] });
  const made = new Map();
  const temp = fs.realpathSync.native(fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p22-write-default-export-')));
  try {
    for (const entry of DEFAULT_EXPORT_PROJECTS) {
      const root = path.join(temp, entry.name);
      fs.mkdirSync(root);
      const texts = Object.entries(await textsOf(entry, root));
      for (const [file, text] of texts) made.set(`${entry.name}/${file}`, text);
      say(`${entry.name}: ${texts.map(([file, text]) => `${file} ${Buffer.byteLength(text)} bytes`).join(', ')}`);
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
    const schema = git(['show', `${base}:${SCHEMA}`]);
    if (schema.status !== 0) throw new Error(`git show of ${SCHEMA} failed`);
    files.set(path.posix.basename(SCHEMA), schema.stdout);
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
