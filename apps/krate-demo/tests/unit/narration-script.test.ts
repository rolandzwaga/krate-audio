// `krate-demo narration-script` and the narration script (specs/krate-demo-phase14/plan.md sections 3.11, 3.13 and 4.1;
// spec FR-001 to FR-006, SC-001, SC-002; tasks.md T032). The expected texts in tests/fixtures/narration/ are written by
// hand, never copied from the output.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { Ajv2020 } from 'ajv/dist/2020.js';
import { describe, expect, it } from 'vitest';

import { packageVersion } from '../../src/cli/help.ts';
import { narrationScriptCommand } from '../../src/cli/narration-script.ts';
import type { NarrationCommandDeps } from '../../src/cli/narration-script.ts';
import { runCli } from '../../src/cli/run.ts';
import type { CliIo } from '../../src/cli/run.ts';
import { validateCommand } from '../../src/cli/validate.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import { createNarrationImporter } from '../../src/narration/importer.ts';
import type { NarrationScript } from '../../src/narration/script.ts';
import { nodeNarrationFs } from '../../src/narration/wav-writer.ts';
import type { NarrationFs } from '../../src/narration/wav-writer.ts';
import { openProject } from '../../src/project/index.ts';
import type { DemoFile } from '../../src/validator/types.ts';
import { DEMO_FILES_DIR } from '../helpers/demo-files.ts';
import { buildEngineProject } from '../helpers/engine-project.ts';
import type { EngineProject, EngineProjectOptions } from '../helpers/engine-project.ts';
import { listTree } from '../helpers/listing.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p14-script-');

const FIXTURES_DIR = fileURLToPath(new URL('../fixtures/narration/', import.meta.url));
const CONTRACTS_DIR = fileURLToPath(new URL('../../contracts/', import.meta.url));
/** The plugin's snapshot: the reference file has none of its own (tests/unit/reference-files.test.ts). */
const PROFUNDUM_SNAPSHOT = path.join(DEMO_FILES_DIR, 'profundum', 'plugin-metadata.json');

const readJson = (file: string): unknown => JSON.parse(fs.readFileSync(file, 'utf8'));
const REFERENCE = readJson(path.join(DEMO_FILES_DIR, 'profundum-reference', 'demo.json')) as DemoFile;
const HINTS = readJson(path.join(FIXTURES_DIR, 'hints-demo.json')) as DemoFile;

const TEXT_FILE = 'narration-script.txt';
const JSON_FILE = 'narration-script.json';

interface Outcome {
  readonly code: number;
  readonly stdout: string;
  readonly stderr: string;
}

/** Runs `command` with an in-memory io whose cwd is the temp root. */
async function outcomeOf(env: NodeJS.ProcessEnv, command: (io: CliIo) => Promise<number>): Promise<Outcome> {
  let stdout = '';
  let stderr = '';
  const code = await command({
    cwd: temp.path,
    env,
    stdout: (t) => {
      stdout += t;
    },
    stderr: (t) => {
      stderr += t;
    },
  });
  return { code, stdout, stderr };
}

const exportScript = (project: EngineProject, out: string): Promise<Outcome> =>
  outcomeOf(project.env, (io) => runCli(['narration-script', 'project', '--out', out], io));

const validate = (project: EngineProject): Promise<Outcome> =>
  outcomeOf(project.env, (io) => validateCommand([project.dir], io));

async function validProject(demo: DemoFile, options?: Partial<EngineProjectOptions>): Promise<EngineProject> {
  const project = await buildEngineProject(temp.path, { demo, ...options });
  const { code, stdout, stderr } = await validate(project);
  expect(code, stdout + stderr).toBe(0);
  return project;
}

const outFile = (out: string, name: string): Buffer => fs.readFileSync(path.join(temp.path, out, name));
const readScript = (out: string): NarrationScript => JSON.parse(outFile(out, JSON_FILE).toString('utf8')) as NarrationScript;

/** The errors of `value` under `urn:krate-demo:narration-script:v1`; [] when it passes. */
function schemaErrors(value: unknown): unknown {
  const ajv = new Ajv2020({ strict: true, allErrors: true });
  ajv.addSchema(readJson(path.join(CONTRACTS_DIR, 'presentation', 'common.schema.json')) as object);
  const check = ajv.compile(readJson(path.join(CONTRACTS_DIR, 'narration', 'narration-script.schema.json')) as object);
  return check(value) ? [] : check.errors;
}

/** Exports `demo` to `<temp>/out` and compares the text form with the committed file, byte for byte. */
async function exportAndCompare(demo: DemoFile, expectedText: string): Promise<NarrationScript> {
  const project = await validProject(demo);
  const before = listTree(project.dir);
  expect(await exportScript(project, 'out')).toEqual({ code: 0, stdout: `${TEXT_FILE}\n${JSON_FILE}\n`, stderr: '' });
  expect(listTree(project.dir)).toEqual(before);
  expect(fs.readdirSync(path.join(temp.path, 'out')).sort()).toEqual([JSON_FILE, TEXT_FILE]);

  const text = outFile('out', TEXT_FILE);
  const expected = fs.readFileSync(path.join(FIXTURES_DIR, expectedText));
  expect(text.toString('utf8')).toBe(expected.toString('utf8'));
  expect(text.equals(expected)).toBe(true);

  const script = readScript('out');
  expect(schemaErrors(script)).toEqual([]);
  return script;
}

describe('SC-001 the script (FR-001, FR-003 to FR-006)', () => {
  it("the reference file's script equals the committed text", async () => {
    const script = await exportAndCompare(REFERENCE, 'reference.txt');
    expect(script).toEqual({
      schemaVersion: 1,
      generatedBy: { name: 'krate-demo', version: packageVersion() },
      pluginId: 'profundum',
      title: 'Profundum reference: the Mass, the Bass Morph and a live preset change',
      acceptedExtensions: ['.wav', '.flac', '.mp3', '.m4a'],
      pronunciation: [],
      segments: [
        {
          narrationSegmentId: 'the_mass_voice',
          demoSegmentId: 'the_mass',
          demoSegmentTitle: 'The Mass',
          text: 'Mass makes one note lighter or heavier. Here it turns from heavy toward light while a low line plays, ' +
            'and then the Edge moves the upper harmonics.',
          estimatedDurationMs: 5000,
          pronunciationHints: {},
          deliveryNotes: null,
          expectedFileName: 'the_mass_voice.wav',
        },
        {
          narrationSegmentId: 'bass_morph_voice',
          demoSegmentId: 'bass_morph',
          demoSegmentTitle: 'Bass Morph',
          text: 'Edit Target picks endpoint B without changing the sound. Morph Position then carries the sound from A to B.',
          estimatedDurationMs: 4500,
          pronunciationHints: {},
          deliveryNotes: null,
          expectedFileName: 'bass_morph_voice.wav',
        },
        {
          narrationSegmentId: 'preset_change_voice',
          demoSegmentId: 'preset_change',
          demoSegmentTitle: 'A live preset change',
          text: 'A preset can change while the demo runs. After one note of Glide Path, Legato Line loads in the silence, ' +
            'GLIDE turns up, and two overlapping notes join into one line.',
          estimatedDurationMs: 6000,
          pronunciationHints: {},
          deliveryNotes: null,
          expectedFileName: 'preset_change_voice.wav',
        },
      ],
    });
  });

  it('hints and notes appear unchanged', async () => {
    // The fixture lists its narration in another order than its segments; the script follows the segments.
    expect(HINTS.narration.map((n) => n.id)).toEqual(['closing-voice', 'low_note_voice']);
    const script = await exportAndCompare(HINTS, 'hints.txt');
    expect(script.segments.map((s) => s.narrationSegmentId)).toEqual(['low_note_voice', 'closing-voice']);

    const text = outFile('out', TEXT_FILE).toString('utf8');
    for (const source of HINTS.narration) {
      const entry = script.segments.find((s) => s.narrationSegmentId === source.id);
      expect(entry?.text).toBe(source.text);
      expect(entry?.pronunciationHints).toEqual(source.pronunciationHints);
      expect(entry?.deliveryNotes).toBe(source.deliveryNotes);
      for (const [term, sayAs] of Object.entries(source.pronunciationHints ?? {})) {
        expect(text).toContain(`\n${term} -> ${sayAs}\n`);
      }
      expect(text).toContain(`\n${source.deliveryNotes ?? ''}\n`);
    }
  });

  it('holds no date and no absolute path', async () => {
    const project = await validProject(HINTS);
    expect((await exportScript(project, 'out')).code).toBe(0);
    for (const name of [TEXT_FILE, JSON_FILE]) {
      const content = outFile('out', name).toString('utf8');
      expect(content).not.toMatch(/\d{4}-\d{2}-\d{2}|[A-Za-z]:[\\/]|\r/);
      expect(content.endsWith('\n') && !content.endsWith('\n\n')).toBe(true);
    }
  });

  it('two exports are byte-identical', async () => {
    const project = await validProject(HINTS);
    expect((await exportScript(project, 'one')).code).toBe(0);
    expect((await exportScript(project, 'deep/two')).code).toBe(0);
    for (const name of [TEXT_FILE, JSON_FILE]) {
      expect(outFile('one', name).equals(outFile('deep/two', name))).toBe(true);
    }
  });

  it('replaces the files of an earlier export and leaves the other files of the folder alone', async () => {
    const project = await validProject(REFERENCE);
    const out = path.join(temp.path, 'out');
    fs.mkdirSync(out);
    for (const name of [TEXT_FILE, JSON_FILE, 'the_mass_voice.wav']) fs.writeFileSync(path.join(out, name), 'earlier');
    expect((await exportScript(project, 'out')).code).toBe(0);
    expect(outFile('out', TEXT_FILE).equals(fs.readFileSync(path.join(FIXTURES_DIR, 'reference.txt')))).toBe(true);
    expect(readScript('out').segments).toHaveLength(3);
    expect(outFile('out', 'the_mass_voice.wav').toString('utf8')).toBe('earlier');
  });

  /** The real file system, failing at the JSON file: half its bytes written, or its rename refused. */
  const FAILING: readonly (readonly [string, NarrationFs])[] = [
    ['write', {
      ...nodeNarrationFs,
      writeFile: async (file, data) => {
        if (!path.basename(file).startsWith(JSON_FILE)) return nodeNarrationFs.writeFile(file, data);
        await nodeNarrationFs.writeFile(file, data.slice(0, data.length / 2));
        throw Object.assign(new Error('ENOSPC: no space left on device'), { code: 'ENOSPC' });
      },
    }],
    ['rename', {
      ...nodeNarrationFs,
      rename: (from, to) => path.basename(to) === JSON_FILE
        ? Promise.reject(Object.assign(new Error('EIO: i/o error'), { code: 'EIO' }))
        : nodeNarrationFs.rename(from, to),
    }],
  ];

  it.each(FAILING)('a failed second write leaves no partial file: %s', async (_step, failingFs) => {
    const project = await validProject(REFERENCE);
    const deps: NarrationCommandDeps = { createNarration: () => createNarrationImporter({ fs: failingFs }) };
    const run = (out: string): Promise<Outcome> =>
      outcomeOf(project.env, (io) => narrationScriptCommand(['project', '--out', out], io, deps));

    const fresh = await run('fresh');
    expect(fresh.code).toBe(1);
    expect(fresh.stdout).toBe('');
    expect(fresh.stderr).toMatch(/^krate-demo narration-script: narration-script\.json could not be written: .+\n$/);
    expect(fs.readdirSync(path.join(temp.path, 'fresh'))).toEqual([TEXT_FILE]);

    // Over an earlier export, the earlier JSON file stays whole.
    fs.mkdirSync(path.join(temp.path, 'again'));
    fs.writeFileSync(path.join(temp.path, 'again', JSON_FILE), 'earlier');
    expect((await run('again')).code).toBe(1);
    expect(fs.readdirSync(path.join(temp.path, 'again')).sort()).toEqual([JSON_FILE, TEXT_FILE]);
    expect(outFile('again', JSON_FILE).toString('utf8')).toBe('earlier');
  });

  it('an --out that cannot be created fails with one line', async () => {
    const project = await validProject(REFERENCE);
    fs.writeFileSync(path.join(temp.path, 'taken'), 'a file');
    const before = listTree(temp.path);
    const result = await exportScript(project, 'taken');
    expect(result.code).toBe(1);
    expect(result.stderr).toMatch(/^krate-demo narration-script: the output folder could not be created: .+\n$/);
    expect(listTree(temp.path)).toEqual(before);
  });

  it("the plugin's list appears in both forms, and the text leaves the section out without one", async () => {
    const list = [
      { term: 'Edge', sayAs: 'edge' },
      { term: 'Profundum', sayAs: 'pro-FOON-doom' },
    ];
    const snapshot = readSnapshot(PROFUNDUM_SNAPSHOT);
    expect(snapshot.authoring.pronunciation).toBeUndefined();
    const project = await validProject(REFERENCE, {
      snapshot: { ...snapshot, authoring: { ...snapshot.authoring, pronunciation: list } },
    });
    expect((await exportScript(project, 'out')).code).toBe(0);

    const script = readScript('out');
    expect(script.pronunciation).toEqual(list);
    expect(schemaErrors(script)).toEqual([]);

    // The committed text, which has no list, with the section between its header and its first entry.
    const without = fs.readFileSync(path.join(FIXTURES_DIR, 'reference.txt'), 'utf8');
    expect(without).not.toContain('Pronunciation:');
    expect(outFile('out', TEXT_FILE).toString('utf8')).toBe(without.replace('\n\n[1] ',
      '\n\nPronunciation:\nEdge -> edge\nProfundum -> pro-FOON-doom\n\n[1] '));
  });
});

describe('SC-002 the refusals (FR-001, FR-002)', () => {
  /** `narration-script` refuses with exit 1 and one line, and nothing below the temp root changes. */
  async function refused(project: EngineProject, out = 'out'): Promise<string> {
    const before = listTree(temp.path);
    const result = await exportScript(project, out);
    expect(result.code).toBe(1);
    expect(result.stdout).toBe('');
    expect(result.stderr).toMatch(/^krate-demo narration-script: .+\n$/);
    expect(listTree(temp.path)).toEqual(before);
    return result.stderr;
  }

  const CASES: readonly (readonly [string, () => Promise<EngineProject>])[] = [
    ['missing', async () => {
      const project = await buildEngineProject(temp.path, { demo: REFERENCE });
      await project.pm.record({ kind: 'demo-file', path: 'demo.json' });
      return project;
    }],
    ['stale', async () => {
      const project = await validProject(REFERENCE);
      fs.writeFileSync(project.paths.demo, `${JSON.stringify({ ...REFERENCE, title: 'Another title' }, null, 2)}\n`);
      const pm = await openProject(project.dir, { env: project.env });
      await pm.record({ kind: 'demo-file', path: 'demo.json' });
      return project;
    }],
    ['with errors', async () => {
      const project = await buildEngineProject(temp.path, {
        demo: { ...REFERENCE, narration: [...REFERENCE.narration, ...REFERENCE.narration.slice(0, 1)] },
      });
      expect((await validate(project)).code).toBe(1);
      return project;
    }],
  ];

  it.each(CASES)('refuses without a current valid report: %s', async (_name, setup) => {
    const stderr = await refused(await setup());
    expect(stderr).toContain('validation-report');
    expect(stderr).toContain('krate-demo validate');
  });

  it('refuses --out inside the project', async () => {
    const project = await validProject(REFERENCE);
    for (const out of ['project', 'project/validation', 'project/new/deeper', 'PROJECT/New']) {
      expect(await refused(project, out), out).toContain('--out');
    }
  });

  it('missing --out exits 2', async () => {
    const project = await validProject(REFERENCE);
    const before = listTree(temp.path);
    const result = await outcomeOf(project.env, (io) => runCli(['narration-script', 'project'], io));
    expect(result).toEqual({
      code: 2,
      stdout: '',
      stderr: 'krate-demo narration-script: missing --out <dir>\n' +
        'Usage: krate-demo narration-script <projectDir> --out <dir>\n',
    });
    expect(listTree(temp.path)).toEqual(before);
  });
});
