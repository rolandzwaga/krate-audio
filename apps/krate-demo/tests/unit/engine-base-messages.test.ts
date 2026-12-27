// SC-007 "messages without an area shot" (specs/krate-demo-phase23/tasks.md T012; plan section 7.1): a whole run of
// Profundum's presentation walkthrough on the fake engine host sends the messages that it sent at the phase base of
// Phase 23, before the engine measured anything. tests/fixtures/engine/phase23-base-messages.json holds them.
//
// The list was written once, by specs/krate-demo-phase23/evidence/write-base-messages.mjs, with the code of the phase
// base: it sets KRATE_DEMO_WRITE_BASE_MESSAGES to the file, and the first case writes the list before it compares it.
// It is never written again to make the test pass: a difference means that a run without an area shot has changed.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

import { afterEach, describe, expect, it } from 'vitest';

import { createExecutionEngine } from '../../src/engine/index.ts';
import { systemClock } from '../../src/host/clock.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import { DEMO_FILES_DIR } from '../helpers/demo-files.ts';
import { buildEngineProject } from '../helpers/engine-project.ts';
import { driveEngine, settleEngine, TEST_RUN_CONFIGURATION, useEngineHarness } from '../helpers/engine-run-context.ts';
import { fakeEngineHost } from '../helpers/fake-engine-host.ts';
import type { FakeEngineHost } from '../helpers/fake-engine-host.ts';
import { scriptedCapture } from '../helpers/scripted-capture.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const DEMO = fileURLToPath(new URL('../../authoring/examples/profundum/walkthrough-presentation.json', import.meta.url));
const SNAPSHOT = path.join(DEMO_FILES_DIR, 'profundum', 'plugin-metadata-presentation.json');
const WRITE_TO = process.env['KRATE_DEMO_WRITE_BASE_MESSAGES'];
const STORED = WRITE_TO ?? fileURLToPath(new URL('../fixtures/engine/phase23-base-messages.json', import.meta.url));

/** The words that stand for what differs from run to run. Every attempt ID starts with the run's ID. */
const RUN_WORD = '<run>';
const FOLDER_WORD = '<folder>';

interface Message { readonly method: string; readonly params: unknown }
/** A message and how often it came in a row: the engine asks for `process.stats` some thousand times. */
interface Row extends Message { readonly times: number }

const temp = useTempDir('krate-demo-p23-base-messages-');
useEngineHarness();

let host: FakeEngineHost | undefined;
afterEach(async () => {
  for (const s of host?.sessions ?? []) if (!s.exited) s.process.exitWith(1, null);
  host = undefined;
  await settleEngine();
});

const textOf = ({ method, params }: Message): string => `${method} ${JSON.stringify(params)}`;

/** Equal neighbours as one row; `unfold` gives the same list back. */
function fold(messages: readonly Message[]): Row[] {
  const rows: Row[] = [];
  for (const message of messages) {
    const last = rows.at(-1);
    if (last !== undefined && textOf(last) === textOf(message)) rows[rows.length - 1] = { ...last, times: last.times + 1 };
    else rows.push({ method: message.method, params: message.params, times: 1 });
  }
  return rows;
}

const unfold = (rows: readonly Row[]): Message[] =>
  rows.flatMap(({ times, method, params }) => Array.from({ length: times }, () => ({ method, params })));

/** The first message that is not the stored one, or null when the lists are equal. */
function difference(stored: readonly Message[], sent: readonly Message[]): string | null {
  for (let i = 0; i < Math.max(stored.length, sent.length); i += 1) {
    const [was, is] = [stored[i], sent[i]].map((m) => (m === undefined ? '(no message)' : textOf(m).slice(0, 300)));
    const same = stored[i] !== undefined && sent[i] !== undefined && textOf(stored[i] as Message) === textOf(sent[i] as Message);
    if (!same) return `message ${String(i + 1)}\n  stored: ${String(was)}\n  sent:   ${String(is)}`;
  }
  return null;
}

const readStored = (): Row[] => (JSON.parse(fs.readFileSync(STORED, 'utf8')) as { readonly messages: Row[] }).messages;

/** One row per line, so a difference between two files can be read. */
const fileText = (rows: readonly Row[]): string =>
  `{\n"messages": [\n${rows.map((row) => JSON.stringify(row)).join(',\n')}\n]\n}\n`;

/** Every text in `value` with the run's ID and the temporary folder replaced. */
function withWords(value: unknown, runId: string): unknown {
  if (typeof value === 'string') return value.replaceAll(temp.path, FOLDER_WORD).replaceAll(runId, RUN_WORD);
  if (Array.isArray(value)) return value.map((v) => withWords(v, runId));
  if (typeof value !== 'object' || value === null) return value;
  return Object.fromEntries(Object.entries(value).map(([key, v]) => [key, withWords(v, runId)]));
}

/** Every message of a full run, in order. */
async function messagesOfRun(): Promise<Message[]> {
  const snapshot = readSnapshot(SNAPSHOT);
  const { presentation } = snapshot;
  if (presentation === undefined) throw new Error('the snapshot has no presentation schema');
  const project = await buildEngineProject(temp.path,
    { demo: fs.readFileSync(DEMO), snapshot, runConfiguration: TEST_RUN_CONFIGURATION });
  const fake = fakeEngineHost({ clock: systemClock, snapshot,
    presentation: { schema: presentation.schema, maxHighlights: presentation.capabilities.maxHighlights } });
  host = fake;
  const capture = scriptedCapture({}, { clock: systemClock });
  const engine = createExecutionEngine({ openHost: fake.openHost, createCapture: () => capture, clock: systemClock });
  const result = await driveEngine(engine.run({ projectDir: project.dir, hostExe: project.hostExe, mode: 'full',
    dryRun: false, env: project.env, commandLine: ['krate-demo', 'run', project.dir] }));
  if (result.kind !== 'ran') throw new Error(`expected a run, got ${result.kind}`);
  expect(result.record.segments.map((s) => s.outcome)).toEqual(['completed', 'completed', 'completed', 'completed']);
  expect(fake.sessions).toHaveLength(1);
  return (fake.sessions[0]?.received ?? [])
    .map(({ method, params }) => ({ method, params: withWords(params, result.record.runId) }));
}

describe('the messages of a run without an area shot', () => {
  it('every message, with its method and parameters and in order, is that of the phase base', async () => {
    const sent = await messagesOfRun();
    if (WRITE_TO !== undefined) {
      fs.mkdirSync(path.dirname(WRITE_TO), { recursive: true });
      fs.writeFileSync(WRITE_TO, fileText(fold(sent)));
    }
    expect(difference(unfold(readStored()), sent)).toBeNull();
  });

  it('it has layout actions and highlights', () => {
    const requests = readStored().flatMap(({ method, params }) =>
      (method === 'presentation.performAction' || method === 'presentation.setState'
        ? [(params as { readonly request: { readonly action?: string; readonly changes?: readonly unknown[] } }).request] : []));
    const actions = requests.flatMap((r) => r.action ?? []);
    expect(actions.filter((a) => a === 'highlight')).toHaveLength(4);
    expect(actions).toEqual(expect.arrayContaining(['clear_highlight', 'show_tooltip', 'hide_tooltip', 'open', 'close']));
    expect(requests.flatMap((r) => r.changes ?? []))
      .toContainEqual({ elementId: 'page.modulation', property: 'selected', value: true });
  });

  it('a planted swap of two messages is reported', () => {
    const stored = unfold(readStored());
    const at = stored.findIndex(({ method }) => method === 'presentation.performAction');
    const [first, second] = [stored[at], stored[at + 1]];
    if (first === undefined || second === undefined) throw new Error('no two messages to swap');
    const swapped = stored.with(at, second).with(at + 1, first);
    expect(difference(stored, stored)).toBeNull();
    expect(difference(stored, swapped)).toBe(`message ${String(at + 1)}\n  stored: ${textOf(first)}\n  sent:   ${textOf(second)}`);
    expect(difference(stored, stored.slice(0, -1))).toContain('(no message)');
  });
});
