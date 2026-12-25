// The narration script, `narration-script.txt` and `narration-script.json` (specs/krate-demo-phase14/plan.md sections
// 3.11 and 4.1; spec FR-001 to FR-006). Signatures frozen by tasks.md T002.

import * as path from 'node:path';

import { readSnapshot } from '../metadata/snapshot.ts';
import type { PronunciationEntry } from '../metadata/types.ts';
import { expectedPath } from '../project/kinds.ts';
import { thisTool, writeFileAtomic } from '../project/manifest.ts';
import type { DemoFile } from '../validator/types.ts';
import { NarrationError } from './errors.ts';
import type { NarrationProject } from './index.ts';
import type { NarrationFs } from './wav-writer.ts';

/** One entry of the script, in the demo file's segment order (FR-003). */
export interface NarrationScriptEntry {
  readonly narrationSegmentId: string;
  readonly demoSegmentId: string;
  readonly demoSegmentTitle: string;
  readonly text: string;
  readonly estimatedDurationMs: number;
  readonly pronunciationHints: Readonly<Record<string, string>>;     // {} when the entry has none
  readonly deliveryNotes: string | null;
  readonly expectedFileName: string;                                 // `<narrationSegmentId>.wav`
}

/** `urn:krate-demo:narration-script:v1` (plan section 4.1). */
export interface NarrationScript {
  readonly schemaVersion: 1;
  readonly generatedBy: { readonly name: 'krate-demo'; readonly version: string };
  readonly pluginId: string;
  readonly title: string;
  readonly acceptedExtensions: readonly ['.wav', '.flac', '.mp3', '.m4a'];
  readonly pronunciation: readonly PronunciationEntry[];             // [] when the plugin has no list
  readonly segments: readonly NarrationScriptEntry[];
}

const TEXT_FILE = 'narration-script.txt';
const JSON_FILE = 'narration-script.json';

/** Pure. `pronunciation` is the snapshot's list, undefined when it has none. */
export function buildScript(demo: DemoFile, pronunciation: readonly PronunciationEntry[] | undefined,
  versions: { readonly krateDemo: string }): NarrationScript {
  return {
    schemaVersion: 1,
    generatedBy: { name: 'krate-demo', version: versions.krateDemo },
    pluginId: demo.pluginId,
    title: demo.title,
    acceptedExtensions: ['.wav', '.flac', '.mp3', '.m4a'],
    pronunciation: pronunciation ?? [],
    segments: demo.segments.map((segment) => {
      const entry = demo.narration.find((n) => n.id === segment.narrationSegmentId);
      // The validator links every segment to its entry (DS12), so this is a defect, not a user finding.
      if (entry === undefined) throw new Error(`segment ${segment.id} has no narration entry ${segment.narrationSegmentId}`);
      return {
        narrationSegmentId: entry.id,
        demoSegmentId: segment.id,
        demoSegmentTitle: segment.title,
        text: entry.text,
        estimatedDurationMs: entry.estimatedDurationMs,
        pronunciationHints: entry.pronunciationHints ?? {},
        deliveryNotes: entry.deliveryNotes ?? null,
        expectedFileName: `${entry.id}.wav`,
      };
    }),
  };
}

/** `label: none`, or the label with `lines` below it. */
function section(label: string, lines: readonly string[]): readonly string[] {
  return lines.length === 0 ? [`${label}: none`] : [`${label}:`, ...lines];
}

function entryText(entry: NarrationScriptEntry, index: number): string {
  return [
    `[${String(index + 1)}] ${entry.narrationSegmentId}`,
    `Segment: ${entry.demoSegmentId} (${entry.demoSegmentTitle})`,
    `File: ${entry.expectedFileName}`,
    `Estimated duration: ${String(entry.estimatedDurationMs)} ms`,
    ...section('Pronunciation hints',
      Object.entries(entry.pronunciationHints).map(([term, sayAs]) => `${term} -> ${sayAs}`)),
    // The demo-file schema admits an empty note; there is nothing to print for it.
    ...section('Delivery notes', entry.deliveryNotes === null || entry.deliveryNotes === '' ? [] : [entry.deliveryNotes]),
    'Text:',
    entry.text,
  ].join('\n');
}

/** Pure. UTF-8 text with LF line ends, no date and no absolute path. */
export function renderScriptText(script: NarrationScript): string {
  const blocks = [
    [
      `Narration script: ${script.title}`,
      `Plugin: ${script.pluginId}`,
      `Accepted file formats: ${script.acceptedExtensions.join(', ')}`,
    ].join('\n'),
    ...(script.pronunciation.length === 0
      ? []
      : [['Pronunciation:', ...script.pronunciation.map((e) => `${e.term} -> ${e.sayAs}`)].join('\n')]),
    ...script.segments.map(entryText),
  ];
  return `${blocks.join('\n\n')}\n`;
}

function writeFailed(error: unknown, what?: string): NarrationError {
  const message = error instanceof Error ? error.message : String(error);
  return new NarrationError('script_write_failed', what === undefined ? message : `${what}: ${message}`, error);
}

/** Renders both files, then writes both into `outDir`; gives their paths. */
export async function writeScript(project: NarrationProject, outDir: string,
  fs: NarrationFs): Promise<{ readonly text: string; readonly json: string }> {
  const snapshot = readSnapshot(path.join(project.pm.projectDir, ...expectedPath('plugin-metadata', undefined).split('/')));
  const script = buildScript(project.demo, snapshot.authoring.pronunciation, { krateDemo: thisTool().version });
  const text = renderScriptText(script);
  const json = `${JSON.stringify(script, null, 2)}\n`;

  const paths = { text: path.join(outDir, TEXT_FILE), json: path.join(outDir, JSON_FILE) };
  try {
    await fs.mkdir(outDir);
  } catch (error) {
    throw writeFailed(error, 'the output folder could not be created');
  }
  try {
    await writeFileAtomic(paths.text, text, fs);
    await writeFileAtomic(paths.json, json, fs);
  } catch (error) {
    throw writeFailed(error); // writeFileAtomic's message names the file
  }
  return paths;
}
