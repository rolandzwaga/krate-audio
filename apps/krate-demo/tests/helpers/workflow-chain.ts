// The workflow as a chain of commands on one project (specs/krate-demo-phase16/plan.md section 3.5; tasks.md T021): each
// `command` is the real command function with a fake host, recorder or FFmpeg behind it, so a test reads as the ten
// steps. The plugin is the fixture plugin of tests/helpers/metadata-fixtures.ts with the elements that the real one has,
// and with one preset, which the examples of the authoring pack need.
// Nothing is written outside the given root folder.

import * as fs from 'node:fs';
import * as fsp from 'node:fs/promises';
import * as path from 'node:path';

import { vi } from 'vitest';

import { createVideoCompositor } from '../../src/assembly/compositor.ts';
import type { AssemblyCommandDeps } from '../../src/cli/assembly-inputs.ts';
import { exportPackCommand } from '../../src/cli/export-pack.ts';
import { exportCommand } from '../../src/cli/export.ts';
import { importVoiceCommand } from '../../src/cli/import-voice.ts';
import { metadataCommand } from '../../src/cli/metadata.ts';
import { previewCommand } from '../../src/cli/preview.ts';
import { runRunCommand } from '../../src/cli/run-command.ts';
import { runCli } from '../../src/cli/run.ts';
import type { CliIo, ExitCode } from '../../src/cli/run.ts';
import type { CommandName } from '../../src/cli/usage.ts';
import { systemClock } from '../../src/host/clock.ts';
import type { HostLauncher } from '../../src/host/launcher.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import { createNarrationImporter } from '../../src/narration/importer.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { expectedPath, ruleOf } from '../../src/project/kinds.ts';
import type { Manifest } from '../../src/project/manifest.ts';
import { AUTHORING_EXAMPLES_DIR } from './authoring-fixtures.ts';
import { sine, writeFloatWav } from './capture-wav.ts';
import { withEnv } from './cli.ts';
import { DEMO_FILES_DIR } from './demo-files.ts';
import { driveEngine, settleEngine } from './engine-run-context.ts';
import { fakeAudioTool } from './fake-audio-tool.ts';
import type { FakeVoice } from './fake-audio-tool.ts';
import { fakeEngineHost } from './fake-engine-host.ts';
import { fakeFfmpeg } from './fake-ffmpeg.ts';
import { FakeHostCore } from './fake-host-core.ts';
import type { FakeHostMidi } from './fake-host-core.ts';
import { fakeLauncher } from './fake-host-process.ts';
import { FakePresentation } from './fake-presentation.ts';
import type { FakePresentationOptions } from './fake-presentation.ts';
import { fixtureDump, fixtureSidecar, presetBytes, writeJsonFile } from './metadata-fixtures.ts';
import { scriptedCapture } from './scripted-capture.ts';
import type { AttemptScript } from './scripted-capture.ts';
import { stubVst3Roots } from './vst3-stubs.ts';

export interface ChainOptions {
  /** Written as demo.json after `metadata`, when the project has none. */
  readonly demo: (snapshot: Snapshot) => unknown;
  /** By file name. Read at every `import-voice`, so a case can put another recording in the place of one. */
  readonly voices: Readonly<Record<string, FakeVoice>>;
}

export interface CommandEnd { readonly exitCode: number; readonly stdout: string; readonly stderr: string }

export interface Chain {
  /** The demo project. */
  readonly dir: string;
  /** TEMP, TMP, APPDATA, LOCALAPPDATA and ProgramData are folders below the root; the last three start empty. */
  readonly env: NodeJS.ProcessEnv;
  /** Every process the commands would have started; `ffmpeg` counts ffprobe too. */
  readonly starts: { host: number; recorder: number; ffmpeg: number };
  /**
   * Runs `krate-demo <name>` on the project. The project folder and the options that the command requires are given
   * here; `args` are added after them, and an option given twice has the last value.
   */
  command(name: CommandName, ...args: readonly string[]): Promise<CommandEnd>;
  /** `<kind>/<key>` to SHA-256, from the manifest; a file on disk with another hash is an error. */
  replayHashes(): Promise<ReadonlyMap<string, string>>;
  /** The project as it is now, below another root, with nothing counted. The plugin and the host stay where they are. */
  copyTo(root: string): Chain;
}

/** What the user has before the first step. The commands only read it, so the copies share it. */
interface Installation { readonly module: string; readonly hostExe: string; readonly sidecar: string; readonly toolsDir: string }

const REDIRECTED = ['TEMP', 'TMP', 'APPDATA', 'LOCALAPPDATA', 'ProgramData'] as const;
/** More than the takes of any case: a call past the last entry would write a text in place of the WAV (tasks.md correction 5). */
const MAX_TAKES = 32;
const LEVEL_DBFS = -20;

const REFERENCE_DIR = path.join(DEMO_FILES_DIR, 'fixture-reference');

function fixturePresentation(): FakePresentationOptions {
  const { presentation } = readSnapshot(path.join(REFERENCE_DIR, 'plugin-metadata.json'));
  if (presentation === undefined) throw new Error('workflow chain: the reference snapshot has no presentation schema');
  return { schema: presentation.schema, maxHighlights: presentation.capabilities.maxHighlights };
}

/**
 * What the fixture plugin listens to, on its channels 0 to 14 (fixture-plugin/src/fixture_ids.h; specs/krate-demo-phase25
 * FR-051). The examples of its authoring pack use it.
 */
function fixtureMidi(): FakeHostMidi {
  const channels = Array.from({ length: 15 }, (_, channel) => channel);
  return {
    controllers: channels.flatMap((channel) => [
      { kind: 'pitchBend' as const, channel, id: 2, default: 8192 },
      { kind: 'controlChange' as const, controller: 1, channel, id: 3, default: 0 },
      { kind: 'controlChange' as const, controller: 7, channel, id: 0, default: 127 },
      { kind: 'controlChange' as const, controller: 64, channel, id: 4, default: 0 },
      { kind: 'channelPressure' as const, channel, id: 5, default: 0 },
    ]),
    programs: channels.map((channel) => ({ channel, id: 6, count: 8 })),
  };
}

/** The host of `metadata`: the fixture plugin, loaded. */
function metadataHost(): FakeHostCore {
  const plugin = new FakePresentation(fixturePresentation(),
    { clock: systemClock, sample: () => null, notify: () => undefined });
  const core = new FakeHostCore({
    dump: fixtureDump(), rung: 2, midi: fixtureMidi(),
    onPresentation: (method, params) => plugin.handle(method, params),
  });
  core.on('plugin.load', (_params, id) => {
    core.reply(id, {
      classInfo: {
        name: 'KrateDemoFixture', vendor: 'Krate Audio', version: '0.1.0', sdkVersion: 'VST 3.8.0',
        category: 'Audio Module Class', classId: fixtureSidecar().plugin.classId, controllerClassId: '1'.repeat(32),
      },
      parameterCount: fixtureDump().length,
      tailSamples: '0',
      latencySamples: 0,
      buses: { audioInputs: [], audioOutputs: [{ name: 'Output', channels: 2 }], eventInputs: 1 },
      setupCalls: [{ call: 'initialize', result: 0, resultName: 'kResultOk', thread: 'ui' }],
    });
  });
  return core;
}

/** A take whose WAV has a tone from its first sample to a tenth of a second after the content. */
const TAKE: AttemptScript = {
  writeWav: (file, { sampleRate, contentEndSample }) => {
    const tone = sine(LEVEL_DBFS, 220);
    writeFloatWav(file, { sampleRate, frames: contentEndSample + Math.round(sampleRate / 10), channels: [tone, tone] });
  },
};

/** Sets the variables in this process, for `os.tmpdir()`, and gives what puts the old ones back. */
function redirectProcess(env: NodeJS.ProcessEnv): () => void {
  const before = REDIRECTED.map((name) => [name, process.env[name]] as const);
  for (const name of REDIRECTED) process.env[name] = env[name];
  return () => {
    for (const [name, value] of before) {
      if (value === undefined) Reflect.deleteProperty(process.env, name);
      else process.env[name] = value;
    }
  };
}

function makeChain(root: string, installation: Installation, options: ChainOptions): Chain {
  const { module, hostExe, sidecar, toolsDir } = installation;
  const folder = (name: string): string => {
    const dir = path.join(root, name);
    fs.mkdirSync(dir, { recursive: true });
    return dir;
  };
  const dir = path.join(root, 'project');
  const inProject = (relative: string): string => path.join(dir, ...relative.split('/'));
  const snapshotFile = inProject(expectedPath('plugin-metadata', undefined));
  const demoFile = inProject(expectedPath('demo-file', undefined));
  const [packs, script, voices] = ['packs', 'script', 'voices'].map(folder) as [string, string, string];
  const temp = folder('temp');
  const env = withEnv(process.env, {
    ...stubVst3Roots(root).overrides,
    TEMP: temp, TMP: temp, APPDATA: folder('appdata'), LOCALAPPDATA: folder('localappdata'), ProgramData: folder('programdata'),
    KRATE_DEMO_FFMPEG: toolsDir,
  });
  const starts = { host: 0, recorder: 0, ffmpeg: 0 };

  const counted = (launcher: HostLauncher): HostLauncher => (...args) => {
    starts.host += 1;
    return launcher(...args);
  };

  const importVoice = (args: readonly string[], io: CliIo): Promise<ExitCode> => {
    // The bytes stand for the recording: the same one again is the same file.
    fs.rmSync(voices, { recursive: true, force: true });
    folder('voices');
    for (const [name, voice] of Object.entries(options.voices)) {
      fs.writeFileSync(path.join(voices, name), `not real audio: ${sha256Hex(voice.decode.stdout)}\n`);
    }
    const tool = fakeAudioTool(options.voices, () => {
      starts.ffmpeg += 1;
    });
    return importVoiceCommand(args, io, { createNarration: () => createNarrationImporter({ runTool: tool.run }) });
  };

  /** On vitest's fake clock, which the takes need. Every host process has ended when it settles. */
  const run = async (args: readonly string[], io: CliIo): Promise<ExitCode> => {
    const snapshot = fs.existsSync(snapshotFile) ? readSnapshot(snapshotFile) : undefined;
    vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'setInterval', 'clearInterval', 'performance'] });
    try {
      const host = fakeEngineHost({ clock: systemClock, presentation: fixturePresentation(),
        ...(snapshot === undefined ? {} : { snapshot }) });
      const capture = scriptedCapture({ attempts: Array.from({ length: MAX_TAKES }, () => TAKE) }, { clock: systemClock });
      try {
        return await driveEngine(runRunCommand(args, io, { engine: {
          openHost: (session) => {
            starts.host += 1;
            return host.openHost(session);
          },
          createCapture: () => capture,
          clock: systemClock,
        } }));
      } finally {
        starts.recorder += capture.calls.filter((call) => call.method === 'start').length;
        for (const session of host.sessions) if (!session.exited) session.process.exitWith(1, null);
        await settleEngine();
      }
    } finally {
      vi.useRealTimers();
    }
  };

  const assemblyDeps = (): AssemblyCommandDeps => {
    const ffmpeg = fakeFfmpeg();
    return { createCompositor: () => createVideoCompositor({ run: (job, clock) => {
      starts.ffmpeg += 1;
      return ffmpeg.run(job, clock);
    } }) };
  };

  const perform = async (name: CommandName, args: readonly string[], io: CliIo): Promise<ExitCode> => {
    switch (name) {
      case 'init': {
        const exitCode = await runCli(['init', dir, '--module', module, ...args], io);
        // The user puts it into the new project (spec DS5, FR-018). It is the fixture plugin's own.
        if (exitCode === 0) fs.copyFileSync(path.join(REFERENCE_DIR, 'run-configuration.json'), inProject('run-configuration.json'));
        return exitCode;
      }
      case 'metadata': {
        const exitCode = await metadataCommand([dir, '--host', hostExe, '--sidecar', sidecar, ...args], io,
          { launcher: counted(fakeLauncher(metadataHost).launcher) });
        if (exitCode === 0 && !fs.existsSync(demoFile)) writeJsonFile(demoFile, options.demo(readSnapshot(snapshotFile)));
        return exitCode;
      }
      // The application has examples for its supported plugins only; the fixture plugin's are among the tests' files.
      case 'export-pack': return exportPackCommand([dir, '--out', packs, ...args], io, { examplesRoot: AUTHORING_EXAMPLES_DIR });
      case 'narration-script': return runCli([name, dir, '--out', script, ...args], io);
      case 'import-voice': return importVoice([dir, '--from', voices, ...args], io);
      case 'run': return run([dir, '--host', hostExe, ...args], io);
      case 'preview': return previewCommand([dir, ...args], io, assemblyDeps());
      case 'export': return exportCommand([dir, ...args], io, assemblyDeps());
      case 'validate':
      case 'status': return runCli([name, dir, ...args], io);
      case 'catalog-diff': throw new Error('workflow chain: catalog-diff belongs to no step');
      case 'presentation': throw new Error('workflow chain: presentation belongs to no step, and it would start the host');
    }
  };

  return {
    dir,
    env,
    starts,
    command: async (name, ...args) => {
      let stdout = '';
      let stderr = '';
      const restore = redirectProcess(env);
      try {
        const exitCode = await perform(name, args, {
          cwd: root,
          env,
          stdout: (text) => {
            stdout += text;
          },
          stderr: (text) => {
            stderr += text;
          },
        });
        return { exitCode, stdout, stderr };
      } finally {
        restore();
      }
    },
    replayHashes: async () => {
      const { artifacts } = JSON.parse(await fsp.readFile(inProject('project.json'), 'utf8')) as Manifest;
      const hashes = new Map<string, string>();
      for (const { kind, key = '', path: relative, sha256 } of artifacts) {
        if (!ruleOf(kind).replay) continue;
        const onDisk = sha256Hex(await fsp.readFile(inProject(relative)));
        if (onDisk !== sha256) {
          throw new Error(`workflow chain: ${kind}/${key} has the SHA-256 ${onDisk}, the manifest says ${sha256}`);
        }
        hashes.set(`${kind}/${key}`, sha256);
      }
      return hashes;
    },
    copyTo: (otherRoot) => {
      fs.cpSync(dir, path.join(otherRoot, 'project'), { recursive: true, preserveTimestamps: true });
      return makeChain(otherRoot, installation, options);
    },
  };
}

/** Prepares what the user has before the first step, below `root`; no command has run yet. */
export async function openChain(root: string, options: ChainOptions): Promise<Chain> {
  const write = async (file: string, text: string): Promise<string> => {
    await fsp.mkdir(path.dirname(file), { recursive: true });
    await fsp.writeFile(file, text);
    return file;
  };
  const module = path.join(root, 'build', 'KrateDemoFixture.vst3');
  await write(path.join(module, 'Contents', 'x86_64-win', 'KrateDemoFixture.vst3'), 'not a real plugin: it is never loaded\n');
  const hostExe = await write(path.join(root, 'build', 'krate_demo_host.exe'), 'not a real host: it is never started\n');
  const toolsDir = path.join(root, 'tools');
  for (const name of ['ffmpeg.exe', 'ffprobe.exe']) await write(path.join(toolsDir, name), '');
  const sidecar = path.join(root, 'plugin', 'demo', 'metadata.json');
  const plugin = fixtureSidecar();
  writeJsonFile(sidecar, { ...plugin, presets: [{ id: 'preset.init', file: 'Init.vstpreset', description: 'The default sound.' }] });
  const presetRoot = path.join(path.dirname(sidecar), plugin.presetRoot);
  await fsp.mkdir(presetRoot);
  await fsp.writeFile(path.join(presetRoot, 'Init.vstpreset'), presetBytes(plugin.plugin.classId));
  return makeChain(root, { module, hostExe, sidecar, toolsDir }, options);
}
