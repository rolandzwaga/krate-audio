// Test code of Krate Demo Phase 16 (specs/krate-demo-phase16 tasks.md T024, correction 4): a trial record as lane T16
// leaves it, planted in a test's own folder on the fixture plugin. Every round goes through Phase 8's runRound, so its
// report is the application's own validator's, and through settle. Starts node only (the `validate` child): no plugin, no
// host. No lane script imports this file.
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';

import { runRound } from '../../krate-demo-phase8/evidence/lane-t8-trial.mjs';
import { abs, loadApp, sha256File, writeJson } from './lane-common.mjs';
import { recordMarkdown, settle } from './trial-record.mjs';
import { requestText } from './trial-rules.mjs';

const app = await loadApp({
  'src/authoring/catalog.ts': ['buildCatalog', 'serializeCatalog'],
  'src/metadata/views.ts': ['authoringView'],
  'src/validator/tables.ts': ['tables'],
  'tests/helpers/fixture-project.ts': ['buildFixtureProject'],
});

const FIXTURE_DIR = 'apps/krate-demo/tests/fixtures/demo-files/fixture-reference';
const readJson = (file) => JSON.parse(fs.readFileSync(file, 'utf8'));
const sha256 = (bytes) => crypto.createHash('sha256').update(bytes).digest('hex');

const MANUAL_BYTES = Buffer.from('<!DOCTYPE html>\n<h2 id="output-gain">Gain</h2>\n<h2 id="output-bypass">Bypass</h2>\n', 'utf8');
/** What every planted trial was given: the manual's address and its hash. */
export const PLANTED_MANUAL = Object.freeze({ manualUrl: 'https://example.com/manual.html', manualSha256: sha256(MANUAL_BYTES) });

// The fixture's snapshot has a control for one parameter only; the second one gets its own on the same page.
function snapshotWithControls() {
  const snapshot = readJson(abs(`${FIXTURE_DIR}/plugin-metadata.json`));
  snapshot.presentation.schema.elements.push({ actions: ['highlight', 'clear_highlight'], id: 'controls.bypass_control',
    label: 'Bypass', parent: 'main.controls_tab', relatedParameters: ['output.bypass'], type: 'control' });
  return snapshot;
}

/** A complete file (every point of FR-014), then changed by `change(document)`. */
export function plantedDemo(change = () => {}) {
  const demo = readJson(abs(`${FIXTURE_DIR}/demo.json`));
  demo.provenance = { ...PLANTED_MANUAL, model: 'Example model 1' };
  const { actions } = demo.segments[1];
  const wait = actions.findIndex((a) => a.type === 'wait');
  // 3500 ms as before, with the switch of the second parameter after 1500 ms.
  actions.splice(wait, 1, { type: 'wait', durationMs: 1500 }, { type: 'set_parameter', parameterId: 'output.bypass', value: 1 },
    { type: 'wait', durationMs: 2000 });
  actions.unshift({ type: 'presentation', action: 'highlight', elementId: 'controls.gain_control' });
  change(demo);
  return demo;
}

const bypassSwitch = (demo) => demo.segments[1].actions.find((a) => a.parameterId === 'output.bypass');
const LACKING = {
  3: (demo) => { bypassSwitch(demo).value = 0; },   // set, but to the value it had
  5: (demo) => { delete demo.demoType; },
};
/** A valid file that lacks these points of FR-014 (3 and 5 can be planted). */
export const demoLacking = (...points) => plantedDemo((demo) => points.forEach((point) => LACKING[point](demo)));
/** A file with an error: a parameter the plugin does not have. */
export const invalidDemo = () => plantedDemo((demo) => { bypassSwitch(demo).parameterId = 'output.invented'; });

const replyWith = (demo) => `Here is the file.\n\n\`\`\`json\n${JSON.stringify(demo, null, 2)}\n\`\`\`\n\nThat is all.\n`;

/** Fills in the user's part of record.md: `fields` by label, and the lines under "## Lessons". */
export function fillRecord(recordDir, fields = {}, lessons = ['- none']) {
  const file = path.join(recordDir, 'record.md');
  const values = {
    Model: 'Example model 1', 'How the pack was supplied': 'the pack folder, attached as files',
    'How the manual was supplied': 'whole', 'Format reminders sent': '0', ...fields,
  };
  const heading = '## Lessons\n';
  const [own] = fs.readFileSync(file, 'utf8').split(heading);
  const lines = own.split('\n').map((line) => {
    const label = /^([^:]+):/.exec(line)?.[1] ?? '';
    if (Object.hasOwn(values, label)) return `${label}: ${values[label]}`;
    return /^Round \d+ file is /.test(label) ? `${label}: yes` : line;
  });
  fs.writeFileSync(file, `${lines.join('\n')}${heading}\n${lessons.join('\n')}\n`);
}

/**
 * Plants <root>/<date>-<plugin>-phase16-<attempt>/ and gives its path. The project it was made with is gone afterwards.
 * rounds: [{ demo, withSentence?, feedback? }] in order; `demo` is the reply's document, `feedback` the user's text after a
 * complete round. confirmation: true for the last round's file, false for none, or the member itself. finished: false
 * leaves out record.md, finishedAt and the confirmation. fields and lessons: as fillRecord takes them.
 */
export async function plantTrial(root, {
  rounds = [{ demo: plantedDemo() }], confirmation = true, finished = true, plugin = 'alpha', date = '2026-12-25', attempt = 1,
  fields, lessons,
} = {}) {
  const recordDir = path.join(root, `${date}-${plugin}-phase16-${attempt}`);
  const at = (...names) => path.join(recordDir, ...names);
  fs.mkdirSync(recordDir, { recursive: true });
  const scratch = fs.mkdtempSync(path.join(root, 'planting-'));
  try {
    const wanted = snapshotWithControls();
    const project = await app.buildFixtureProject(scratch, { record: 'none',
      snapshot: (own) => ({ ...wanted, build: { ...own.build, pluginVersion: wanted.build.pluginVersion } }) });
    const snapshot = project.snapshot();
    const { build } = snapshot;
    project.writeArtifact('plugin-build', undefined, `${JSON.stringify({ schemaVersion: 1, ...build }, null, 2)}\n`);
    for (const kind of ['demo-file', 'plugin-build', 'plugin-metadata']) await project.record(kind);
    // The other folders the child could write to; the project's own environment has LOCALAPPDATA in the scratch folder.
    const folders = new Map(['TEMP', 'TMP', 'APPDATA', 'ProgramData'].map((name) => [name.toLowerCase(), scratch]));
    const env = Object.fromEntries(Object.entries(project.env).map(([name, v]) => [name, folders.get(name.toLowerCase()) ?? v]));

    // What `start` stores.
    fs.copyFileSync(abs(`${FIXTURE_DIR}/run-configuration.json`), path.join(project.dir, 'run-configuration.json'));
    fs.copyFileSync(path.join(project.dir, 'run-configuration.json'), at('run-configuration.json'));
    fs.copyFileSync(project.absPathOf('plugin-metadata'), at('plugin-metadata.json'));
    fs.copyFileSync(project.absPathOf('plugin-build'), at('plugin-build.json'));
    const pack = `${snapshot.plugin.id}-authoring-pack`;
    const catalog = Buffer.from(app.serializeCatalog(app.buildCatalog({
      view: app.authoringView(snapshot), tables: app.tables(snapshot), snapshotSha256: sha256File(at('plugin-metadata.json')),
      pluginBuild: { pluginVersion: build.pluginVersion, bundleSha256: build.bundleSha256 },
      krateDemoVersion: '0.1.0', formatVersion: 1,
    })), 'utf8');
    fs.mkdirSync(at(pack));
    fs.writeFileSync(at(pack, 'catalog.json'), catalog);
    const size = `bytes=${catalog.length} characters=${[...catalog.toString('utf8')].length}`;
    fs.writeFileSync(at('pack-listing.txt'),
      `pack ${pack}\nfile catalog.json ${size} sha256=${sha256(catalog)}\ntotal files=1 ${size}\n`);
    fs.writeFileSync(at('manual.html'), MANUAL_BYTES);
    fs.writeFileSync(at('request.md'), requestText(PLANTED_MANUAL)
      .replace('Approximate duration:', 'Approximate duration: about 8 seconds'));
    writeJson(at('trial.json'), {
      schemaVersion: 1, attempt, date, plugin, packListingSha256: sha256File(at('pack-listing.txt')),
      manualSha256: PLANTED_MANUAL.manualSha256, rounds: [], dataFile: `specs/planted/acceptance-${plugin}.json`,
      manualUrl: PLANTED_MANUAL.manualUrl, runConfigurationSha256: sha256File(at('run-configuration.json')),
    });

    const stored = new Map();   // the first round of each reply
    for (const [i, { demo, withSentence = false, feedback }] of rounds.entries()) {
      const inRound = (name) => at('rounds', String(i + 1), name);
      const key = JSON.stringify([demo, withSentence]);
      if (stored.has(key)) {
        // runRound would write the same files again, 0.7 s later; settle puts in what depends on the rounds before.
        fs.cpSync(at('rounds', String(stored.get(key))), at('rounds', String(i + 1)), { recursive: true });
        writeJson(inRound('round.json'), { ...readJson(inRound('round.json')), round: i + 1, feedback: false });
      } else {
        const reply = path.join(scratch, 'reply.txt');
        fs.writeFileSync(reply, replyWith(demo));
        const result = await runRound(recordDir, reply, { withSentence, projectDir: project.dir, env });
        if (result.code !== 0) throw new Error(`planted round ${i + 1}: ${result.lines.join(' | ')}`);
        stored.set(key, i + 1);
      }
      settle(recordDir);
      if (feedback !== undefined) {
        fs.writeFileSync(inRound('message.txt'), feedback);
        writeJson(inRound('round.json'), { ...readJson(inRound('round.json')), feedback: true });
      }
    }
  } finally {
    fs.rmSync(scratch, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });
  }
  if (!finished) return recordDir;

  fs.writeFileSync(at('record.md'), recordMarkdown(recordDir));
  fillRecord(recordDir, fields, lessons);
  const trial = { ...readJson(at('trial.json')), finishedAt: `${date}T12:00:00.000Z` };
  if (confirmation === true) {
    trial.confirmation = { demoSha256: sha256File(at('rounds', String(rounds.length), 'demo.json')), at: `${date}T12:05:00.000Z` };
  } else if (confirmation !== false) {
    trial.confirmation = confirmation;
  }
  writeJson(at('trial.json'), trial);
  return recordDir;
}
