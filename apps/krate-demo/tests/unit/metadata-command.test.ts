// FR-033 (through the command), FR-039, FR-051, FR-055, FR-057, SC-008 (vitest), SC-009 (command), SC-015, SC-016,
// SC-023: `metadataCommand` in-process against the in-memory fake host (specs/krate-demo-phase6/plan.md section 3.20,
// PD9, section 7.2 row `metadata-command.test.ts`; tasks.md T040). Every project, bundle, sidecar and preset tree lives
// in the test's temp directory; the command's own work directory (under os.tmpdir()) is removed after each case.

import { execFileSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import { metadataCommand } from '../../src/cli/metadata.ts';
import type { MetadataDeps } from '../../src/cli/metadata.ts';
import type { CliIo, ExitCode } from '../../src/cli/run.ts';
import { systemClock } from '../../src/host/clock.ts';
import type { ParameterDumpEntry } from '../../src/host/index.ts';
import type { HostLauncher } from '../../src/host/launcher.ts';
import type { Sidecar } from '../../src/metadata/types.ts';
import { nodeFsOps } from '../../src/project/fs-ops.ts';
import { createProject, openProject } from '../../src/project/index.ts';
import type { ArtifactEntry } from '../../src/project/index.ts';
import { withEnv } from '../helpers/cli.ts';
import { FakeHostCore } from '../helpers/fake-host-core.ts';
import { fakeLauncher } from '../helpers/fake-host-process.ts';
import { listTree } from '../helpers/listing.ts';
import { dumpEntry, presetBytes, writeJsonFile } from '../helpers/metadata-fixtures.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

const REPO_ROOT = fileURLToPath(new URL('../../../../', import.meta.url));

const CLASS_ID = 'E6E4FE57C136AA06A827A45704697E0B';
/** STATUS_STACK_BUFFER_OVERRUN as an exit code, as host-adapter.test.ts uses it for a crash. */
const CRASH_EXIT = 3235774465;

const GAIN = 0;
const BYPASS = 1;
const PITCH_BEND = 3;

/** `ParameterInfo::kCanAutomate` and `kIsBypass` (extern/vst3sdk/pluginterfaces/vst/ivsteditcontroller.h:75, :102). */
const K_CAN_AUTOMATE = 1 << 0;
const K_IS_BYPASS = 1 << 16;

const CLASS_INFO = {
  name: 'Fake Fixture', vendor: 'Krate Audio Test', version: '1.2.3', sdkVersion: 'VST 3.8.0',
  category: 'Audio Module Class', classId: CLASS_ID, controllerClassId: 'ABCDEF0123456789ABCDEF0123456789',
};

const SNAPSHOT_FILE = ['metadata', 'plugin-metadata.json'];
const BUILD_FILE = ['metadata', 'plugin-build.json'];
const PREVIOUS_FILE = ['metadata', 'plugin-metadata.previous.json'];
/** Phase 22 FR-028: printed after the change list exactly when the file was written. */
const PREVIOUS_LINE = 'previous snapshot: metadata/plugin-metadata.previous.json';

interface DumpChange {
  readonly gainTitle?: string;
  readonly bypassDefault?: number;
  readonly bypassNames?: readonly string[];
  readonly extra?: boolean;
}

/** Gain continuous (a table: the sampling session runs), Bypass a named 1-step parameter, Pitch Bend hidden. */
function dump(change: DumpChange = {}): ParameterDumpEntry[] {
  return [
    dumpEntry({ id: GAIN, title: change.gainTitle ?? 'Gain', units: 'dB' }),
    dumpEntry({
      id: BYPASS, title: 'Bypass', stepCount: 1, defaultNormalizedValue: change.bypassDefault ?? 0, value: 0,
      valueString: 'Off', valueStrings: change.bypassNames ?? ['Off', 'On'], isBypass: true,
      flags: K_CAN_AUTOMATE | K_IS_BYPASS,
    }),
    dumpEntry({ id: PITCH_BEND, title: 'Pitch Bend', isHidden: true }),
    ...(change.extra === true ? [dumpEntry({ id: 7, title: 'Drive' })] : []),
  ];
}

function sidecar(): Sidecar {
  return {
    schemaVersion: 1,
    plugin: { id: 'fixture', classId: CLASS_ID },
    presetRoot: '../presets',
    parameters: [
      { id: 'output.gain', vstId: GAIN, title: 'Gain', description: 'The output level.', page: 'main.controls_tab' },
      {
        id: 'output.bypass', vstId: BYPASS, title: 'Bypass', description: 'Passes the input through.',
        page: 'main.controls_tab',
      },
    ],
    pages: [
      { id: 'main.controls_tab', name: 'Controls', parameterIds: ['output.gain', 'output.bypass'] },
      { id: 'main.about_tab', name: 'About', parameterIds: [] },
    ],
    features: [
      {
        id: 'feature.output', name: 'Output', description: 'Sets the output level.',
        relatedParameterIds: ['output.gain', 'output.bypass'],
      },
    ],
    presets: [{ id: 'preset.init', file: 'Init.vstpreset', description: 'The default sound.' }],
    scenarioHints: [],
  };
}

/** How one spawned fake host behaves. */
interface SessionScript {
  readonly dump?: DumpChange;
  readonly version?: string;
  /** `plugin.load` is refused `class_not_found` (src/host/errors.ts:5). */
  readonly classNotFound?: boolean;
  /** `plugin.listParameters` is never answered. */
  readonly hang?: boolean;
  /** The host exits with a crash code instead of answering `param.get`. */
  readonly crashOnParamGet?: boolean;
  /** A host built before Phase 25: its `plugin.listParameters` reply has no `midi` member. */
  readonly olderHost?: boolean;
}

/** Every spawn of one command run plays `script`. */
function fakeHosts(script: SessionScript = {}): { readonly launcher: HostLauncher; readonly count: () => number } {
  const fake = fakeLauncher(() => {
    const entries = dump(script.dump);
    const core = new FakeHostCore({ dump: entries, olderHost: script.olderHost === true });
    core.on('plugin.load', (_params, id) => {
      if (script.classNotFound === true) {
        core.replyError(id, -32004, 'class_not_found', { path: '/params/classId' });
        return;
      }
      core.reply(id, {
        classInfo: { ...CLASS_INFO, version: script.version ?? CLASS_INFO.version },
        parameterCount: entries.length,
        tailSamples: '0',
        latencySamples: 0,
        buses: { audioInputs: [], audioOutputs: [{ name: 'Output', channels: 2 }], eventInputs: 1 },
        setupCalls: [{ call: 'initialize', result: 0, resultName: 'kResultOk', thread: 'ui' }],
      });
    });
    if (script.hang === true) core.on('plugin.listParameters', () => 'none');
    if (script.crashOnParamGet === true) {
      core.on('param.get', () => {
        setImmediate(() => {
          fake.last().exitWith(CRASH_EXIT, null);
        });
        return 'none';
      });
    }
    return core;
  });
  return { launcher: fake.launcher, count: () => fake.spawns.length };
}

interface Setup {
  readonly cwd: string;
  readonly env: NodeJS.ProcessEnv;
  readonly projectDir: string;
  readonly hostExe: string;
  readonly sidecarPath: string;
  readonly presetRoot: string;
}

function sha256(bytes: Uint8Array): string {
  return createHash('sha256').update(bytes).digest('hex');
}

/** Lets nextTick, microtasks and stream events run (setImmediate is not faked); the fake clock does not move. */
async function flush(rounds = 20): Promise<void> {
  for (let i = 0; i < rounds; i += 1) {
    await new Promise<void>((resolve) => {
      setImmediate(resolve);
    });
  }
}

describe('metadataCommand (FR-051, FR-055, SC-008, SC-009, SC-015, SC-016)', () => {
  const temp = useTempDir('krate-demo-p6-metadata-command-');
  /** Every work directory a case's output named; removed after the case. */
  let workDirs: string[] = [];

  beforeEach(() => {
    vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'setInterval', 'clearInterval', 'performance'] });
    workDirs = [];
  });

  afterEach(() => {
    vi.restoreAllMocks();
    vi.useRealTimers();
    for (const dir of workDirs) fs.rmSync(dir, { recursive: true, force: true });
  });

  /** A project on a stub bundle, a host stand-in, the sidecar at `<root>/plugin/demo/metadata.json` and its preset. */
  async function setup(): Promise<Setup> {
    const root = temp.path;
    const env = withEnv(process.env, stubVst3Roots(root).overrides);
    const cwd = path.join(root, 'cwd');
    fs.mkdirSync(cwd);
    const hostExe = path.join(root, 'bin', 'krate_demo_host.exe');
    fs.mkdirSync(path.dirname(hostExe), { recursive: true });
    fs.writeFileSync(hostExe, 'stand-in bytes: the launcher is a fake\n');
    const bundle = path.join(root, 'build', 'Fake.vst3');
    const moduleFile = path.join(bundle, 'Contents', 'x86_64-win', 'Fake.vst3');
    fs.mkdirSync(path.dirname(moduleFile), { recursive: true });
    fs.writeFileSync(moduleFile, 'stand-in module bytes\n');
    const sidecarPath = path.join(root, 'plugin', 'demo', 'metadata.json');
    writeJsonFile(sidecarPath, sidecar());
    const presetRoot = path.join(root, 'plugin', 'presets');
    fs.mkdirSync(presetRoot, { recursive: true });
    fs.writeFileSync(path.join(presetRoot, 'Init.vstpreset'), presetBytes(CLASS_ID));
    const projectDir = path.join(root, 'project');
    await createProject(projectDir, bundle, { env });
    return { cwd, env, projectDir, hostExe, sidecarPath, presetRoot };
  }

  interface Run {
    readonly code: ExitCode;
    readonly stdout: string;
    readonly stderr: string;
    readonly workDir: string | undefined;
  }

  function capture(s: Setup): { readonly io: CliIo; readonly out: string[]; readonly err: string[] } {
    const out: string[] = [];
    const err: string[] = [];
    const io: CliIo = {
      cwd: s.cwd,
      env: s.env,
      stdout: (t) => out.push(t),
      stderr: (t) => err.push(t),
    };
    return { io, out, err };
  }

  /** Remembers the work directory a run named, for removal after the case. */
  function finish(code: ExitCode, out: readonly string[], err: readonly string[]): Run {
    const stdout = out.join('');
    const stderr = err.join('');
    const workDir = /^work directory: (.+)$/m.exec(`${stdout}${stderr}`)?.[1];
    if (workDir !== undefined) workDirs.push(workDir);
    return { code, stdout, stderr, workDir };
  }

  function argsOf(s: Setup): string[] {
    return [s.projectDir, '--host', s.hostExe, '--sidecar', s.sidecarPath];
  }

  /** Runs the command to completion without moving the fake clock. */
  async function run(s: Setup, script: SessionScript = {}, args: readonly string[] = argsOf(s)): Promise<Run> {
    const { io, out, err } = capture(s);
    const deps: MetadataDeps = { launcher: fakeHosts(script).launcher, clock: systemClock };
    return finish(await metadataCommand(args, io, deps), out, err);
  }

  /** The project as a test compares it: its listing (path, size, mtime, SHA-256) and the manifest bytes. */
  function projectState(s: Setup): { readonly listing: unknown; readonly manifest: Buffer } {
    return { listing: listTree(s.projectDir), manifest: fs.readFileSync(path.join(s.projectDir, 'project.json')) };
  }

  function entriesOf(s: Setup): readonly ArtifactEntry[] {
    const manifest = JSON.parse(fs.readFileSync(path.join(s.projectDir, 'project.json'), 'utf8')) as {
      artifacts: readonly ArtifactEntry[];
    };
    return manifest.artifacts;
  }

  function fileBytes(s: Setup, parts: readonly string[]): Buffer {
    return fs.readFileSync(path.join(s.projectDir, ...parts));
  }

  /**
   * The stdout lines between the report's counts line and the work directory line: the change list, after the one line
   * that the fake's plugin has no Presentation API (Phase 12 FR-018).
   */
  function changeLines(stdout: string): string[] {
    const lines = stdout.split('\n');
    const counts = lines.findIndex((l) => l.startsWith('pages '));
    const work = lines.findIndex((l) => l.startsWith('work directory: '));
    expect(lines[counts + 1]).toBe('the plugin has no Presentation API: the snapshot has no presentation schema');
    return lines.slice(counts + 2, work);
  }

  it("the project's run-configuration.json seeds both host sessions (Phase 10 FR-011); an invalid one refuses", async () => {
    const s = await setup();
    const file = path.join(s.projectDir, 'run-configuration.json');
    const configuration = { schemaVersion: 1, process: { sampleRate: 48000, blockSize: 256, channels: 'stereo' },
      capture: { videoSize: { width: 1280, height: 720 } },
      seeds: [{ relativePath: 'settings/editor.json', content: '{"lastOpened":0}' }] };
    writeJsonFile(file, configuration);
    const seeded = await run(s);
    expect(seeded.stderr).toBe('');
    expect(seeded.code).toBe(0);
    for (const session of ['dump', 'sampling']) {
      const record = JSON.parse(fs.readFileSync(path.join(seeded.workDir ?? '', session, 'host-session.json'), 'utf8')) as
        { seeds: { relativePath: string; sha256Before: string; sha256After: string }[] };
      expect(record.seeds.map((x) => x.relativePath), session).toEqual(['settings/editor.json']);
      expect(record.seeds[0]?.sha256After).toBe(record.seeds[0]?.sha256Before);
    }

    writeJsonFile(file, { ...configuration, schemaVersion: 2 });
    const before = projectState(s);
    const hosts = fakeHosts();
    const { io, out, err } = capture(s);
    const refused = finish(await metadataCommand(argsOf(s), io, { launcher: hosts.launcher, clock: systemClock }), out, err);
    expect(refused.code).toBe(1);
    expect(refused.stderr).toContain('run-configuration.json');
    expect(refused.stderr).toContain('schemaVersion 2, this build reads 1');
    expect(hosts.count()).toBe(0);
    expect(projectState(s)).toEqual(before);
  });

  it('success exits 0, records plugin-build then plugin-metadata, prints counts and the work directory', async () => {
    const s = await setup();
    const writes: { file: string; data: string }[] = [];
    const writeFile = nodeFsOps.writeFile.bind(nodeFsOps);
    vi.spyOn(nodeFsOps, 'writeFile').mockImplementation(async (file, data) => {
      writes.push({ file, data });
      await writeFile(file, data);
    });

    const result = await run(s);

    expect(result.code).toBe(0);
    expect(result.stderr).toBe('');
    const lines = result.stdout.split('\n');
    expect(lines[0]).toBe(`plugin: Fake Fixture (Krate Audio Test) class ${CLASS_ID} version 1.2.3`);
    expect(lines[1]).toBe('parameters: 2 (continuous 1, discrete 0, boolean 1, enumerated 0)');
    // The fake's plugin listens to nothing (Phase 25 FR-042, SC-011).
    expect(lines.slice(3, 5)).toEqual(['controllers: none', 'programs: none']);
    expect(lines[5]).toMatch(/^pages 2, features 1, presets 1, hints 0, patterns \d+$/);
    // A first generation has no old snapshot: no change list.
    expect(changeLines(result.stdout)).toEqual([]);
    expect(result.stdout.endsWith(`work directory: ${result.workDir ?? '?'}\n`)).toBe(true);

    // PD9: both .tmp files written before either rename; then the manifest once per record, plugin-build first.
    const names = writes.map((w) => path.basename(w.file).split('.')[0] ?? '');
    expect(names).toEqual(['plugin-build', 'plugin-metadata', 'project', 'project']);
    const kindsIn = (data: string): string[] =>
      (JSON.parse(data) as { artifacts: { kind: string }[] }).artifacts.map((a) => a.kind);
    expect(kindsIn(writes[2]?.data ?? '{}')).toEqual(['plugin-build']);
    expect(kindsIn(writes[3]?.data ?? '{}').sort()).toEqual(['plugin-build', 'plugin-metadata']);

    // Read back: both entries, the snapshot's input is the recorded plugin-build, both hashes are the files'.
    const entries = entriesOf(s);
    const build = entries.find((e) => e.kind === 'plugin-build');
    const meta = entries.find((e) => e.kind === 'plugin-metadata');
    expect(build?.path).toBe('metadata/plugin-build.json');
    expect(meta?.path).toBe('metadata/plugin-metadata.json');
    expect(build?.sha256).toBe(sha256(fileBytes(s, BUILD_FILE)));
    expect(meta?.sha256).toBe(sha256(fileBytes(s, SNAPSHOT_FILE)));
    expect(meta?.inputs).toEqual([{ kind: 'plugin-build', sha256: build?.sha256 }]);
    expect(meta?.formatVersion).toBe(1);
    // FR-036: the snapshot's build is plugin-build.json, member for member.
    const buildFile = JSON.parse(fileBytes(s, BUILD_FILE).toString('utf8')) as Record<string, unknown>;
    const snapshot = JSON.parse(fileBytes(s, SNAPSHOT_FILE).toString('utf8')) as {
      build: Record<string, unknown>; midi: unknown;
    };
    expect(buildFile).toEqual({ schemaVersion: 1, ...snapshot.build });
    expect(snapshot.midi).toEqual({ controllers: [], programs: [] });
    // No temporary file is left beside them.
    expect(fs.readdirSync(path.join(s.projectDir, 'metadata')).sort()).toEqual([
      'plugin-build.json', 'plugin-metadata.json',
    ]);
  });

  it('the report lists hidden, left out: ParamID <n> "<title>" (FR-039)', async () => {
    const s = await setup();
    const result = await run(s);
    expect(result.code).toBe(0);
    expect(result.stdout.split('\n')).toContain(`hidden, left out: ParamID ${String(PITCH_BEND)} "Pitch Bend"`);
  });

  it('work directory under os.tmpdir(), not under the repo root, holding dump/ and sampling/ records', async () => {
    const s = await setup();
    const result = await run(s);
    expect(result.code).toBe(0);
    const work = result.workDir ?? '';
    const underTmp = path.relative(os.tmpdir(), work);
    expect(underTmp === '' || underTmp.startsWith('..') || path.isAbsolute(underTmp)).toBe(false);
    expect(path.basename(work).startsWith('krate-demo-metadata-')).toBe(true);
    const underRepo = path.relative(REPO_ROOT, work);
    expect(underRepo.startsWith('..') || path.isAbsolute(underRepo)).toBe(true);
    expect(path.relative(s.projectDir, work).startsWith('..')).toBe(true);
    for (const session of ['dump', 'sampling']) {
      expect(fs.existsSync(path.join(work, session, 'host-session.json'))).toBe(true);
    }
  });

  it('git status --porcelain -- apps/krate-demo plugins unchanged', async () => {
    const gitStatus = (): string =>
      execFileSync('git', ['status', '--porcelain', '--', 'apps/krate-demo', 'plugins'], {
        cwd: REPO_ROOT, encoding: 'utf8',
      });
    const before = gitStatus();
    const s = await setup();
    const result = await run(s);
    expect(result.code).toBe(0);
    expect(gitStatus()).toBe(before);
  });

  it('regeneration prints the plugin-version line, one line per changed member and the previous snapshot, nothing else (SC-009)', async () => {
    const s = await setup();
    expect((await run(s)).code).toBe(0);

    // The changed default is on the stepped parameter, so no display table changes (plan section 7.2).
    const second = await run(s, { version: '1.4.0', dump: { bypassDefault: 1, bypassNames: ['Off', 'Active'] } });

    expect(second.code).toBe(0);
    expect(second.stderr).toBe('');
    const changes = changeLines(second.stdout);
    expect(changes).toHaveLength(4);
    expect(changes[0]).toBe('plugin version: 1.2.3 -> 1.4.0');
    const rest = changes.slice(1, 3);
    expect(rest).toEqual(['parameter changed: output.bypass: default 0 -> 1', 'value renamed: output.bypass: "On" -> "Active"']);
    expect(changes[3]).toBe(PREVIOUS_LINE);
  });

  it("after regeneration the manifest's plugin-metadata and plugin-build entries' sha256 equal the new files' SHA-256", async () => {
    const s = await setup();
    expect((await run(s)).code).toBe(0);
    const oldSnapshot = fileBytes(s, SNAPSHOT_FILE);
    const oldBuild = fileBytes(s, BUILD_FILE);

    expect((await run(s, { version: '1.4.0' })).code).toBe(0);

    const snapshot = fileBytes(s, SNAPSHOT_FILE);
    const build = fileBytes(s, BUILD_FILE);
    expect(snapshot.equals(oldSnapshot)).toBe(false);
    expect(build.equals(oldBuild)).toBe(false);
    const entries = entriesOf(s);
    expect(entries.find((e) => e.kind === 'plugin-metadata')?.sha256).toBe(sha256(snapshot));
    expect(entries.find((e) => e.kind === 'plugin-build')?.sha256).toBe(sha256(build));
    const status = await (await openProject(s.projectDir, { env: s.env })).status();
    for (const kind of ['plugin-build', 'plugin-metadata']) {
      expect(status.lines.find((l) => l.kind === kind)?.state).toBe('current');
    }
  });

  it('regeneration with nothing changed prints "no change" and leaves both files byte-identical', async () => {
    const s = await setup();
    expect((await run(s)).code).toBe(0);
    const snapshot = fileBytes(s, SNAPSHOT_FILE);
    const build = fileBytes(s, BUILD_FILE);

    const second = await run(s);

    expect(second.code).toBe(0);
    expect(changeLines(second.stdout)).toEqual(['no change']);
    expect(fileBytes(s, SNAPSHOT_FILE)).toEqual(snapshot);
    expect(fileBytes(s, BUILD_FILE)).toEqual(build);
  });

  it('an old snapshot that is not JSON → one "schema: old snapshot not JSON; not compared" line, exit 0, new snapshot written', async () => {
    const s = await setup();
    expect((await run(s)).code).toBe(0);
    const generated = fileBytes(s, SNAPSHOT_FILE);
    fs.writeFileSync(path.join(s.projectDir, ...SNAPSHOT_FILE), 'not json {');

    const second = await run(s);

    expect(second.code).toBe(0);
    expect(changeLines(second.stdout)).toEqual(['schema: old snapshot not JSON; not compared']);
    expect(fileBytes(s, SNAPSHOT_FILE)).toEqual(generated);
    expect(entriesOf(s).find((e) => e.kind === 'plugin-metadata')?.sha256).toBe(sha256(generated));
  });

  it('an old version 1 snapshot that fails the schema → one "schema: old snapshot schema-invalid ..." line, exit 0', async () => {
    const s = await setup();
    expect((await run(s)).code).toBe(0);
    const generated = fileBytes(s, SNAPSHOT_FILE);
    fs.writeFileSync(path.join(s.projectDir, ...SNAPSHOT_FILE), '{"schemaVersion":1}\n');

    const second = await run(s);

    expect(second.code).toBe(0);
    const changes = changeLines(second.stdout);
    expect(changes).toHaveLength(1);
    expect(changes[0]).toMatch(/^schema: old snapshot schema-invalid \(\d+ issues; first: .+\); not compared$/);
    expect(fileBytes(s, SNAPSHOT_FILE)).toEqual(generated);
  });

  // FR-033's six kinds, each produced by a change between a good first run and the second (SC-008).
  const DRIFT_ROWS: readonly {
    readonly kind: string;
    readonly name: 'drift' | 'class_mismatch';
    readonly change: (s: Setup) => SessionScript;
  }[] = [
    { kind: 'parameter_added', name: 'drift', change: () => ({ dump: { extra: true } }) },
    {
      kind: 'parameter_removed',
      name: 'drift',
      change: (s) => {
        const base = sidecar();
        writeJsonFile(s.sidecarPath, {
          ...base,
          parameters: [...base.parameters, { id: 'output.drive', vstId: 9, title: 'Drive', description: 'The drive.' }],
        });
        return {};
      },
    },
    { kind: 'parameter_renamed', name: 'drift', change: () => ({ dump: { gainTitle: 'Level' } }) },
    {
      kind: 'preset_added',
      name: 'drift',
      change: (s) => {
        fs.writeFileSync(path.join(s.presetRoot, 'Extra.vstpreset'), presetBytes(CLASS_ID));
        return {};
      },
    },
    {
      kind: 'preset_removed',
      name: 'drift',
      change: (s) => {
        fs.rmSync(path.join(s.presetRoot, 'Init.vstpreset'));
        return {};
      },
    },
    { kind: 'class_mismatch', name: 'class_mismatch', change: () => ({ classNotFound: true }) },
  ];

  it.each(DRIFT_ROWS)('drift: $kind exits 1 naming $name and the kind; the project is unchanged', async (row) => {
    const s = await setup();
    expect((await run(s)).code).toBe(0);
    const before = projectState(s);

    const second = await run(s, row.change(s));

    expect(second.code).toBe(1);
    expect(second.stdout).toBe('');
    expect(second.stderr.startsWith(`krate-demo metadata: ${row.name}: `)).toBe(true);
    expect(second.stderr).toContain(row.kind);
    expect(second.stderr.endsWith(`work directory: ${second.workDir ?? '?'}\n`)).toBe(true);
    expect(projectState(s)).toEqual(before);
  });

  // Phase 25 FR-041, SC-011: a host that was not asked cannot say "this plugin listens to nothing".
  function expectOlderHostRefusal(result: Run): void {
    expect(result.code).toBe(1);
    expect(result.stdout).toBe('');
    expect(result.stderr.startsWith('krate-demo metadata: unsupported_event_type: the host 0.0.0 does not ')).toBe(true);
    expect(result.stderr).toContain('report what the plugin listens to');
    expect(result.stderr).toContain('older than the application');
  }

  it('a host without the midi member is refused as older than the application, and no snapshot is written', async () => {
    const s = await setup();
    const before = projectState(s);

    expectOlderHostRefusal(await run(s, { olderHost: true }));

    expect(fs.existsSync(path.join(s.projectDir, ...SNAPSHOT_FILE))).toBe(false);
    expect(projectState(s)).toEqual(before);
  });

  it('a host without the midi member leaves an existing snapshot, build file and manifest byte-identical', async () => {
    const s = await setup();
    expect((await run(s)).code).toBe(0);
    const before = projectState(s);

    expectOlderHostRefusal(await run(s, { olderHost: true }));

    expect(projectState(s)).toEqual(before);
  });

  it('a crash leaves an existing snapshot, build file and manifest byte-identical (SC-016)', async () => {
    const s = await setup();
    expect((await run(s)).code).toBe(0);
    const before = projectState(s);

    const second = await run(s, { crashOnParamGet: true });

    expect(second.code).toBe(1);
    expect(second.stderr.startsWith('krate-demo metadata: host_crashed: ')).toBe(true);
    expect(projectState(s)).toEqual(before);
  });

  it('a hang (fake timers through clock) leaves an existing snapshot, build file and manifest byte-identical (SC-016)', async () => {
    const s = await setup();
    expect((await run(s)).code).toBe(0);
    const before = projectState(s);

    const { io, out, err } = capture(s);
    let code: ExitCode | undefined;
    void metadataCommand(argsOf(s), io, { launcher: fakeHosts({ hang: true }).launcher, clock: systemClock }).then(
      (c) => {
        code = c;
      },
    );
    // Moves the fake clock until the unanswered request times out; real time is a safety limit, not a bar.
    const deadline = Date.now() + 15_000;
    while (code === undefined) {
      if (Date.now() > deadline) throw new Error('the hung run never settled');
      await vi.advanceTimersByTimeAsync(500);
      await flush();
    }
    const second = finish(code, out, err);

    expect(second.code).toBe(1);
    expect(second.stderr.startsWith('krate-demo metadata: host_hung: ')).toBe(true);
    expect(projectState(s)).toEqual(before);
  });

  it('an invalid sidecar leaves an existing snapshot, build file and manifest byte-identical (SC-016)', async () => {
    const s = await setup();
    expect((await run(s)).code).toBe(0);
    const before = projectState(s);
    writeJsonFile(s.sidecarPath, { ...sidecar(), bogus: true });

    const hosts = fakeHosts();
    const { io, out, err } = capture(s);
    const second = finish(await metadataCommand(argsOf(s), io, { launcher: hosts.launcher }), out, err);

    expect(second.code).toBe(1);
    expect(second.stderr.startsWith('krate-demo metadata: sidecar_invalid: ')).toBe(true);
    expect(hosts.count()).toBe(0);
    expect(projectState(s)).toEqual(before);
  });

  it('a rename fault after the first write leaves files reported modified (PD9)', async () => {
    const s = await setup();
    expect((await run(s)).code).toBe(0);
    const manifest = fs.readFileSync(path.join(s.projectDir, 'project.json'));

    // Both files land; recording plugin-build then fails at project.json's rename (EIO: no retry, plan PD12).
    const rename = nodeFsOps.rename.bind(nodeFsOps);
    vi.spyOn(nodeFsOps, 'rename').mockImplementation(async (from, to) => {
      if (path.basename(to) === 'project.json') throw Object.assign(new Error('EIO: i/o error, rename'), { code: 'EIO' });
      await rename(from, to);
    });
    const second = await run(s, { version: '1.4.0' });
    vi.restoreAllMocks();

    expect(second.code).toBe(1);
    expect(second.stderr.startsWith('krate-demo metadata: E_WRITE_FAILED: ')).toBe(true);
    expect(fs.readFileSync(path.join(s.projectDir, 'project.json'))).toEqual(manifest);
    expect((JSON.parse(fileBytes(s, BUILD_FILE).toString('utf8')) as { pluginVersion: string }).pluginVersion).toBe(
      '1.4.0',
    );
    const status = await (await openProject(s.projectDir, { env: s.env })).status();
    for (const kind of ['plugin-build', 'plugin-metadata']) {
      expect(status.lines.find((l) => l.kind === kind)?.state).toBe('modified');
    }
  });

  describe('previous snapshot (Phase 22 FR-028, SC-035)', () => {
    const BUNDLE_CHANGE: unknown = expect.stringMatching(/^bundle: [0-9a-f]{64} -> [0-9a-f]{64}$/);
    const previousPath = (s: Setup): string => path.join(s.projectDir, ...PREVIOUS_FILE);

    /** Another build of the same version: other module bytes, so another bundle hash. */
    function rebuildBundle(): void {
      fs.appendFileSync(path.join(temp.path, 'build', 'Fake.vst3', 'Contents', 'x86_64-win', 'Fake.vst3'), 'rebuilt\n');
    }

    it('another version keeps the old bytes and prints the line; a third version replaces them', async () => {
      const s = await setup();
      expect((await run(s)).code).toBe(0);
      expect(fs.existsSync(previousPath(s))).toBe(false);
      const first = fileBytes(s, SNAPSHOT_FILE);

      const second = await run(s, { version: '1.4.0' });

      expect(second.stderr).toBe('');
      expect(second.code).toBe(0);
      expect(changeLines(second.stdout)).toEqual(['plugin version: 1.2.3 -> 1.4.0', PREVIOUS_LINE]);
      expect(fileBytes(s, PREVIOUS_FILE).equals(first)).toBe(true);
      const secondBytes = fileBytes(s, SNAPSHOT_FILE);
      expect(secondBytes.equals(first)).toBe(false);

      const third = await run(s, { version: '1.5.0' });

      expect(third.code).toBe(0);
      expect(changeLines(third.stdout)).toEqual(['plugin version: 1.4.0 -> 1.5.0', PREVIOUS_LINE]);
      expect(fileBytes(s, PREVIOUS_FILE).equals(secondBytes)).toBe(true);
      // One such file, and no temporary file beside it.
      expect(fs.readdirSync(path.join(s.projectDir, 'metadata')).sort()).toEqual([
        'plugin-build.json', 'plugin-metadata.json', 'plugin-metadata.previous.json',
      ]);
    });

    it('the bytes are those of the file, not a new serialization of it', async () => {
      const s = await setup();
      expect((await run(s)).code).toBe(0);
      // The same document in other bytes: a byte order mark, no line breaks, text outside ASCII.
      const document = JSON.parse(fileBytes(s, SNAPSHOT_FILE).toString('utf8')) as { plugin: { vendor: string } };
      document.plugin.vendor = 'Kr\u00e4te \u{1f50a}';
      const bytes = Buffer.from(`\ufeff${JSON.stringify(document)}`, 'utf8');
      fs.writeFileSync(path.join(s.projectDir, ...SNAPSHOT_FILE), bytes);

      const second = await run(s, { version: '1.4.0' });

      expect(second.code).toBe(0);
      expect(changeLines(second.stdout).at(-1)).toBe(PREVIOUS_LINE);
      expect(fileBytes(s, PREVIOUS_FILE).equals(bytes)).toBe(true);
    });

    it('the same version with another bundle hash makes none and leaves an existing one; the change is printed', async () => {
      const s = await setup();
      expect((await run(s)).code).toBe(0);

      rebuildBundle();
      const second = await run(s);

      expect(second.code).toBe(0);
      expect(changeLines(second.stdout)).toEqual([BUNDLE_CHANGE]);
      expect(fs.existsSync(previousPath(s))).toBe(false);

      expect((await run(s, { version: '1.4.0' })).code).toBe(0);
      const previous = fileBytes(s, PREVIOUS_FILE);
      const current = fileBytes(s, SNAPSHOT_FILE);
      rebuildBundle();
      const fourth = await run(s, { version: '1.4.0' });

      expect(fourth.code).toBe(0);
      expect(changeLines(fourth.stdout)).toEqual([BUNDLE_CHANGE]);
      expect(fileBytes(s, SNAPSHOT_FILE).equals(current)).toBe(false);
      expect(fileBytes(s, PREVIOUS_FILE).equals(previous)).toBe(true);
    });

    it.each([
      { what: 'not JSON', bytes: 'not json {' },
      { what: 'schema-invalid', bytes: '{"schemaVersion":1,"plugin":{"version":"1.0.0"}}\n' },
    ])('an old snapshot that is $what is not kept, and an existing previous snapshot stays', async ({ bytes }) => {
      const s = await setup();
      expect((await run(s)).code).toBe(0);
      const file = path.join(s.projectDir, ...SNAPSHOT_FILE);

      fs.writeFileSync(file, bytes);
      const second = await run(s, { version: '1.4.0' });

      expect(second.code).toBe(0);
      expect(changeLines(second.stdout)).toEqual([expect.stringMatching(/^schema: old snapshot .+; not compared$/)]);
      expect(fs.existsSync(previousPath(s))).toBe(false);

      expect((await run(s, { version: '1.5.0' })).code).toBe(0);
      const previous = fileBytes(s, PREVIOUS_FILE);
      fs.writeFileSync(file, bytes);
      const fourth = await run(s, { version: '1.6.0' });

      expect(fourth.code).toBe(0);
      expect(fourth.stdout).not.toContain(PREVIOUS_LINE);
      expect(fileBytes(s, PREVIOUS_FILE).equals(previous)).toBe(true);
    });

    it.each([
      { step: 'writeFile', target: 'plugin-metadata.json.' },
      { step: 'rename', target: 'plugin-metadata.previous.json' },
    ] as const)('a $step that fails at $target leaves every file as it was', async ({ step, target }) => {
      const s = await setup();
      expect((await run(s)).code).toBe(0);
      expect((await run(s, { version: '1.4.0' })).code).toBe(0);
      // Files only: the temporary files that came and went change the directory's own time.
      const files = (): unknown => listTree(s.projectDir).filter((e) => e.kind !== 'dir');
      const before = files();

      // EIO: no retry (Phase 4 PD12).
      const fault = (file: string): void => {
        if (path.basename(file).startsWith(target)) throw Object.assign(new Error(`EIO: i/o error, ${step}`), { code: 'EIO' });
      };
      const writeFile = nodeFsOps.writeFile.bind(nodeFsOps);
      const rename = nodeFsOps.rename.bind(nodeFsOps);
      if (step === 'writeFile') {
        vi.spyOn(nodeFsOps, 'writeFile').mockImplementation(async (file, data) => {
          fault(file);
          await writeFile(file, data);
        });
      } else {
        vi.spyOn(nodeFsOps, 'rename').mockImplementation(async (from, to) => {
          fault(to);
          await rename(from, to);
        });
      }
      const third = await run(s, { version: '1.5.0' });
      vi.restoreAllMocks();

      expect(third.code).toBe(1);
      expect(third.stdout).toBe('');
      expect(third.stderr.startsWith('krate-demo metadata: E_WRITE_FAILED: ')).toBe(true);
      expect(files()).toEqual(before);
    });

    it('status does not list the file or depend on it, and the manifest has no entry for it', async () => {
      const s = await setup();
      expect((await run(s)).code).toBe(0);
      expect((await run(s, { version: '1.4.0' })).code).toBe(0);
      const statusOf = async (): Promise<unknown> => (await openProject(s.projectDir, { env: s.env })).status();

      expect(fs.existsSync(previousPath(s))).toBe(true);
      const withFile = await statusOf();
      expect(JSON.stringify(withFile)).not.toContain('previous');
      expect(entriesOf(s).map((e) => e.path).sort()).toEqual(['metadata/plugin-build.json', 'metadata/plugin-metadata.json']);

      fs.rmSync(previousPath(s));
      expect(await statusOf()).toEqual(withFile);
    });
  });

  it('a second run without --sidecar is a usage error', async () => {
    const s = await setup();
    expect((await run(s)).code).toBe(0);
    const before = projectState(s);

    const hosts = fakeHosts();
    const { io, out, err } = capture(s);
    const second = finish(
      await metadataCommand([s.projectDir, '--host', s.hostExe], io, { launcher: hosts.launcher }),
      out,
      err,
    );

    expect(second.code).toBe(2);
    expect(second.stdout).toBe('');
    expect(second.stderr).toBe(
      'krate-demo metadata: missing --sidecar <file>\n'
        + 'Usage: krate-demo metadata <projectDir> --host <krate_demo_host.exe> --sidecar <metadata.json>\n',
    );
    expect(second.workDir).toBeUndefined();
    expect(hosts.count()).toBe(0);
    expect(projectState(s)).toEqual(before);
  });
});
