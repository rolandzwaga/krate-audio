// SC-031 (semantic API only), read as plan D-3 rules it (binding): VST IDs carry the branded `VstParamId`; no operation
// of `PluginControl`, `PresentationAdapter` or `HostAdapter` except `listParameters` and `pluginMidi`
// (specs/krate-demo-phase25/plan.md section 3.8) takes or returns it; `ParameterIdMap`, `ParameterDumpEntry` and
// `PluginMidi` are the only exported types with a `VstParamId` member; `protocol.ts` and `transitions.ts` are
// internal and not re-exported by index.ts (spec B-1) (specs/krate-demo-phase5/spec.md FR-101, SC-031; plan.md section 7.3 row "SC-031" and section
// 13 D-3; tasks.md T039). The `expectTypeOf` lines are checked by `npm run typecheck` (tsc reads tests/); the source
// scan and the unknown-ID case run under vitest.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import ts from 'typescript';
import { afterEach, beforeEach, describe, expect, expectTypeOf, it, vi } from 'vitest';

import { openHostSession } from '../../src/host/index.ts';
import type { CapabilitiesAnswer, HostAdapter, HostPresentationApi, ParameterDumpEntry, ParameterIdMap, PluginAnswer,
  PluginControl, WaitAnswer } from '../../src/host/index.ts';
import { expandMidi, isNoteEntry } from '../../src/host/midi.ts';
import type { ControllerType, MidiForm } from '../../src/host/midi.ts';
import type { ContractError, OperationRecord, PresentationCapabilities } from '../../src/host/presentation-types.ts';
import type { WireControllerEntry, WireMidiEntry, WireNoteEntry } from '../../src/host/protocol.ts';
import type { NoteRef, PluginMidi, ReleaseSummary, ReturnedController, StopSummary, VstParamId } from '../../src/host/types.ts';
import type { PresentationAdapter } from '../../src/presentation/index.ts';
import { FakeHostCore } from '../helpers/fake-host-core.ts';
import { fakeLauncher } from '../helpers/fake-host-process.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

// --- The type-level walk -------------------------------------------------------------------------------------------

/** Depth countdown, so a recursive type (TransitionForm's `together`) ends the walk. */
type Prev = [never, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9];

/** `true` (or `boolean`) where any part of `T` reachable through members, parameters, returns, arrays and promises is `VstParamId`. */
type Walk<T, D extends number> = [D] extends [never]
  ? false
  : 0 extends 1 & T
    ? false
    : T extends VstParamId
      ? true
      : T extends PromiseLike<infer U>
        ? Walk<U, Prev[D]>
        : T extends (...args: infer A) => infer R
          ? Walk<A[number], Prev[D]> | Walk<R, Prev[D]>
          : T extends readonly (infer E)[]
            ? Walk<E, Prev[D]>
            : T extends object
              ? { [K in keyof T]-?: Walk<T[K], Prev[D]> }[keyof T]
              : false;

type ContainsVstParamId<T> = true extends Walk<T, 10> ? true : false;

/** The walk's verdict for each member of `T`. */
type MemberVerdicts<T> = { [K in keyof T]-?: ContainsVstParamId<T[K]> };
type AllFalse<T> = { [K in keyof T]-?: false };

describe('SC-031 type level', () => {
  it('the walk finds a VstParamId where one is and none where none is (positive and negative controls)', () => {
    expectTypeOf<ContainsVstParamId<VstParamId>>().toEqualTypeOf<true>();
    expectTypeOf<ContainsVstParamId<(id: VstParamId) => void>>().toEqualTypeOf<true>();
    expectTypeOf<ContainsVstParamId<() => Promise<{ readonly id: VstParamId }>>>().toEqualTypeOf<true>();
    expectTypeOf<ContainsVstParamId<() => Promise<readonly { readonly x: { readonly id: VstParamId } }[]>>>().toEqualTypeOf<true>();
    expectTypeOf<ContainsVstParamId<(cb: (id: VstParamId) => void) => void>>().toEqualTypeOf<true>();
    expectTypeOf<ContainsVstParamId<ParameterIdMap>>().toEqualTypeOf<true>();
    expectTypeOf<ContainsVstParamId<ParameterDumpEntry>>().toEqualTypeOf<true>();
    expectTypeOf<ContainsVstParamId<number>>().toEqualTypeOf<false>();
    expectTypeOf<ContainsVstParamId<(id: number) => Promise<string>>>().toEqualTypeOf<false>();
    expectTypeOf<ContainsVstParamId<never>>().toEqualTypeOf<false>();
  });

  it('every ID parameter of PluginControl and PresentationAdapter is string', () => {
    expectTypeOf<PluginControl['setParameter']>().parameter(0).toEqualTypeOf<string>();
    expectTypeOf<PluginControl['getParameter']>().parameter(0).toEqualTypeOf<string>();
    expectTypeOf<PluginControl['loadPreset']>().parameter(0).toEqualTypeOf<string>();
    expectTypeOf<PluginControl['resetToKnownState']>().parameters.toEqualTypeOf<[]>();
    expectTypeOf<PresentationAdapter['openEditor']>().parameter(0).toEqualTypeOf<string>();
    expectTypeOf<PresentationAdapter['setTheme']>().parameter(0).toEqualTypeOf<string>();
    expectTypeOf<HostAdapter>().toExtend<PluginControl>();
  });

  it('no PluginControl or PresentationAdapter member takes or returns a VstParamId', () => {
    expectTypeOf<MemberVerdicts<PluginControl>>().toEqualTypeOf<AllFalse<PluginControl>>();
    expectTypeOf<MemberVerdicts<PresentationAdapter>>().toEqualTypeOf<AllFalse<PresentationAdapter>>();
  });

  it('no HostAdapter member takes or returns a VstParamId except listParameters (D-3) and pluginMidi', () => {
    expectTypeOf<MemberVerdicts<HostAdapter>>().toEqualTypeOf<{
      [K in keyof HostAdapter]-?: K extends 'listParameters' | 'pluginMidi' ? true : false;
    }>();
    expectTypeOf<MemberVerdicts<HostPresentationApi>>().toEqualTypeOf<AllFalse<HostPresentationApi>>();
  });

  it('the Presentation API port (krate-demo-phase12 plan section 3.5, FR-014)', () => {
    expectTypeOf<HostAdapter['presentationApi']>().toEqualTypeOf<HostPresentationApi>();
    expectTypeOf<keyof HostPresentationApi>().toEqualTypeOf<
      'rung' | 'hostVersion' | 'getSchema' | 'getState' | 'getCapabilities' | 'performAction' | 'setState'
      | 'waitForOperation' | 'clearAllHighlights' | 'resetState'
    >();
    expectTypeOf<HostPresentationApi['rung']>().toEqualTypeOf<1 | 2>();
    expectTypeOf<HostPresentationApi['waitForOperation']>().parameters.toEqualTypeOf<
      [operationId: number, timeoutMs: number]
    >();
    expectTypeOf<PluginAnswer<string>>().toEqualTypeOf<
      { readonly ok: true; readonly value: string } | { readonly ok: false; readonly error: ContractError }
    >();
    expectTypeOf<CapabilitiesAnswer>().toEqualTypeOf<
      | { readonly supported: true; readonly capabilities: PresentationCapabilities }
      | { readonly supported: false; readonly reason: 'no_interface' | 'unsupported_api_version' }
    >();
    expectTypeOf<WaitAnswer>().toEqualTypeOf<
      | { readonly outcome: 'ended' | 'timed_out'; readonly record: OperationRecord }
      | { readonly outcome: 'refused'; readonly error: ContractError }
    >();
  });

  it('the controllers, the programs and what a panic returns (krate-demo-phase25 plan sections 3.7, 3.8)', () => {
    expectTypeOf<HostAdapter['panic']>().toEqualTypeOf<() => Promise<ReleaseSummary>>();
    expectTypeOf<HostAdapter['pluginMidi']>().toEqualTypeOf<() => Promise<PluginMidi | undefined>>();
    expectTypeOf<HostAdapter['setProgram']>().toEqualTypeOf<(channel: number, program: number) => Promise<void>>();
    expectTypeOf<ReleaseSummary>().toEqualTypeOf<{
      readonly notes: readonly NoteRef[]; readonly controllers: readonly ReturnedController[];
    }>();
    expectTypeOf<StopSummary['returnedControllers']>().toEqualTypeOf<readonly ReturnedController[]>();
    expectTypeOf<ReturnedController>().toEqualTypeOf<
      | { readonly type: ControllerType; readonly controller?: number; readonly value: number }
      | { readonly type: 'unmapped' }
    >();
    expectTypeOf<ContainsVstParamId<ReleaseSummary>>().toEqualTypeOf<false>();
    expectTypeOf<ControllerType>().toEqualTypeOf<'controlChange' | 'pitchBend' | 'channelPressure'>();
    expectTypeOf<MidiForm['kind']>().toEqualTypeOf<'note' | 'chord' | 'sequence' | 'wait' | 'control' | 'program'>();
    expectTypeOf<WireMidiEntry>().toEqualTypeOf<WireNoteEntry | WireControllerEntry>();
    expectTypeOf(expandMidi).toEqualTypeOf<
      (forms: readonly MidiForm[], options: { readonly sampleRate: number; readonly blockSize?: number }) =>
      readonly WireMidiEntry[]
    >();
  });
});

describe('krate-demo-phase25: isNoteEntry', () => {
  it('keeps the note-ons and note-offs and no controller or program entry', () => {
    const entries: readonly WireMidiEntry[] = [
      { sample: 0, kind: 'noteOn', channel: 0, note: 60, velocity: 100 },
      { sample: 1, kind: 'controlChange', channel: 0, controller: 64, value: 127 },
      { sample: 2, kind: 'pitchBend', channel: 0, value: 8192 },
      { sample: 3, kind: 'channelPressure', channel: 0, value: 1 },
      { sample: 4, kind: 'programChange', channel: 0, program: 2 },
      { sample: 5, kind: 'noteOff', channel: 0, note: 60 },
    ];
    expect(entries.filter(isNoteEntry).map((e) => e.sample)).toEqual([0, 5]);
  });
});

// --- The source scan -----------------------------------------------------------------------------------------------

const SRC_DIR = fileURLToPath(new URL('../../src', import.meta.url));
const SCANNED_DIRS = ['host', 'presentation'] as const;

function isExported(statement: ts.Statement): boolean {
  if (ts.isExportDeclaration(statement) || ts.isExportAssignment(statement)) return true;
  const modifiers = ts.canHaveModifiers(statement) ? ts.getModifiers(statement) : undefined;
  return modifiers?.some((m) => m.kind === ts.SyntaxKind.ExportKeyword) ?? false;
}

/** The declared name node of an exported statement (skipped by the walk, so `type VstParamId = ...` is no hit). */
function nameNode(statement: ts.Statement): ts.Node | undefined {
  if (
    ts.isInterfaceDeclaration(statement) ||
    ts.isTypeAliasDeclaration(statement) ||
    ts.isClassDeclaration(statement) ||
    ts.isFunctionDeclaration(statement)
  ) {
    return statement.name;
  }
  return undefined;
}

function label(statement: ts.Statement, sourceFile: ts.SourceFile): string {
  const name = nameNode(statement);
  if (name !== undefined) return name.getText(sourceFile);
  if (ts.isVariableStatement(statement)) {
    return statement.declarationList.declarations.map((d) => d.name.getText(sourceFile)).join(',');
  }
  return statement.getText(sourceFile).replace(/\s+/g, ' ');
}

/** True when an identifier `VstParamId` occurs in the statement's syntax (comments are trivia, never visited). */
function mentionsVstParamId(statement: ts.Statement): boolean {
  const skip = nameNode(statement);
  let found = false;
  const visit = (node: ts.Node): void => {
    if (found || node === skip) return;
    if (ts.isIdentifier(node) && node.text === 'VstParamId') {
      found = true;
      return;
    }
    ts.forEachChild(node, visit);
  };
  ts.forEachChild(statement, visit);
  return found;
}

interface ScannedFile {
  readonly rel: string; // e.g. 'host/types.ts'
  readonly sourceFile: ts.SourceFile;
}

function scannedFiles(): readonly ScannedFile[] {
  const files: ScannedFile[] = [];
  for (const dir of SCANNED_DIRS) {
    for (const entry of fs.readdirSync(path.join(SRC_DIR, dir), { withFileTypes: true })) {
      if (!entry.isFile() || !entry.name.endsWith('.ts')) continue;
      const full = path.join(SRC_DIR, dir, entry.name);
      const text = fs.readFileSync(full, 'utf8');
      files.push({ rel: `${dir}/${entry.name}`, sourceFile: ts.createSourceFile(full, text, ts.ScriptTarget.Latest, true) });
    }
  }
  return files;
}

// Internal modules (D-3; spec B-1, user ruling 2026-12-17): `ExpandContext.resolve` in transitions.ts returns a VstParamId.
const INTERNAL_MODULES: readonly string[] = ['host/protocol.ts', 'host/transitions.ts'];

describe('SC-031 source scan of the exports of src/host/*.ts and src/presentation/*.ts', () => {
  it('scans the files the phase wrote (the scan is not vacuous)', () => {
    const rels = scannedFiles().map((f) => f.rel);
    for (const expected of ['host/index.ts', 'host/types.ts', 'host/protocol.ts', 'host/adapter.ts',
      'host/presentation-api.ts', 'host/presentation-types.ts', 'presentation/index.ts']) {
      expect(rels).toContain(expected);
    }
  });

  it('VstParamId occurs only in ParameterIdMap, ParameterDumpEntry, PluginMidi and the internal protocol.ts and transitions.ts', () => {
    const hits: string[] = [];
    for (const { rel, sourceFile } of scannedFiles()) {
      if (INTERNAL_MODULES.includes(rel)) continue;
      for (const statement of sourceFile.statements) {
        if (isExported(statement) && mentionsVstParamId(statement)) hits.push(`${rel} ${label(statement, sourceFile)}`);
      }
    }
    hits.sort((a, b) => a.localeCompare(b));
    expect(hits).toEqual(['host/types.ts ParameterDumpEntry', 'host/types.ts ParameterIdMap', 'host/types.ts PluginMidi']);
  });

  it('the entry modules re-export nothing of the internal protocol.ts and transitions.ts', () => {
    for (const { rel, sourceFile } of scannedFiles()) {
      if (!rel.endsWith('/index.ts')) continue;
      for (const statement of sourceFile.statements) {
        if (!ts.isExportDeclaration(statement) || statement.moduleSpecifier === undefined) continue;
        const from = statement.moduleSpecifier.getText(sourceFile).slice(1, -1);
        expect(INTERNAL_MODULES.map((m) => path.posix.basename(m)), `${rel}: ${statement.getText(sourceFile)}`).not.toContain(
          path.posix.basename(from),
        );
      }
    }
  });
});

// --- The unknown semantic ID (runtime, through the fake host) ------------------------------------------------------

const PARAMETER_MAP: ParameterIdMap = {
  entries: [
    { semanticId: 'gain', vstId: 0 as VstParamId },
    { semanticId: 'bypass', vstId: 1 as VstParamId },
  ],
};

/** A fixture-shaped dump (fixture_ids.h: kGainId = 0, kBypassId = 1), schema-valid per plugin-listParameters.schema.json. */
const FIXTURE_DUMP: readonly unknown[] = [
  {
    index: 0, id: 0, title: 'Gain', shortTitle: 'Gain', units: '', stepCount: 0, defaultNormalizedValue: 0.5,
    unitId: 0, flags: 1, canAutomate: true, isReadOnly: false, isWrapAround: false, isList: false, isHidden: false,
    isProgramChange: false, isBypass: false, value: 0.5, valueString: '0.5',
  },
  {
    index: 1, id: 1, title: 'Bypass', shortTitle: 'Bypass', units: '', stepCount: 1, defaultNormalizedValue: 0,
    unitId: 0, flags: 65537, canAutomate: true, isReadOnly: false, isWrapAround: false, isList: false, isHidden: false,
    isProgramChange: false, isBypass: true, value: 0, valueString: 'Off', valueStrings: ['Off', 'On'],
  },
];

function makeDir(dir: string): string {
  fs.mkdirSync(dir, { recursive: true });
  return dir;
}

describe('SC-031 runtime: an unknown semantic ID sends no message', () => {
  const temp = useTempDir('krate-demo-p5-');
  let close: (() => Promise<unknown>) | undefined;

  beforeEach(() => {
    vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'setInterval', 'clearInterval', 'performance'] });
  });

  afterEach(async () => {
    const end = close;
    close = undefined;
    if (end !== undefined) await end();
    vi.useRealTimers();
  });

  it('setParameter, getParameter and loadPreset reject an ID absent from the maps before sending anything', async () => {
    const stubs = stubVst3Roots(temp.path);
    const hostExe = path.join(makeDir(path.join(temp.path, 'bin')), 'krate_demo_host.exe');
    fs.writeFileSync(hostExe, 'stand-in bytes: the launcher is a fake\n');
    const presetFile = path.join(makeDir(path.join(temp.path, 'presets')), 'init.vstpreset');
    fs.writeFileSync(presetFile, 'stand-in preset bytes\n');

    const core = new FakeHostCore({ dump: FIXTURE_DUMP });
    const fake = fakeLauncher(() => core);
    core.on('host.shutdown', (_params, id) => {
      core.reply(id, { exiting: true });
      setImmediate(() => {
        const child = fake.last();
        child.closeStdout();
        child.exitWith(0, null);
      });
    });

    const host = await openHostSession({
      hostExe,
      modulePath: makeDir(path.join(temp.path, 'build', 'Fixture.vst3')),
      parameterMap: PARAMETER_MAP,
      presetMap: { entries: [{ presetId: 'init', path: presetFile }] },
      recordDir: makeDir(path.join(temp.path, 'record')),
      workDir: makeDir(path.join(temp.path, 'work')),
      launcher: fake.launcher,
      env: { ...stubs.overrides },
    });
    close = () => host.shutdown();

    const before = core.received.length;
    await expect(host.setParameter('absent', 0.5)).rejects.toMatchObject({ name_: 'UnknownParameter' });
    // A VST ID spelled as text is not a semantic ID.
    await expect(host.setParameter('0', 0.5)).rejects.toMatchObject({ name_: 'UnknownParameter' });
    await expect(host.getParameter('absent')).rejects.toMatchObject({ name_: 'UnknownParameter' });
    await expect(host.loadPreset('absent')).rejects.toMatchObject({ name_: 'UnknownPreset' });
    expect(core.received.slice(before)).toEqual([]);
    expect(fake.spawns).toHaveLength(1);
  });
});
