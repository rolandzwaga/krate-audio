// `krate-demo metadata` stores the plugin's presentation schema (specs/krate-demo-phase12/spec.md FR-018 to FR-020,
// SC-009; plan.md section 3.7; tasks.md T035): the command in-process against the fake host, whose plugin is the scripted
// one of tests/helpers/fake-presentation.ts. Every project, bundle, sidecar and preset tree lives in the test's temp
// directory; the command's own work directory (under os.tmpdir()) is removed after each case.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import { metadataCommand } from '../../src/cli/metadata.ts';
import type { ExitCode } from '../../src/cli/run.ts';
import { systemClock } from '../../src/host/clock.ts';
import type { ContractError, PresentationElement, PresentationSchemaDocument } from '../../src/host/presentation-types.ts';
import { canonicalJson } from '../../src/project/canonical.ts';
import { createProject } from '../../src/project/index.ts';
import { withEnv } from '../helpers/cli.ts';
import { FakeHostCore } from '../helpers/fake-host-core.ts';
import type { FakePresentationAnswer } from '../helpers/fake-host-core.ts';
import { fakeLauncher } from '../helpers/fake-host-process.ts';
import { FakePresentation } from '../helpers/fake-presentation.ts';
import type { FakePresentationOptions } from '../helpers/fake-presentation.ts';
import { listTree } from '../helpers/listing.ts';
import { fixtureDump, fixtureSidecar, writeJsonFile } from '../helpers/metadata-fixtures.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

const NO_SCHEMA_LINE = 'the plugin has no Presentation API: the snapshot has no presentation schema';
const SNAPSHOT_FILE = ['metadata', 'plugin-metadata.json'];

const CLASS_INFO = {
  name: 'Fake Fixture', vendor: 'Krate Audio Test', version: '1.2.3', sdkVersion: 'VST 3.8.0',
  category: 'Audio Module Class', classId: fixtureSidecar().plugin.classId,
  controllerClassId: 'ABCDEF0123456789ABCDEF0123456789',
};

const FIRST_TAB = 'main.first_tab';
const SECOND_TAB = 'main.second_tab';
const PANEL = 'first.level_panel';
const CONTROL = 'first.level_control';

/** Not in ID order, so an order that the command made up would show. */
const ELEMENTS: readonly PresentationElement[] = [
  { id: SECOND_TAB, type: 'tab', label: 'Second', actions: ['select'] },
  { id: FIRST_TAB, type: 'tab', label: 'First', actions: ['select'], default: { selected: true } },
  { id: PANEL, type: 'panel', label: 'Level', parent: FIRST_TAB, actions: ['expand', 'collapse'], default: { expanded: false } },
  {
    id: CONTROL, type: 'control', label: 'Level', description: 'The level.', parent: PANEL,
    actions: ['highlight', 'clear_highlight'], relatedParameters: ['output.gain'], tags: ['level'],
  },
];

function schemaOf(elements: readonly PresentationElement[] = ELEMENTS): PresentationSchemaDocument {
  return {
    apiVersion: { major: 1, minor: 0 },
    pluginId: 'fixture',
    schemaRevision: 3,
    schemaGeneration: 1,
    elements,
    actionTypes: ['select', 'expand', 'collapse', 'highlight', 'clear_highlight'],
    capabilities: ['tab_selection', 'panel_expansion', 'highlighting', 'state_inspection'],
    highlightStyles: ['demo_focus'],
  };
}

/** The schema with members of the element `id` replaced. */
function withElement(id: string, change: Partial<PresentationElement>): PresentationSchemaDocument {
  return schemaOf(ELEMENTS.map((e) => (e.id === id ? { ...e, ...change } : e)));
}

interface PluginScript extends FakePresentationOptions {
  /** The capabilities name this plugin in place of the schema's. */
  readonly capabilitiesPluginId?: string;
}

/** One spawned fake host: its requests by name, and what the plugin answered to each `presentation.*` one. */
interface Session { readonly methods: () => string[]; readonly answers: ReadonlyMap<string, unknown> }

interface Setup {
  readonly cwd: string;
  readonly env: NodeJS.ProcessEnv;
  readonly projectDir: string;
  readonly args: readonly string[];
}

interface Run {
  readonly code: ExitCode;
  readonly stdout: string;
  readonly stderr: string;
  readonly sessions: readonly Session[];
}

/** The scripted plugin as the fake host's hook; `answers` gets every response document it gave. */
function pluginHook(plugin: PluginScript, answers: Map<string, unknown>) {
  const scripted = new FakePresentation(plugin, { clock: systemClock, sample: () => null, notify: () => undefined });
  return async (method: string, params: unknown): Promise<FakePresentationAnswer> => {
    const answer = await scripted.handle(method, params);
    if (answer === 'none' || 'error' in answer) return answer;
    const result = structuredClone(answer.result) as { response?: { pluginId?: string } };
    if (method === 'presentation.getCapabilities' && result.response !== undefined
      && plugin.capabilitiesPluginId !== undefined) {
      result.response.pluginId = plugin.capabilitiesPluginId;
    }
    answers.set(method, result.response);
    return { result };
  };
}

describe('krate-demo metadata: the presentation schema (FR-018 to FR-020, SC-009)', () => {
  const temp = useTempDir('krate-demo-p12-metadata-presentation-');
  let workDirs: string[] = [];

  beforeEach(() => {
    vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'setInterval', 'clearInterval', 'performance'] });
    workDirs = [];
  });

  afterEach(() => {
    vi.useRealTimers();
    for (const dir of workDirs) fs.rmSync(dir, { recursive: true, force: true });
  });

  async function setup(): Promise<Setup> {
    const root = temp.path;
    const env = withEnv(process.env, stubVst3Roots(root).overrides);
    const cwd = path.join(root, 'cwd');
    fs.mkdirSync(cwd);
    const hostExe = path.join(cwd, 'host.exe');
    fs.writeFileSync(hostExe, 'stand-in bytes: the launcher is a fake\n');
    const bundle = path.join(root, 'build', 'Fake.vst3');
    fs.mkdirSync(bundle, { recursive: true });
    fs.writeFileSync(path.join(bundle, 'module.bin'), 'stand-in module bytes\n');
    const sidecar = path.join(root, 'plugin', 'demo', 'metadata.json');
    writeJsonFile(sidecar, fixtureSidecar());
    fs.mkdirSync(path.join(path.dirname(sidecar), fixtureSidecar().presetRoot));
    const projectDir = path.join(root, 'project');
    await createProject(projectDir, bundle, { env });
    return { cwd, env, projectDir, args: [projectDir, '--host', hostExe, '--sidecar', sidecar] };
  }

  /** Runs the command; without `plugin` the plugin has no Presentation API. */
  async function run(s: Setup, plugin?: PluginScript, rung: 1 | 2 = 2): Promise<Run> {
    const sessions: Session[] = [];
    const fake = fakeLauncher(() => {
      const answers = new Map<string, unknown>();
      const core = new FakeHostCore({
        dump: fixtureDump(), rung, ...(plugin === undefined ? {} : { onPresentation: pluginHook(plugin, answers) }),
      });
      core.on('plugin.load', (_params, id) => {
        core.reply(id, {
          classInfo: CLASS_INFO,
          parameterCount: 2,
          tailSamples: '0',
          latencySamples: 0,
          buses: { audioInputs: [], audioOutputs: [{ name: 'Output', channels: 2 }], eventInputs: 1 },
          setupCalls: [{ call: 'initialize', result: 0, resultName: 'kResultOk', thread: 'ui' }],
        });
      });
      sessions.push({ methods: () => core.received.map((r) => r.method), answers });
      return core;
    });
    const out: string[] = [];
    const err: string[] = [];
    const io = { cwd: s.cwd, env: s.env, stdout: (t: string) => out.push(t), stderr: (t: string) => err.push(t) };
    const code = await metadataCommand(s.args, io, { launcher: fake.launcher, clock: systemClock });
    const stdout = out.join('');
    const stderr = err.join('');
    const workDir = /^work directory: (.+)$/m.exec(`${stdout}${stderr}`)?.[1];
    if (workDir !== undefined) workDirs.push(workDir);
    return { code, stdout, stderr, sessions };
  }

  async function runOk(s: Setup, plugin: PluginScript): Promise<Run> {
    const result = await run(s, plugin);
    expect(result.stderr).toBe('');
    expect(result.code).toBe(0);
    return result;
  }

  /** The run is refused and changed no path, size, time or hash of the project; gives its stderr. */
  async function refusal(s: Setup, plugin: PluginScript | undefined, rung?: 1 | 2): Promise<string> {
    const before = listTree(s.projectDir);
    const { code, stdout, stderr } = await run(s, plugin, rung);
    expect(code).toBe(1);
    expect(stdout).toBe('');
    expect(listTree(s.projectDir)).toEqual(before);
    return stderr;
  }

  const snapshotText = (s: Setup): string => fs.readFileSync(path.join(s.projectDir, ...SNAPSHOT_FILE), 'utf8');
  const snapshotOf = (s: Setup): Record<string, unknown> => JSON.parse(snapshotText(s)) as Record<string, unknown>;
  const presentationCalls = (session: Session | undefined): string[] | undefined =>
    session?.methods().filter((m) => m.startsWith('presentation.'));

  it('stores both answers unchanged, asks for them in the dump session only, and opens no editor', async () => {
    const s = await setup();
    const { stdout, sessions } = await runOk(s, { schema: schemaOf(), maxHighlights: 5 });

    expect(sessions).toHaveLength(2);
    const [dump, sampling] = sessions;
    const capabilities = dump?.answers.get('presentation.getCapabilities');
    expect(capabilities).toMatchObject({ pluginId: 'fixture', maxHighlights: 5 });
    // The comparison covers the order of the elements too: it is the plugin's.
    expect(snapshotOf(s).presentation).toStrictEqual({ capabilities, schema: schemaOf() });

    expect(presentationCalls(dump)).toEqual(['presentation.getCapabilities', 'presentation.getSchema']);
    expect(presentationCalls(sampling)).toEqual([]);
    expect(sessions.flatMap((x) => x.methods()).filter((m) => m.startsWith('editor.'))).toEqual([]);
    expect(stdout).not.toContain('Presentation API');
  });

  it('two generations are byte-equal, and the second reports no change', async () => {
    const s = await setup();
    await runOk(s, { schema: schemaOf() });
    const first = snapshotText(s);
    const { stdout } = await runOk(s, { schema: schemaOf() });

    expect(snapshotText(s)).toBe(first);
    expect(stdout.split('\n')).toContain('no change');
  });

  it.each(['no_interface', 'unsupported_api_version'] as const)(
    'without the API (%s) the snapshot has every other member, byte for byte, and one line says so',
    async (unsupported) => {
      const s = await setup();
      const { stdout, sessions } = await runOk(s, { schema: schemaOf(), unsupported });
      const without = snapshotText(s);

      expect(stdout.split('\n').filter((l) => l === NO_SCHEMA_LINE)).toHaveLength(1);
      expect(sessions.map(presentationCalls)).toEqual([['presentation.getCapabilities'], []]);
      // The members a snapshot had before Phase 12 and Phase 25's `midi`, and below: the API changes nothing in them.
      expect(Object.keys(snapshotOf(s))).toEqual(
        ['adapter', 'authoring', 'build', 'generatedBy', 'midi', 'patterns', 'plugin', 'schemaVersion', 'sources'],
      );
      await runOk(s, { schema: schemaOf() });
      const { presentation, ...rest } = snapshotOf(s);
      expect(presentation).toBeDefined();
      expect(`${canonicalJson(rest)}\n`).toBe(without);
    },
  );

  // FR-019. `names`: the element, or the two plugins when the defect is of no element.
  const DEFECTS: readonly { readonly defect: string; readonly plugin: PluginScript; readonly names: readonly string[] }[] = [
    { defect: 'another plugin', plugin: { schema: { ...schemaOf(), pluginId: 'other_synth' } }, names: ['other_synth', 'fixture'] },
    {
      defect: 'two answers that name different plugins',
      plugin: { schema: schemaOf(), capabilitiesPluginId: 'other_synth' },
      names: ['other_synth', 'fixture'],
    },
    {
      defect: 'an ID used twice',
      plugin: { schema: schemaOf([...ELEMENTS, { id: CONTROL, type: 'region', label: 'Twin', actions: [] }]) },
      names: [CONTROL],
    },
    { defect: 'a tab group without a default', plugin: { schema: withElement(FIRST_TAB, { default: {} }) }, names: [SECOND_TAB] },
    {
      defect: 'a tab group with two defaults',
      plugin: { schema: withElement(SECOND_TAB, { default: { selected: true } }) },
      names: [SECOND_TAB, FIRST_TAB],
    },
    { defect: 'a missing parent', plugin: { schema: withElement(CONTROL, { parent: 'first.gone' }) }, names: [CONTROL, 'first.gone'] },
    { defect: 'a cycle of parents', plugin: { schema: withElement(PANEL, { parent: CONTROL }) }, names: [PANEL, CONTROL] },
    {
      defect: 'an unknown related parameter',
      plugin: { schema: withElement(CONTROL, { relatedParameters: ['gain'] }) },
      names: [CONTROL, '"gain"'],
    },
  ];

  it.each(DEFECTS)('refuses $defect, naming it, and writes nothing', async ({ plugin, names }) => {
    const s = await setup();
    // Over an existing snapshot, which a refusal that wrote would replace.
    await runOk(s, { schema: schemaOf() });
    const stderr = await refusal(s, plugin);

    expect(stderr.startsWith('krate-demo metadata: presentation_schema_invalid: ')).toBe(true);
    for (const name of names) expect(stderr).toContain(name);
  });

  it('gives each problem its own line; a refused first generation writes nothing either', async () => {
    const s = await setup();
    const schema = schemaOf([
      ...ELEMENTS,
      { id: 'first.lost_control', type: 'control', label: 'Lost', parent: 'first.gone', actions: [] },
      { id: 'first.other_control', type: 'control', label: 'Other', actions: [], relatedParameters: ['gain'] },
    ]);
    const lines = (await refusal(s, { schema })).split('\n');

    const about = (id: string): number[] => lines.flatMap((l, i) => (l.includes(id) ? [i] : []));
    expect(about('first.lost_control')).toHaveLength(1);
    expect(about('first.other_control')).toHaveLength(1);
    expect(about('first.lost_control')).not.toEqual(about('first.other_control'));
  });

  // Phase 18 FR-011, SC-004 (specs/krate-demo-phase18/tasks.md T020).
  describe("the sidecar's covered elements (Phase 18 FR-011, SC-004)", () => {
    type Covered = NonNullable<ReturnType<typeof fixtureSidecar>['coveredElements']>;

    const OTHER_PANEL = 'second.other_panel';
    const KNOB = 'second.depth_control';
    const COVER_ELEMENTS: readonly PresentationElement[] = [
      ...ELEMENTS,
      { id: OTHER_PANEL, type: 'panel', label: 'Other', parent: SECOND_TAB, actions: ['expand', 'collapse'] },
      { id: KNOB, type: 'control', label: 'Depth', parent: SECOND_TAB, actions: ['highlight'] },
    ];

    /** Rewrites the sidecar with `coveredElements`; gives its path. */
    function cover(s: Setup, coveredElements: Covered): string {
      const file = s.args.at(-1);
      if (file === undefined) throw new Error('setup() gives the sidecar last');
      writeJsonFile(file, { ...fixtureSidecar(), coveredElements });
      return file;
    }

    it('a relation that fits the schema is stored in the authoring view, sorted by panel', async () => {
      const s = await setup();
      cover(s, [{ panelId: OTHER_PANEL, elementIds: [CONTROL] }, { panelId: PANEL, elementIds: [KNOB] }]);
      const { stdout } = await runOk(s, { schema: schemaOf(COVER_ELEMENTS) });

      expect(snapshotOf(s).authoring).toMatchObject({
        coveredElements: [{ panelId: PANEL, elementIds: [KNOB] }, { panelId: OTHER_PANEL, elementIds: [CONTROL] }],
      });
      expect(stdout).not.toContain('coveredElements');
    });

    it.each<{ readonly defect: string; readonly covered: Covered; readonly names: string }>([
      {
        defect: 'an identifier that is not in the schema', covered: [{ panelId: PANEL, elementIds: ['second.gone'] }],
        names: 'second.gone',
      },
      { defect: 'an element twice for one panel', covered: [{ panelId: PANEL, elementIds: [KNOB, KNOB] }], names: KNOB },
      {
        defect: 'two entries for one panel',
        covered: [{ panelId: PANEL, elementIds: [KNOB] }, { panelId: PANEL, elementIds: [SECOND_TAB] }], names: PANEL,
      },
      { defect: 'a panel that cannot be expanded', covered: [{ panelId: SECOND_TAB, elementIds: [CONTROL] }], names: SECOND_TAB },
      { defect: 'the panel itself', covered: [{ panelId: PANEL, elementIds: [PANEL] }], names: PANEL },
      { defect: 'an element inside the panel', covered: [{ panelId: PANEL, elementIds: [CONTROL] }], names: CONTROL },
      {
        defect: 'another covering panel',
        covered: [{ panelId: PANEL, elementIds: [OTHER_PANEL] }, { panelId: OTHER_PANEL, elementIds: [FIRST_TAB] }],
        names: OTHER_PANEL,
      },
    ])('refuses $defect, naming the sidecar and the identifier, and writes no snapshot', async ({ covered, names }) => {
      const s = await setup();
      const file = cover(s, covered);
      const stderr = await refusal(s, { schema: schemaOf(COVER_ELEMENTS) });

      expect(stderr.startsWith('krate-demo metadata: sidecar_invalid: ')).toBe(true);
      expect(stderr).toContain(`${file}: coveredElements does not fit the plugin's presentation schema:\n`);
      expect(stderr).toContain(`"${names}"`);
      expect(fs.existsSync(path.join(s.projectDir, ...SNAPSHOT_FILE))).toBe(false);
    });

    it("a wrong plugin schema is refused first, without a word about the sidecar's relation", async () => {
      const s = await setup();
      cover(s, [{ panelId: PANEL, elementIds: ['second.gone'] }]);
      const stderr = await refusal(s, { schema: withElement(CONTROL, { parent: 'first.gone' }) });

      expect(stderr.startsWith('krate-demo metadata: presentation_schema_invalid: ')).toBe(true);
      expect(stderr).toContain('first.gone');
      expect(stderr).not.toContain('second.gone');
    });

    it('a plugin without a schema: the snapshot is written without the member, whatever the relation names', async () => {
      const s = await setup();
      cover(s, [{ panelId: PANEL, elementIds: ['second.gone'] }]);
      const { stdout } = await runOk(s, { schema: schemaOf(), unsupported: 'no_interface' });

      expect(snapshotOf(s).authoring).not.toHaveProperty('coveredElements');
      expect(stdout.split('\n')).toContain('coveredElements left out: the plugin has no presentation schema');
    });
  });

  // The host connection checks every message against the same contract schema, so it is the first to refuse these.
  it.each([
    { defect: 'an empty label', edit: { label: '' }, at: '/elements/3/label' },
    { defect: 'an unknown type', edit: { type: 'knob' }, at: '/elements/3/type' },
    { defect: 'a member the contract does not have', edit: { x: 12 }, at: '/elements/3' },
  ])('refuses an element that breaks the contract schema ($defect), naming it, and writes nothing', async ({ edit, at }) => {
    const s = await setup();
    await runOk(s, { schema: schemaOf() });
    const stderr = await refusal(s, { schema: withElement(CONTROL, edit as Partial<PresentationElement>) });

    expect(stderr.startsWith('krate-demo metadata: presentation_schema_invalid: ')).toBe(true);
    expect(stderr).toContain(`element "${CONTROL}"`);
    expect(stderr).toContain(`"${at}"`);
  });

  it('a schema that breaks the contract schema outside its elements is refused too, naming the place', async () => {
    const s = await setup();
    const stderr = await refusal(s, { schema: { ...schemaOf(), schemaRevision: -1 } });

    expect(stderr.startsWith('krate-demo metadata: presentation_schema_invalid: ')).toBe(true);
    expect(stderr).toContain('"/schemaRevision"');
  });

  it('capabilities that break the contract schema end as every bad host message does', async () => {
    const s = await setup();
    const stderr = await refusal(s, { schema: schemaOf(), capabilitiesPluginId: '' });

    expect(stderr.startsWith('krate-demo metadata: host_protocol_violation: ')).toBe(true);
    expect(stderr).toContain('/result/response');
  });

  const shuttingDown: ContractError = { code: 'action_execution_failed', message: 'the provider is shutting down' };
  it.each([
    { method: 'presentation.getCapabilities', what: 'a contract error', script: { refuse: shuttingDown } },
    { method: 'presentation.getSchema', what: 'a contract error', script: { refuse: shuttingDown } },
    { method: 'presentation.getCapabilities', what: 'no document', script: { transportFails: true } },
    { method: 'presentation.getSchema', what: 'no document', script: { transportFails: true } },
  ])('$method answered with $what ends the command and writes nothing', async ({ method, script }) => {
    const s = await setup();
    const stderr = await refusal(s, {
      schema: schemaOf(), script: (call) => (call.method === method ? script : undefined),
    });

    expect(stderr.startsWith('krate-demo metadata: presentation_transport_failed: ')).toBe(true);
    if (script.refuse !== undefined) expect(stderr).toContain('action_execution_failed: the provider is shutting down');
  });

  it('a host built before Phase 12 cannot tell whether the plugin has the API: refused, naming its version', async () => {
    const s = await setup();
    const stderr = await refusal(s, undefined, 1);

    expect(stderr).toMatch(/^krate-demo metadata: unsupported: .*demo host \S+ has no presentation\.getCapabilities/);
  });

  it('the change report names the added, the removed and the relabelled element by ID (FR-020)', async () => {
    const s = await setup();
    await runOk(s, { schema: schemaOf() });
    const added: PresentationElement = { id: 'second.new_region', type: 'region', label: 'New', parent: SECOND_TAB, actions: [] };
    const kept = withElement(PANEL, { label: 'Output level' }).elements.filter((e) => e.id !== CONTROL);
    const { stdout } = await runOk(s, { schema: schemaOf([...kept, added]) });

    expect(stdout.split('\n').filter((l) => l.startsWith('element '))).toEqual([
      `element removed: ${CONTROL}`,
      `element renamed: ${PANEL}: label "Level" -> "Output level"`,
      'element added: second.new_region',
    ]);
  });
});
