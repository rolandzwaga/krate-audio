// Every state in which `export` refuses (specs/krate-demo-phase16/plan.md section 7.2; tasks.md T020; SC-006, FR-007), and
// that there is no approval and no publishing (SC-007, FR-008). Each row breaks one thing in a project that exports
// without it. No row cites another file: the existing cases of these states count no renders, or do not hold the whole
// message. The order of the refusals is in assembly-inputs.test.ts.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { exportCommand } from '../../src/cli/export.ts';
import { previewCommand } from '../../src/cli/preview.ts';
import type { ExecutionLog } from '../../src/engine/execution-log.ts';
import { createNarrationImporter } from '../../src/narration/importer.ts';
import type { VoiceAssetRecord } from '../../src/narration/voice-asset.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { openProject } from '../../src/project/index.ts';
import type { ArtifactKind } from '../../src/project/index.ts';
import { expectedPath } from '../../src/project/kinds.ts';
import type { ArtifactEntry, Manifest } from '../../src/project/manifest.ts';
import type { ValidationReport } from '../../src/validator/report.ts';
import { buildAssemblyProject } from '../helpers/assembly-project.ts';
import type { AssemblyTestProject } from '../helpers/assembly-project.ts';
import { fakeFfmpeg } from '../helpers/fake-ffmpeg.ts';
import { stripComments } from '../helpers/strip-comments.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p16-refusals-');

/** The rows break the last segment, so `two` in a message is not just the first one. */
const TWO_SEGMENTS = { segments: [
  { id: 'one', contentMs: 1000, voice: { durationMs: 600 } }, { id: 'two', contentMs: 1000, voice: { durationMs: 600 } },
] } as const;

// ---- What breaks a project ---------------------------------------------------------------------------------------------

type Break = (project: AssemblyTestProject) => void | Promise<void>;

const inProject = (project: AssemblyTestProject, relative: string): string =>
  path.join(project.dir, ...relative.split('/'));

/** `change` declares the type of the file it is given. */
function editJson(project: AssemblyTestProject, relative: string, change: (value: never) => object): void {
  const file = inProject(project, relative);
  fs.writeFileSync(file, `${JSON.stringify(change(JSON.parse(fs.readFileSync(file, 'utf8')) as never), null, 2)}\n`);
}

/** By hand: `forget` keeps the demo file and the plugin build, and `record` refuses a report for another file. */
function editEntries(project: AssemblyTestProject, change: (entries: readonly ArtifactEntry[]) => readonly ArtifactEntry[]): void {
  editJson(project, 'project.json', (manifest: Manifest) => ({ ...manifest, artifacts: change(manifest.artifacts) }));
}

async function recordAgain(project: AssemblyTestProject, kind: ArtifactKind, key?: string): Promise<void> {
  const { pm } = await project.open();
  await pm.record({ kind, ...(key === undefined ? {} : { key }), path: expectedPath(kind, key) });
}

const unrecorded = (kind: ArtifactKind, key?: string): Break => (project) => {
  editEntries(project, (entries) => entries.filter((e) => e.kind !== kind || e.key !== key));
};

const deleted = (relative: string): Break => (project) => {
  fs.rmSync(inProject(project, relative));
};

/** One more space, which leaves a JSON file readable. */
const modified = (relative: string): Break => (project) => {
  fs.appendFileSync(inProject(project, relative), ' ');
};

const LOG = expectedPath('execution-log', 'two');
const VOICE_RECORD = 'voice/two_voice.json';
const REPLAY_KINDS = ['execution-log', 'screen-recording', 'plugin-audio'] as const;

/** Another length of the segment makes all three stale; the other two are then recorded for it. */
const staleReplay = (kind: (typeof REPLAY_KINDS)[number]): Break => async (project) => {
  await project.editDemo((demo) => ({ ...demo, targetDurationMs: 2001,
    segments: demo.segments.map((s) => (s.id === 'two' ? { ...s, actions: [{ type: 'wait', durationMs: 1001 }] } : s)) }));
  for (const other of REPLAY_KINDS) if (other !== kind) await recordAgain(project, other, 'two');
};

const unreadableLog: Break = async (project) => {
  fs.writeFileSync(inProject(project, LOG), 'not JSON');
  await recordAgain(project, 'execution-log', 'two');
};

const logWithoutCapture: Break = async (project) => {
  editJson(project, LOG, (log: ExecutionLog) => ({ ...log, capture: null }));
  await recordAgain(project, 'execution-log', 'two');
};

const anotherBuild: Break = async (project) => {
  editJson(project, 'metadata/plugin-build.json', (build: object) => ({ ...build, bundleSha256: '0'.repeat(64) }));
  await recordAgain(project, 'plugin-build');
};

const reportWithErrors: Break = async (project) => {
  // `validate` records the report of an invalid file too.
  await expect(project.editDemo((demo) => ({ ...demo, targetDurationMs: -1 }))).rejects.toThrow('validate exited 1');
};

/** The manifest agrees with the changed report, so only its content is wrong. */
const reportForAnotherFile: Break = (project) => {
  const relative = expectedPath('validation-report', undefined);
  editJson(project, relative, (report: ValidationReport) =>
    ({ ...report, demoFile: { ...report.demoFile, sha256: '0'.repeat(64) } }));
  const data = fs.readFileSync(inProject(project, relative));
  editEntries(project, (entries) => entries.map((e) =>
    (e.kind === 'validation-report' ? { ...e, sha256: sha256Hex(data), bytes: data.length } : e)));
};

const removedSegment: Break = (project) => project.editDemo((demo) => ({ ...demo, targetDurationMs: 1000,
  segments: demo.segments.slice(0, 1), narration: demo.narration.slice(0, 1) }));

// ---- The table ---------------------------------------------------------------------------------------------------------

interface Row {
  /** Of FR-007. Points 1 to 3 are refused before the lock is taken. */
  readonly point: 1 | 2 | 3 | 4 | 5 | 6;
  readonly name: string;
  readonly break: Break;
  readonly artifact: string;
  readonly problem: string;
  /** `<project>` stands for the project folder. */
  readonly repair: string;
  /** Points 4 to 6. */
  readonly segment?: string;
}

const VALIDATE = 'run krate-demo validate first';
const METADATA = 'run krate-demo metadata, then krate-demo validate';
const runSegment = (id: string): string => `run krate-demo run "<project>" --host <exe> --segment ${id}`;
const IMPORT = 'run krate-demo import-voice "<project>" --from <dir>';

/** The states of an artifact of point 1. */
function inputRows(name: string, kind: ArtifactKind, repair: string,
  stale?: { readonly break: Break; readonly reason: string }): readonly Row[] {
  const relative = expectedPath(kind, undefined);
  const row = (state: string, how: Break, problem = `${kind} is ${state}`): Row =>
    ({ point: 1, name: `${name} ${state}`, break: how, artifact: kind, problem, repair });
  return [
    row('not recorded', unrecorded(kind)), row('missing', deleted(relative)), row('modified', modified(relative)),
    ...(stale === undefined ? [] : [row('stale', stale.break, `${kind} is stale (${stale.reason})`)]),
  ];
}

/** The states of an artifact of point 4. */
function replayRows(name: string, kind: (typeof REPLAY_KINDS)[number]): readonly Row[] {
  const relative = expectedPath(kind, 'two');
  const row = (state: string, how: Break, problem: string): Row => ({ point: 4, name: `${name} ${state}`, break: how,
    artifact: kind, problem: `segment two: ${kind} is ${problem}; run`, repair: runSegment('two'), segment: 'two' });
  return [
    row('not recorded', unrecorded(kind, 'two'), 'not-recorded'), row('missing', deleted(relative), 'missing'),
    row('modified', modified(relative), 'modified'),
    row('stale', staleReplay(kind), 'stale (part segment-replay:two changed)'),
  ];
}

function logRow(name: string, how: Break, artifact: string, problem: string): Row {
  return { point: 4, name, break: how, artifact, problem, repair: runSegment('two'), segment: 'two' };
}

function voiceRow(name: string, how: Break, problem: string, repair = IMPORT): Row {
  return { point: 5, name, break: how, artifact: 'voice file two_voice', problem, repair, segment: 'two' };
}

const VOICE = expectedPath('voice-audio', 'two_voice');

const ROWS: readonly Row[] = [
  ...inputRows('demo file', 'demo-file', VALIDATE),
  // The build is the snapshot's only input. Point 2 has the build's own states.
  ...inputRows('snapshot', 'plugin-metadata', METADATA,
    { break: unrecorded('plugin-build'), reason: 'plugin-build changed' }),
  ...inputRows('report', 'validation-report', VALIDATE, {
    break: (project) => project.editSnapshot((s) => ({ ...s, plugin: { ...s.plugin, vendor: 'Another' } }), { record: true }),
    reason: 'plugin-metadata changed',
  }),

  { point: 2, name: 'build record missing', break: deleted('metadata/plugin-build.json'), artifact: 'plugin-build',
    problem: 'plugin-metadata is stale (plugin-build missing)', repair: METADATA },
  { point: 2, name: 'build record modified', break: modified('metadata/plugin-build.json'), artifact: 'plugin-build',
    problem: 'plugin-metadata is stale (plugin-build modified)', repair: METADATA },
  { point: 2, name: 'build record of another build', break: anotherBuild, artifact: 'plugin-build',
    problem: 'plugin-metadata is stale (plugin-build changed)', repair: METADATA },

  { point: 3, name: 'report with errors', break: reportWithErrors, artifact: 'validation-report',
    problem: 'has errors: demo.json is not valid', repair: VALIDATE },
  { point: 3, name: 'report for another file hash', break: reportForAnotherFile, artifact: 'demo-file',
    problem: `changed after it was validated: validated sha256 ${'0'.repeat(64)}`, repair: VALIDATE },

  ...replayRows('log', 'execution-log'),
  ...replayRows('recording', 'screen-recording'),
  ...replayRows('audio', 'plugin-audio'),
  logRow('log unreadable', unreadableLog, 'execution-log.json', 'is not JSON'),
  logRow('log of another version', (project) => project.writeLogVersion('two', 'log', 2),
    'execution-log.json', 'schemaVersion 2, this build reads 1'),
  logRow('capture record of another version', (project) => project.writeLogVersion('two', 'capture', 2),
    'the capture record in execution-log.json', 'schemaVersion 2, this build reads 1'),
  logRow('no capture record', logWithoutCapture, 'the execution log', 'has no capture record'),
  logRow('no content range', (project) => project.dropFromLog('two', 'content'), 'the capture record', 'has no content range'),
  logRow('no latency', (project) => project.dropFromLog('two', 'latency'), 'the capture record', 'has no latency'),

  voiceRow('voice not recorded', unrecorded('voice-audio', 'two_voice'), 'is missing'),
  voiceRow('voice missing', deleted(VOICE), 'is missing'),
  voiceRow('voice modified', modified(VOICE), 'is unusable: the WAV was changed'),
  voiceRow('voice stale', (project) => project.editText('two', 'Another text.'), 'is stale: the text changed since the import',
    `${IMPORT}, with --confirm-text two_voice`),
  voiceRow('voice record missing', deleted(VOICE_RECORD), `is unusable: ${VOICE_RECORD} is missing`),
  voiceRow('voice record invalid', (project) => {
    editJson(project, VOICE_RECORD, (record: VoiceAssetRecord) => ({ ...record, textSha256: 'none' }));
  }, `is unusable: ${VOICE_RECORD} fails its schema at /textSha256`),
  voiceRow('voice record of another WAV', (project) => {
    editJson(project, VOICE_RECORD, (record: VoiceAssetRecord) =>
      ({ ...record, wav: { ...record.wav, sha256: '0'.repeat(64) } }));
  }, `is unusable: ${VOICE_RECORD} names another WAV`),
  // One hold point, the end: the picture can freeze there for 3000 ms, another recording can wait there for 10000 ms.
  { point: 5, name: 'needs_rerecording', break: (project) => project.replaceVoice('two', 6000), artifact: 'its narration',
    problem: 'it has to be recorded again, its narration needs 5000 ms more', repair: runSegment('two'), segment: 'two' },
  // The one row without a command: none repairs it until the file has changed.
  { point: 5, name: 'does_not_fit', break: (project) => project.replaceVoice('two', 12_000), artifact: 'its narration',
    problem: 'does not fit, it needs 11000 ms more', repair: 'shorten the text or lengthen the demonstration', segment: 'two' },

  { point: 6, name: 'removed segment still recorded', break: removedSegment, artifact: 'segment two',
    problem: 'removed from demo.json but still recorded', repair: runSegment('one'), segment: 'two' },
];

/** Plan section 7.2, by hand, so that a row that is lost is noticed. */
const PLAN_NAMES: readonly string[] = [
  'demo file not recorded', 'demo file missing', 'demo file modified',
  'snapshot not recorded', 'snapshot missing', 'snapshot modified', 'snapshot stale',
  'report not recorded', 'report missing', 'report modified', 'report stale',
  'build record missing', 'build record modified', 'build record of another build',
  'report with errors', 'report for another file hash',
  'log not recorded', 'log missing', 'log modified', 'log stale',
  'recording not recorded', 'recording missing', 'recording modified', 'recording stale',
  'audio not recorded', 'audio missing', 'audio modified', 'audio stale',
  'log unreadable', 'log of another version', 'capture record of another version', 'no capture record', 'no content range',
  'no latency',
  'voice not recorded', 'voice missing', 'voice modified', 'voice stale',
  'voice record missing', 'voice record invalid', 'voice record of another WAV', 'needs_rerecording', 'does_not_fit',
  'removed segment still recorded',
];

describe('every refusal of export (SC-006)', () => {
  it('the table has the 44 states of the plan', () => {
    expect(PLAN_NAMES).toHaveLength(44);
    expect(ROWS.map((row) => row.name)).toEqual(PLAN_NAMES);
  });

  it('the project that every row breaks exports', async () => {
    const project = await buildAssemblyProject(temp.path, TWO_SEGMENTS);
    const fake = fakeFfmpeg();
    const io = project.io();
    expect(await exportCommand([project.dir], io, project.deps(fake)), io.err()).toBe(0);
    expect(fake.callsOf('render')).toHaveLength(1);
  });

  it.each(ROWS)('export refuses: $name', async ({ point, break: breakIt, artifact, problem, repair, segment }) => {
    const project = await buildAssemblyProject(temp.path, TWO_SEGMENTS);
    await breakIt(project);
    // Taking and removing the lock changes the date of its folder.
    const listing = (): unknown => project.snapshotOfFiles(point <= 3 ? 'full' : 'contents');
    const before = listing();

    const fake = fakeFfmpeg();
    const io = project.io();
    const code = await exportCommand([project.dir], io, project.deps(fake));

    const err = io.err();
    expect({ code, out: io.out() }, err).toEqual({ code: 1, out: '' });
    expect(err.trimEnd().split('\n'), err).toHaveLength(1);
    expect(err).toContain(artifact);
    expect(err).toContain(problem);
    expect(err).toContain(repair.replace('<project>', project.dir));
    expect(segment !== undefined).toBe(point >= 4);
    if (segment !== undefined) expect(err).toContain(`segment ${segment}`);
    expect(fake.callsOf('render')).toEqual([]);
    expect(listing()).toEqual(before);
  });

  it('preview says the same for a segment without a recording', async () => {
    const project = await buildAssemblyProject(temp.path, TWO_SEGMENTS);
    const manifest = inProject(project, 'project.json');
    const recorded = fs.readFileSync(manifest);
    await unrecorded('execution-log', 'two')(project);
    const ready = await createNarrationImporter().readiness(await project.open());
    fs.writeFileSync(manifest, recorded);
    expect(ready.exportRefusals).toHaveLength(1);

    // The check of the recordings finds this state first, so only the importer says it here.
    const io = project.io();
    const code = await previewCommand([project.dir], io, project.deps(fakeFfmpeg(), {
      createNarration: () => ({ ...createNarrationImporter(), readiness: () => Promise.resolve(ready) }),
    }));
    expect({ code, out: io.out(), err: io.err() }).toEqual({ code: 1, out: '', err: `${String(ready.exportRefusals[0])}\n` });
  });
});

describe('no approval, no publishing (SC-007)', () => {
  const forbidden = (names: readonly string[]): readonly string[] => names.filter((name) => /approv|publish/i.test(name));

  /** The names under every `properties`, at any depth. */
  function propertyNames(value: unknown): readonly string[] {
    if (typeof value !== 'object' || value === null) return [];
    return Object.entries(value).flatMap(([key, member]: [string, unknown]) => [
      ...(key === 'properties' && typeof member === 'object' && member !== null ? Object.keys(member) : []),
      ...propertyNames(member),
    ]);
  }

  /** Every word of the code, so every subcommand and every option with it. */
  const wordsOf = (source: string): readonly string[] => stripComments(source).match(/[A-Za-z][\w-]*/g) ?? [];

  it('the project schema has no such property', () => {
    const schema = JSON.parse(
      fs.readFileSync(new URL('../../contracts/project/project.schema.json', import.meta.url), 'utf8')) as object;
    const names = propertyNames(schema);
    expect(names).toEqual(expect.arrayContaining(['artifacts', 'module', 'gatedBy'])); // also those under $defs
    expect(forbidden(names)).toEqual([]);

    const planted = { ...schema, $defs: { entry: { properties: { isApproved: {}, inputs: { properties: { PublishedAt: {} } } } } } };
    expect(forbidden(propertyNames(planted))).toEqual(['isApproved', 'PublishedAt']);
  });

  it('the command line has no such subcommand or option', () => {
    const [usage = '', presentation = ''] = ['usage.ts', 'presentation-args.ts'].map((name) =>
      fs.readFileSync(new URL(`../../src/cli/${name}`, import.meta.url), 'utf8'));
    expect(wordsOf(usage)).toEqual(expect.arrayContaining(['export', 'import-voice', 'presentation', 'dry-run', 'confirm-text']));
    expect(wordsOf(presentation)).toEqual(expect.arrayContaining(['element', 'operation-id']));
    expect(forbidden([...wordsOf(usage), ...wordsOf(presentation)])).toEqual([]);

    expect(forbidden(wordsOf(`${usage}\nconst planted = { 'auto-approve': 'Publish' };`))).toEqual(['auto-approve', 'Publish']);
  });

  it('a manifest with an approval member is refused', async () => {
    const project = await buildAssemblyProject(temp.path, TWO_SEGMENTS);
    await openProject(project.dir, { env: project.env });
    editJson(project, 'project.json', (manifest: Manifest) => ({ ...manifest, approval: { by: 'someone' } }));
    await expect(openProject(project.dir, { env: project.env })).rejects.toMatchObject({
      code: 'E_MANIFEST_SCHEMA', message: expect.stringContaining('additionalProperties') as unknown });
  });
});
