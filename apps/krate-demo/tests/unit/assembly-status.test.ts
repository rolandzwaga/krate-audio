// `krate-demo status` and the settings of the recorded assembly (specs/krate-demo-phase15/tasks.md T033; plan section
// 3.11, PD13; spec FR-062, FR-071, and what SC-004, SC-028 and SC-031 say of `status`). The recorded files are the
// stand-ins of `recordAssembled()`: nothing is rendered here.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { runCli } from '../../src/cli/run.ts';
import type { ArtifactKind, StatusLine } from '../../src/project/index.ts';
import { expectedPath } from '../../src/project/kinds.ts';
import { buildAssemblyProject } from '../helpers/assembly-project.ts';
import type { AssemblyTestProject } from '../helpers/assembly-project.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p15-status-');

const NOT_CHECKED = 'assembly settings not checked: ';
const NOT_JSON = '{ "schemaVersion": 1,\n  nonsense\n';

async function assembled(): Promise<AssemblyTestProject> {
  const project = await buildAssemblyProject(temp.path, { segments: [{ id: 'one' }] });
  await project.recordAssembled();
  return project;
}

const fileOf = (project: AssemblyTestProject, kind: ArtifactKind): string =>
  path.join(project.dir, expectedPath(kind, undefined));

/** The lines of `krate-demo status`, which exits 0, prints no error and leaves every file as it was. */
async function statusLines(project: AssemblyTestProject): Promise<readonly string[]> {
  const before = project.snapshotOfFiles('full');
  const io = project.io();
  expect(await runCli(['status', project.dir], io)).toBe(0);
  expect(io.err()).toBe('');
  expect(project.snapshotOfFiles('full'), 'status writes nothing').toEqual(before);
  expect(io.out().endsWith('\n')).toBe(true);
  return io.out().slice(0, -1).split('\n');
}

const manifestLines = async (project: AssemblyTestProject): Promise<readonly StatusLine[]> =>
  (await (await project.open()).pm.status()).lines;

/** The status text of these lines, without `project <dir>`; `added` stands before the summary. */
function textOf(lines: readonly StatusLine[], added: readonly string[] = []): readonly string[] {
  const count = (state: StatusLine['state']): string => String(lines.filter((l) => l.state === state).length);
  return [
    ...lines.map((l) => {
      const id = l.key === undefined ? l.kind : `${l.kind}:${l.key}`;
      if (l.state === 'not-recorded') return `not-recorded ${id}`;
      return `${l.state} ${id} ${l.path ?? ''}${l.reason === undefined ? '' : ` (${l.reason})`}`;
    }),
    ...added,
    `summary: current ${count('current')}, modified ${count('modified')}, missing ${count('missing')}, ` +
      `stale ${count('stale')}, not-recorded ${count('not-recorded')}`,
  ];
}

/** The manifest's own text, but for the artifacts of `stale`: each is stale with the whole reason given there. */
async function expectStale(project: AssemblyTestProject, stale: Partial<Record<ArtifactKind, string>>): Promise<void> {
  const expected = (await manifestLines(project)).map((line): StatusLine => {
    const reason = stale[line.kind];
    return reason === undefined ? line : { ...line, state: 'stale', reason };
  });
  expect((await statusLines(project)).slice(1)).toEqual(textOf(expected));
}

describe('changed settings', () => {
  it('no configuration file: exactly the text of the manifest', async () => {
    await expectStale(await assembled(), {});
  });

  it.each<[string, unknown]>([
    ['closingLines', ['Another line']],
    ['drawSubtitles', false],
  ])('%s: the assembly and the video are stale, the subtitles current', async (setting, value) => {
    const project = await assembled();
    const counts = async (): Promise<readonly number[]> => {
      const summary = (await statusLines(project)).at(-1) ?? '';
      return ['current', 'stale'].map((state) => Number(new RegExp(`${state} (\\d+)`).exec(summary)?.[1]));
    };
    const [current = NaN, stale] = await counts();
    expect(stale).toBe(0);

    project.writeSettings({ schemaVersion: 1, [setting]: value });
    const reason = `setting changed: ${setting}`;
    await expectStale(project, { 'assembly-config': reason, 'final-video': reason });
    expect(await statusLines(project)).toContain('current subtitles media/subtitles.srt');
    expect(await counts()).toEqual([current - 2, 2]);
  });

  it('the vendor in the snapshot changes the closing lines', async () => {
    const project = await assembled();
    await project.editSnapshot((s) => ({ ...s, plugin: { ...s.plugin, vendor: 'Another Vendor' } }), { record: true });
    const reason = 'setting changed: closingLines';
    await expectStale(project, { 'assembly-config': reason, 'final-video': reason });
  });

  it('openingTitleMs: the subtitles too, which name only this setting', async () => {
    const project = await assembled();
    project.writeSettings({ schemaVersion: 1, openingTitleMs: 2000 });
    const opening = 'setting changed: openingTitleMs';
    await expectStale(project, { subtitles: opening, 'assembly-config': opening, 'final-video': opening });

    project.writeSettings({ schemaVersion: 1, openingTitleMs: 2000, closingLines: ['Another line'] });
    const both = 'setting changed: openingTitleMs, closingLines';
    await expectStale(project, { subtitles: opening, 'assembly-config': both, 'final-video': both });
  });

  it('a configuration that repeats the defaults changes nothing', async () => {
    const project = await assembled();
    const { name, vendor } = project.snapshot.plugin;
    project.writeSettings({ schemaVersion: 1, openingTitleMs: 3000, closingLines: [name, vendor], drawSubtitles: true,
      output: { codec: 'h264' } });
    await expectStale(project, {});
  });

  it('an earlier reason stays, before the new one', async () => {
    const project = await assembled();
    await project.editDemo((demo) => ({ ...demo, title: 'Another title' }));
    project.writeSettings({ schemaVersion: 1, drawSubtitles: false });
    await expectStale(project, {
      'assembly-config': 'part titles changed; setting changed: drawSubtitles',
      'final-video': 'assembly-config stale; setting changed: drawSubtitles',
    });
  });

  it('a modified file becomes stale, a missing one stays missing', async () => {
    const project = await assembled();
    fs.appendFileSync(fileOf(project, 'subtitles'), 'edited\n');
    fs.rmSync(fileOf(project, 'final-video'));
    project.writeSettings({ schemaVersion: 1, openingTitleMs: 0 });
    await expectStale(project, {
      subtitles: 'setting changed: openingTitleMs',
      'assembly-config': 'subtitles modified; setting changed: openingTitleMs',
    });
    expect(await statusLines(project)).toContain('missing final-video render/final-demo.mp4');
  });

  it.each<ArtifactKind>(['subtitles', 'assembly-config', 'final-video'])('%s: also a modified one becomes stale (PD20)', async (kind) => {
    const project = await assembled();
    fs.appendFileSync(fileOf(project, kind), '\n');
    const stateOf = (lines: readonly string[]): string | undefined => lines.find((l) => l.split(' ')[1] === kind);
    expect(stateOf(await statusLines(project))).toBe(`modified ${kind} ${expectedPath(kind, undefined)}`);
    project.writeSettings({ schemaVersion: 1, openingTitleMs: 0 });
    expect(stateOf(await statusLines(project)))
      .toBe(`stale ${kind} ${expectedPath(kind, undefined)} (setting changed: openingTitleMs)`);
  });

  it('a missing assembly has no settings to compare', async () => {
    const project = await assembled();
    fs.rmSync(fileOf(project, 'assembly-config'));
    project.writeSettings({ schemaVersion: 1, openingTitleMs: 0 });
    await expectStale(project, {});
    expect(await statusLines(project)).toContain('missing assembly-config render/assembly.json');
  });

  it('what is not recorded stays so', async () => {
    const project = await assembled();
    const { demo } = await project.open();
    fs.writeFileSync(project.paths.demo, JSON.stringify({
      ...demo, segments: [...demo.segments, ...demo.segments.map((s) => ({ ...s, id: 'two', startTimeMs: 60_000 }))],
    }));
    project.writeSettings({ schemaVersion: 1, drawSubtitles: false });
    const lines = await statusLines(project);
    expect(lines.filter((l) => l.startsWith('not-recorded ')))
      .toEqual(['execution-log', 'screen-recording', 'plugin-audio'].map((kind) => `not-recorded ${kind}:two`));
    expect(lines.filter((l) => l.endsWith('; setting changed: drawSubtitles)'))).toHaveLength(2);
    expect(lines.at(-1)).toMatch(/, not-recorded 3$/);
  });
});

describe('a recorded assembly this build cannot read (SC-031)', () => {
  it('version 2: both versions are named, whether the file was only replaced or also recorded', async () => {
    const project = await assembled();
    const file = fileOf(project, 'assembly-config');
    const assembly = JSON.parse(fs.readFileSync(file, 'utf8')) as object;
    fs.writeFileSync(file, JSON.stringify({ ...assembly, schemaVersion: 2 }));
    const reason = 'the recorded assembly has schemaVersion 2, this build reads 1';
    await expectStale(project, { 'assembly-config': reason, 'final-video': `assembly-config modified; ${reason}` });

    const { pm } = await project.open();
    await pm.record({ kind: 'assembly-config', path: expectedPath('assembly-config', undefined) });
    await expectStale(project, { 'assembly-config': reason, 'final-video': `assembly-config changed; ${reason}` });
  });

  it('text that is not JSON: the reason, on one line', async () => {
    const project = await assembled();
    fs.writeFileSync(fileOf(project, 'assembly-config'), NOT_JSON);
    const lines = await statusLines(project);
    expect(lines).toHaveLength(textOf(await manifestLines(project)).length + 1);
    const line = (kind: string): string | undefined => lines.find((l) => l.split(' ')[1] === kind);
    expect(line('assembly-config'))
      .toMatch(/^stale assembly-config \S+ \(the recorded assembly cannot be read: not JSON: .+\)$/);
    expect(line('final-video'))
      .toMatch(/^stale final-video \S+ \(assembly-config modified; the recorded assembly cannot be read: not JSON: .+\)$/);
    expect(line('subtitles')).toBe('current subtitles media/subtitles.srt');
    expect(lines.at(-1)).toMatch(/, modified 0, missing 0, stale 2, not-recorded 0$/);
  });
});

describe('settings that cannot be checked', () => {
  /** Everything else is the manifest's text. Returns the one added line without its fixed start. */
  async function notChecked(project: AssemblyTestProject): Promise<string> {
    const lines = await statusLines(project);
    const line = lines.at(-2) ?? '';
    expect(line.startsWith(NOT_CHECKED), line).toBe(true);
    expect(lines.slice(1)).toEqual(textOf(await manifestLines(project), [line]));
    return line.slice(NOT_CHECKED.length);
  }

  it('an invalid configuration', async () => {
    const project = await assembled();
    project.writeSettings({ schemaVersion: 1, closingLines: ['Another line'], openingTitleMs: -1 });
    expect(await notChecked(project)).toBe('render-configuration.json at /openingTitleMs: must be >= 0');
    project.writeSettings({ schemaVersion: 2 });
    expect(await notChecked(project))
      .toBe('render-configuration.json at /schemaVersion: schemaVersion 2, this build reads 1');
    project.writeSettings(NOT_JSON);
    expect(await notChecked(project)).toMatch(/^render-configuration\.json: not UTF-8 JSON: ./);
  });

  it('an unreadable snapshot', async () => {
    const project = await assembled();
    project.writeSettings({ schemaVersion: 1, closingLines: ['Another line'] });
    fs.writeFileSync(project.paths.snapshot, NOT_JSON);
    expect(await notChecked(project)).toMatch(/^snapshot .+ is not JSON: ./);
    fs.writeFileSync(project.paths.snapshot, '{ "schemaVersion": 1 }\n'); // the reader's message has several lines
    expect(await notChecked(project)).toMatch(/^snapshot .+ fails its schema: ./);
    fs.rmSync(project.paths.snapshot);
    expect(await notChecked(project)).toMatch(/^ENOENT: ./);
  });

  it('without a recorded assembly there is nothing to check, so no line', async () => {
    const project = await buildAssemblyProject(temp.path, { segments: [{ id: 'one' }], settings: NOT_JSON });
    await expectStale(project, {});
  });
});
