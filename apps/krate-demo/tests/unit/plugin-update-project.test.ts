// A project with recordings after an update of the plugin (specs/krate-demo-phase22/tasks.md T071; plan section 7.2 rows
// 014 and 034; spec FR-029, FR-035, SC-014, SC-034): `status` calls every recording stale and names no changed entry,
// `catalog-diff` with the kept snapshot names the one segment that uses it, and `validate` and `run` still accept the file.
// The project is recorded once, with a fake host and recorder, and copied per case. `metadata` runs with a host of this
// file, because the plugin of the workflow chain has one version only.

import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { afterAll, afterEach, beforeAll, describe, expect, it, vi } from 'vitest';

import { metadataCommand } from '../../src/cli/metadata.ts';
import { runCli } from '../../src/cli/run.ts';
import type { CliIo, ExitCode } from '../../src/cli/run.ts';
import type { DemoFile } from '../../src/validator/types.ts';
import { FakeHostCore } from '../helpers/fake-host-core.ts';
import { fakeLauncher } from '../helpers/fake-host-process.ts';
import { fixtureDump, fixtureSidecar, writeJsonFile } from '../helpers/metadata-fixtures.ts';
import { removeTempTree, useTempDir } from '../helpers/temp-dir.ts';
import { openChain } from '../helpers/workflow-chain.ts';
import type { Chain, CommandEnd } from '../helpers/workflow-chain.ts';

/** What of the plugin a build decides here: its version and the default of `output.gain`. */
interface PluginBuild { readonly version: string; readonly gainDefault: number }

const OLD: PluginBuild = { version: '0.1.0', gainDefault: 0.5 };
const UPDATED: PluginBuild = { version: '0.2.0', gainDefault: 0.6 };
/** The control: the same new version, in which no entry changed. */
const UNCHANGED: PluginBuild = { ...UPDATED, gainDefault: OLD.gainDefault };

const SNAPSHOT = 'metadata/plugin-metadata.json';
const PREVIOUS = 'metadata/plugin-metadata.previous.json';
const PREVIOUS_LINE = `previous snapshot: ${PREVIOUS}\n`;
const GAIN_LINE = 'parameter changed: output.gain: default 0.5 -> 0.6';
const REPLAY_KINDS = ['execution-log', 'screen-recording', 'plugin-audio'];
const SEGMENTS = ['bypass', 'gain'];

/** Two segments of 3000 ms, of which only `gain` uses `output.gain`. */
const DEMO: DemoFile = {
  schemaVersion: 1, pluginId: fixtureSidecar().plugin.id, pluginVersion: OLD.version, title: 'Bypass and gain',
  targetDurationMs: 6000,
  segments: [['bypass', 'output.bypass', 1], ['gain', 'output.gain', 0.3]].map(([id, parameterId, value], i) => ({
    id: String(id), title: `The ${String(id)}`, purpose: `Show the ${String(id)}.`,
    documentationReferences: [{ catalog: 'feature.output' }], startTimeMs: i * 3000, narrationSegmentId: `${String(id)}_voice`,
    actions: [
      { type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs: 1000 },
      { type: 'wait', durationMs: 500 },
      { type: 'set_parameter', parameterId: String(parameterId), value: Number(value) },
      { type: 'wait', durationMs: 2500 },
    ],
  })),
  narration: SEGMENTS.map((id) => ({ id: `${id}_voice`, demoSegmentId: id, text: `This is the ${id}.`,
    estimatedDurationMs: 1200, references: [{ catalog: `output.${id}` }] })),
};

const temp = useTempDir('krate-demo-p22-update-');
/** Holds the plugin, the host's stand-in and the recorded project; `useTempDir` makes a folder per case. */
let root = '';
let recorded: Chain;

async function end(chain: Chain, command: (io: CliIo) => Promise<ExitCode>): Promise<CommandEnd> {
  let stdout = '';
  let stderr = '';
  const exitCode = await command({ cwd: chain.dir, env: chain.env, stdout: (t) => { stdout += t; }, stderr: (t) => { stderr += t; } });
  return { exitCode, stdout, stderr };
}

/** `krate-demo metadata` on the project, with `build` in the place of the plugin. */
async function metadata(chain: Chain, build: PluginBuild): Promise<CommandEnd> {
  const dump = fixtureDump().map((p) => (p.title === 'Gain' ? { ...p, defaultNormalizedValue: build.gainDefault } : p));
  const { launcher } = fakeLauncher(() => {
    const core = new FakeHostCore({ dump });
    core.on('plugin.load', (_params, id) => {
      core.reply(id, {
        classInfo: {
          name: 'KrateDemoFixture', vendor: 'Krate Audio', version: build.version, sdkVersion: 'VST 3.8.0',
          category: 'Audio Module Class', classId: fixtureSidecar().plugin.classId, controllerClassId: '1'.repeat(32),
        },
        parameterCount: dump.length,
        tailSamples: '0',
        latencySamples: 0,
        buses: { audioInputs: [], audioOutputs: [{ name: 'Output', channels: 2 }], eventInputs: 1 },
        setupCalls: [{ call: 'initialize', result: 0, resultName: 'kResultOk', thread: 'ui' }],
      });
    });
    return core;
  });
  fs.writeFileSync(path.join(root, 'build', 'KrateDemoFixture.vst3', 'Contents', 'x86_64-win', 'KrateDemoFixture.vst3'),
    `not a real plugin: ${JSON.stringify(build)}\n`);
  // The command's work directory goes into the project's temporary folder.
  vi.stubEnv('TEMP', chain.env.TEMP);
  try {
    return await end(chain, (io) => metadataCommand([chain.dir, '--host', path.join(root, 'build', 'krate_demo_host.exe'),
      '--sidecar', path.join(root, 'plugin', 'demo', 'metadata.json')], io, { launcher }));
  } finally {
    vi.unstubAllEnvs();
  }
}

function expectDone({ exitCode, stdout, stderr }: CommandEnd): string {
  expect(exitCode, stderr + stdout).toBe(0);
  return stdout;
}

const bytesOf = (chain: Chain, file: string): Buffer => fs.readFileSync(path.join(chain.dir, file));

/** The project's file against the kept snapshot, as the user does after an update. */
const catalogDiff = (chain: Chain): Promise<CommandEnd> =>
  end(chain, (io) => runCli(['catalog-diff', PREVIOUS, SNAPSHOT, '--demo', 'demo.json'], io));

/** What `catalog-diff` prints about the demo file: its verdict and the lines under it. */
const verdictOf = (stdout: string): readonly string[] => {
  const lines = stdout.trimEnd().split('\n');
  return lines.slice(lines.findIndex((line) => line.startsWith('demo.json: ')));
};

/** State and reason of the three recorded files of each segment, as `status` prints them. */
function recordingsOf(status: string): Readonly<Record<string, readonly string[]>> {
  const lines = status.split('\n').map((line) => /^(\S+) ([^\s:]+):(\S+) \S+(.*)$/.exec(line)?.slice(1) ?? []);
  return Object.fromEntries(SEGMENTS.map((id) => [id, lines
    .filter(([, kind, key]) => key === id && REPLAY_KINDS.some((k) => k === kind))
    .map(([state = '', kind = '', , reason = '']) => `${state} ${kind}${reason}`)]));
}

/** A copy of the recorded project, after `metadata` with `build`. */
async function updatedProject(build: PluginBuild): Promise<Chain> {
  const chain = recorded.copyTo(temp.path);
  expect(expectDone(await metadata(chain, build))).toContain(PREVIOUS_LINE);
  return chain;
}

beforeAll(async () => {
  root = fs.realpathSync.native(fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p22-recorded-')));
  recorded = await openChain(root, { demo: () => DEMO, voices: {} });
  expectDone(await recorded.command('init'));
  expectDone(await metadata(recorded, OLD));
  writeJsonFile(path.join(recorded.dir, 'demo.json'), DEMO);
  expectDone(await recorded.command('validate'));
  expectDone(await recorded.command('run'));
}, 30_000);

afterEach(() => {
  vi.unstubAllEnvs();
});

afterAll(() => {
  if (root !== '') removeTempTree(root, []);
});

describe('SC-014 stale after the update', () => {
  it('status: the recordings of both segments are stale, for the same reason, and no changed entry is named', async () => {
    const before = recordingsOf(expectDone(await recorded.command('status')));
    for (const id of SEGMENTS) expect(before[id], id).toEqual(REPLAY_KINDS.map((kind) => `current ${kind}`));

    const status = expectDone(await (await updatedProject(UPDATED)).command('status'));
    const after = recordingsOf(status);
    for (const id of SEGMENTS) expect(after[id], id).toEqual(REPLAY_KINDS.map((kind) => `stale ${kind} (plugin-build changed)`));
    expect(status).not.toContain('output.gain');
  });

  it('the previous snapshot holds the old bytes, also after a second metadata with the same build', async () => {
    const old = bytesOf(recorded, SNAPSHOT);
    const chain = await updatedProject(UPDATED);
    expect(bytesOf(chain, PREVIOUS).equals(old)).toBe(true);
    expect(bytesOf(chain, SNAPSHOT).equals(old)).toBe(false);

    expect(expectDone(await metadata(chain, UPDATED))).not.toContain(PREVIOUS_LINE);
    expect(bytesOf(chain, PREVIOUS).equals(old)).toBe(true);
  });

  it('catalog-diff names only the segment that uses the parameter, and exits 1', async () => {
    const { exitCode, stdout, stderr } = await catalogDiff(await updatedProject(UPDATED));
    expect(stderr).toBe('');
    expect(stdout.split('\n')).toContain(GAIN_LINE);
    // The display table holds the text of the default, so this build changes both.
    const use = '  segment gain at /segments/1/actions/2/parameterId: ';
    expect(verdictOf(stdout)).toEqual(['demo.json: uses changes', `${use}${GAIN_LINE}`,
      expect.stringContaining(`${use}parameter changed: output.gain: display table {"default":"0.5",`)]);
    expect(exitCode).toBe(1);
  });
});

describe('SC-034 only catalog-diff judges a change', () => {
  it('validate, run and status judge no change', async () => {
    const chain = await updatedProject(UPDATED);
    expect(verdictOf((await catalogDiff(chain)).stdout)[0]).toBe('demo.json: uses changes');

    const status = expectDone(await chain.command('status'));
    fs.rmSync(path.join(chain.dir, PREVIOUS));
    expect(expectDone(await chain.command('status'))).toBe(status);

    const findings = expectDone(await chain.command('validate')).split('\n').filter((line) => /^(ERROR|WARNING) /.test(line));
    expect(findings).toEqual(['WARNING plugin_version_differs at /pluginVersion']);

    const outline = expectDone(await chain.command('run', '--dry-run'));
    expect(outline).toMatch(/^krate-demo run --dry-run: demo\.json sha256 [0-9a-f]{64}, 2 segments\n/);
  });

  it('a new version without a changed entry: the same status, and catalog-diff has nothing against the file', async () => {
    const statusAfter = async (build: PluginBuild): Promise<string> => {
      const chain = await updatedProject(build);
      const status = expectDone(await chain.command('status'));
      if (build === UNCHANGED) expect(verdictOf(expectDone(await catalogDiff(chain)))).toEqual(['demo.json: valid']);
      fs.rmSync(chain.dir, { recursive: true });
      return status;
    };
    expect(await statusAfter(UNCHANGED)).toBe(await statusAfter(UPDATED));
  });
});
