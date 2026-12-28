// SC-009: GUIDE.md holds the whole workflow, and what it prints is what the application and the trial use
// (specs/krate-demo-phase16/spec.md FR-009 to FR-011, FR-031, FR-032; plan sections 3.6 and 7.3; tasks.md T022). Phase 22
// adds the demo types, its own request, the update of a plugin and the publishing presets (its spec SC-001 and SC-022).

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { beforeAll, describe, expect, it } from 'vitest';

import { readRenderConfiguration } from '../../src/assembly/configuration.ts';
import * as usage from '../../src/cli/usage.ts';
import { parseCommand } from '../../src/cli/usage.ts';
import type { CommandName } from '../../src/cli/usage.ts';
import { readRunConfiguration } from '../../src/engine/run-configuration.ts';
import { DEMO_TYPES } from '../../src/validator/demo-types.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { typesInTable } from '../helpers/type-table.ts';

const REPO_ROOT = fileURLToPath(new URL('../../../../', import.meta.url));
const GUIDE_FILE = path.join(REPO_ROOT, 'apps', 'krate-demo', 'GUIDE.md');
const TRIAL_RULES = path.join(REPO_ROOT, 'specs', 'krate-demo-phase22', 'evidence', 'trial-rules.mjs');
const LANE_COMMON = path.join(REPO_ROOT, 'specs', 'krate-demo-phase16', 'evidence', 'lane-common.mjs');
const PUBLISHING_DIR = path.join(REPO_ROOT, 'apps', 'krate-demo', 'publishing');
const DEMO_FILE_SCHEMA = path.join(REPO_ROOT, 'apps', 'krate-demo', 'contracts', 'demo-file', 'demo-file.schema.json');

/** What this test reads of the trial's rules and of the lanes' helpers. */
interface TrialRules { readonly REQUEST_LINES: readonly string[]; readonly PASTE_SENTENCE: string }
interface LaneCommon { readonly seedProblem: (configuration: unknown) => string | null }
/** What it reads of a publishing preset. */
interface Preset {
  readonly id: string;
  readonly destination: string;
  readonly output: { readonly size: { readonly width: number; readonly height: number }; readonly frameRate: number };
  readonly aspectRatio: string;
  readonly targetLufs: number;
  readonly maxDurationMs: number;
}
/** What it reads of the demo-file schema: the `type` of each action. */
interface ActionSchemas { readonly $defs: Readonly<Record<string, { readonly properties?: { readonly type?: { readonly const?: string } } }>> }

/** The plan's words for each step (roadmap, workflow table), with the commands the table and DS2 give it. */
const STEPS: readonly (readonly [string, readonly CommandName[]])[] = [
  ['Select a plugin', ['init', 'metadata', 'export-pack']],
  ['Select or provide its manual', []],
  ['Choose a demonstration type and approximate duration', []],
  ['Generate a draft plan', []],
  ['Review/edit the outline, execution plan and narration', ['validate']],
  ['Validate the plan', ['validate']],
  ['Run the demonstration', ['run']],
  ['Generate or import voiceover', ['narration-script', 'import-voice']],
  ['Preview the assembled video', ['preview']],
  ['Regenerate individual sections or export the finished video', ['run', 'import-voice', 'export']],
];
const LABELS = ['**Who:**', '**Command:**', '**What you see:**', '**If it is refused:**'];

/** The rows of SC-009's table. The request, the sentence and the two examples have cases of their own as well. */
const ROWS: readonly (readonly [string, readonly string[]])[] = [
  ['Build once', ['npm ci', 'KRATE_PRESENTATION_API=ON', 'VSTWORK_COPY_TO_VST3_FOLDER=OFF', 'VSTWORK_INSTALL_PRESETS=OFF',
    'krate_demo_host', '.vst3', 'krate_demo_host.exe', 'sidecar', 'demo/metadata.json', 'Windows']],
  ['Start the application', ['krate-demo.cmd', 'PATH']],
  ['Give the pack and the manual to the LLM', ['AUTHORING.md', 'FORMAT.md', 'catalog.json', 'demo-file.schema.json',
    'examples/', 'the whole manual']],
  ['What to ask for', ['# Request', 'Video type: Approximate duration: Audience:', 'a change that a viewer can see',
    'short_feature_walkthrough', 'full_feature_walkthrough', 'feature_deep_dive', 'sound_design_tutorial', 'feature_update']],
  ['Save the answer', ['json', 'demo.json', 'without editing']],
  ['Paste a report back', ['Fix the findings in this report', 'the whole report', '200']],
  ['Read the outline and the review flags', ['outline', 'REVIEW', 'by hand', 'krate-demo validate']],
  ['Record the voice files', ['narration-script.txt', '<narration id>.wav', '.flac', '.mp3', '.m4a']],
  ['What you need', ['Node.js', 'FFmpeg', 'KRATE_DEMO_FFMPEG']],
  ['Configuration files', ['run-configuration.json', 'render-configuration.json', 'seeds', 'network']],
  ['Which plugin is loaded', ['--module', 'path']],
  ['Prepare the desktop', ['unlock', 'notifications', 'mouse']],
  ['Stop a run', ['Ctrl+C', 'abort']],
  ['Change only the narration', ['import-voice', '--confirm-text', 'export', 'needs_rerecording', 'does_not_fit']],
  ['Change one segment', ['--segment', 'export']],
  ['What the application never does', ['AI', 'speech', 'publish']],
  ['After an update of the plugin', ['Every recording is stale after a new build', 'set its `pluginVersion` to the new version',
    '`uses changes`', 'plugin-metadata.previous.json', 'changes.json']],
  ['Publish for a destination', ['`publish/<id>/`', 'video.mp4', 'subtitles.srt', 'thumbnail.jpg', 'assembly.json',
    'replaces these settings of `render-configuration.json`', 'Make the cards shorter', 'Make the file shorter',
    'Use another preset', 'You cannot choose the thumbnail', 'outside `publish/`', 'overwrites']],
];

/** FR-033's steps after an update: the commands each one shows, and texts it holds. */
const UPDATE_STEPS: readonly (readonly [readonly CommandName[], readonly string[]])[] = [
  [['metadata'], []],
  [['catalog-diff'], ['--demo', 'every demo file']],
  [['export-pack'], ['--changes-from']],
  [[], ['the new pack', 'the old `demo.json`', 'the output of `catalog-diff`']],
  [['validate'], []],
  [['run'], []],
];

interface Section { readonly heading: string; readonly body: string }
interface CodeBlock { readonly language: string; readonly text: string }

/** The sections of `level`, each up to the next heading of its level or above. A `#` in a code block is no heading. */
function sectionsOf(text: string, level: number): readonly Section[] {
  const sections: { heading: string; lines: string[] }[] = [];
  let inside = false;
  let fenced = false;
  for (const line of text.split('\n')) {
    if (line.startsWith('```')) fenced = !fenced;
    const [, marks, heading] = (fenced ? null : /^(#+) (.+)$/.exec(line)) ?? [];
    if (marks !== undefined && heading !== undefined && marks.length <= level) {
      inside = marks.length === level;
      if (inside) sections.push({ heading, lines: [] });
    } else if (inside) {
      sections.at(-1)?.lines.push(line);
    }
  }
  return sections.map(({ heading, lines }) => ({ heading, body: lines.join('\n') }));
}

const codeBlocks = (text: string): readonly CodeBlock[] =>
  [...text.matchAll(/^```(\w*)\n([\s\S]*?)^```$/gm)].map(([, language = '', body = '']) => ({ language, text: body }));

/** The arguments of each `krate-demo` line in a code block, the subcommand first, with a word for each placeholder. */
const commandsOf = (text: string): readonly (readonly string[])[] =>
  codeBlocks(text).flatMap((block) => block.text.split('\n'))
    .filter((line) => line.startsWith('krate-demo '))
    .map((line) => line.replace(/<[^<>]+>/g, 'word').split(' ').slice(1));

const oneLine = (text: string): string => text.replace(/\s+/g, ' ');

/** The rule of tools/lint-demo-plugin-names.js:31-37: the folders under plugins/ but `shared`, in any letter case. */
const PLUGIN_NAMES = fs.readdirSync(path.join(REPO_ROOT, 'plugins'), { withFileTypes: true })
  .filter((d) => d.isDirectory() && d.name.toLowerCase() !== 'shared').map((d) => d.name.toLowerCase());
const namesIn = (text: string): readonly string[] => PLUGIN_NAMES.filter((name) => text.toLowerCase().includes(name));

describe('SC-009 the user guide', () => {
  const temp = useTempDir('krate-demo-p16-');
  let guide: string;
  let rules: TrialRules;
  let lanes: LaneCommon;

  beforeAll(async () => {
    const load = (file: string): Promise<unknown> => import(pathToFileURL(file).href);
    rules = (await load(TRIAL_RULES)) as TrialRules;
    lanes = (await load(LANE_COMMON)) as LaneCommon;
    guide = fs.readFileSync(GUIDE_FILE, 'utf8').replaceAll('\r\n', '\n');
  });

  const sectionOf = (heading: string): string => {
    const found = sectionsOf(guide, 2).filter((s) => s.heading === heading);
    expect(found, `sections "${heading}"`).toHaveLength(1);
    return found[0]?.body ?? '';
  };

  it('ten steps in order', () => {
    const steps = sectionsOf(guide, 3).filter((s) => s.heading.startsWith('Step '));
    expect(steps.map((s) => s.heading)).toEqual(STEPS.map(([words], i) => `Step ${String(i + 1)}: ${words}`));
    for (const [i, { heading, body }] of steps.entries()) {
      const parts = body.split(/^(\*\*[^*\n]+:\*\*)/m);
      expect(parts.filter((_, k) => k % 2 === 1), heading).toEqual(LABELS);
      for (const [k, label] of LABELS.entries()) {
        const text = (parts[2 * k + 2] ?? '').trim();
        expect(text, `${heading} ${label}`).not.toBe('');
        if (label !== '**Command:**') expect(text.toLowerCase(), `${heading} ${label}`).not.toMatch(/^none\.?$/);
        else if (STEPS[i]?.[1].length === 0) expect(text, `${heading} ${label}`).toBe('none');
      }
      expect(commandsOf(body).map(([sub]) => sub), heading).toEqual(STEPS[i]?.[1]);
    }
  });

  it('every command parses', () => {
    const commands = commandsOf(guide);
    // Equal sets, because parseCommand takes a name it does not know for `init`.
    expect(new Set(commands.map(([sub]) => sub))).toEqual(new Set([...STEPS.flatMap(([, subs]) => subs), 'status', 'catalog-diff']));
    for (const [sub, ...args] of commands) {
      expect(() => parseCommand(sub as CommandName, args), [sub, ...args].join(' ')).not.toThrow();
    }
  });

  it('the fixed texts', () => {
    const texts = (heading: string): readonly string[] => codeBlocks(sectionOf(heading)).map((b) => b.text);
    expect(texts('What to ask for')).toEqual([`${rules.REQUEST_LINES.join('\n')}\n`]);
    expect(texts('Paste a report back')).toEqual([`${rules.PASTE_SENTENCE}\n`]);
  });

  it('the request asks for nothing that only some types need', () => {
    const { $defs } = JSON.parse(fs.readFileSync(DEMO_FILE_SCHEMA, 'utf8')) as ActionSchemas;
    const actionTypes = Object.values($defs).flatMap((d) => d.properties?.type?.const ?? []);
    expect(actionTypes).toContain('set_parameter');
    const words = [...new Set([...actionTypes, 'page', 'control', 'parameter', 'preset'])];
    const named = (text: string): readonly string[] => words.filter((word) => new RegExp(`\\b${word}`, 'i').test(text));
    const request = rules.REQUEST_LINES.join('\n');
    expect(named(request)).toEqual([]);
    for (const word of words) expect(named(`${request}\n- One ${word}.`)).toContain(word); // the positive control
  });

  it('the eight types, without a length', () => {
    const heading = `Step 3: ${STEPS[2]?.[0] ?? ''}`;
    expect(typesInTable(guide, heading)).toEqual(DEMO_TYPES);
    const planted = guide.replace(/^(\| `promotional_clip` \| .*) \|$/m, '$1 At most 60 seconds. |');
    expect(planted).not.toBe(guide);
    expect(() => typesInTable(planted, heading)).toThrow(/promotional_clip names a length/);
  });

  it('the publishing presets', () => {
    const presets = fs.readdirSync(PUBLISHING_DIR).filter((name) => name.endsWith('.json'))
      .map((name) => JSON.parse(fs.readFileSync(path.join(PUBLISHING_DIR, name), 'utf8')) as Preset);
    expect(presets.length).toBeGreaterThan(0);
    const body = sectionOf('Publish for a destination');
    const [header, , ...rows] = body.split('\n').filter((line) => line.startsWith('|'));
    expect(header).toBe('| Preset | Destination | Size | Shape | Frames per second | Loudness | Longest video |');
    const row = (p: Preset): string => `| ${[
      `\`${p.id}\``, p.destination, `${String(p.output.size.width)} x ${String(p.output.size.height)}`, p.aspectRatio,
      String(p.output.frameRate), `${String(p.targetLufs)} LUFS`, `${String(p.maxDurationMs / 60_000)} min`,
    ].join(' | ')} |`;
    expect([...rows].sort()).toEqual(presets.map(row).sort());
    expect(codeBlocks(body).map((b) => b.text)).toEqual(['krate-demo export <projectDir> --preset <id>\n']);
  });

  it('the steps after an update, in order', () => {
    const steps = sectionOf('After an update of the plugin').split(/^(?=\d+\. )/m).slice(1);
    expect(steps.map((step) => Number.parseInt(step, 10))).toEqual(UPDATE_STEPS.map((_, i) => i + 1));
    for (const [i, [commands, texts]] of UPDATE_STEPS.entries()) {
      const step = steps[i] ?? '';
      expect(commandsOf(step).map(([sub]) => sub), `step ${String(i + 1)}`).toEqual(commands);
      for (const text of texts) expect(oneLine(step), `step ${String(i + 1)}`).toContain(text);
    }
  });

  it('every usage line, as the code prints it', () => {
    const blocks = codeBlocks(sectionOf('All commands'));
    expect(blocks).toHaveLength(1);
    const listed = (blocks[0]?.text ?? '').split(/^(?=Usage: )/m).map((text) => text.trimEnd());
    const printed = Object.entries(usage).flatMap(([name, value]) => (name.endsWith('_USAGE') ? [String(value)] : []));
    expect(printed).toContain(usage.CATALOG_DIFF_USAGE);
    expect(listed.sort()).toEqual(printed.sort());
  });

  it('both example configurations', async () => {
    const [run, render, ...others] = codeBlocks(sectionOf('Configuration files')).filter((b) => b.language === 'json');
    if (run === undefined || render === undefined) throw new Error('the guide has no two examples');
    expect(others).toEqual([]);
    fs.writeFileSync(path.join(temp.path, 'run-configuration.json'), run.text);
    fs.writeFileSync(path.join(temp.path, 'render-configuration.json'), render.text);

    const runRead = await readRunConfiguration(temp.path);
    expect(runRead).toMatchObject({ ok: true, configuration: JSON.parse(run.text) as object });
    expect(lanes.seedProblem(JSON.parse(run.text))).toBeNull();
    expect(await readRenderConfiguration(temp.path)).toEqual({ ok: true, configuration: JSON.parse(render.text) as object });
  });

  it.each(ROWS)('section "%s"', (heading, texts) => {
    const body = oneLine(sectionOf(heading));
    for (const text of texts) expect(body).toContain(text);
  });

  it('no plugin name', () => {
    expect(PLUGIN_NAMES.length).toBeGreaterThan(0);
    expect(namesIn(guide)).toEqual([]);
    const [name = ''] = PLUGIN_NAMES;
    expect(namesIn(`${guide}\nLoad ${name.toUpperCase()}.vst3.\n`)).toContain(name); // the positive control
  });
});
