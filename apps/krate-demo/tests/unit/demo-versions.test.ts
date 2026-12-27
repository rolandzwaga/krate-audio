// The versions of the demo file (specs/krate-demo-phase23/tasks.md T011; plan section 7.1; spec SC-001, FR-022). The examples
// and the files of the accepted trials have the same validation report as at the phase base. The reports were written once, with
// the code of the phase base, by specs/krate-demo-phase23/evidence/write-base-reports.mjs, and are never written again. Only
// the files of index.json are compared, so an example added later is not. A difference is a defect of the code that caused it.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { isDeepStrictEqual } from 'node:util';
import { describe, expect, it } from 'vitest';

import { EXAMPLES, TEXT_EXTENSION, TRIAL_FILES, pairName, reportPair } from '../fixtures/demo-files/phase23-base-reports/reports.ts';
import type { BaseIndex, ReportPair } from '../fixtures/demo-files/phase23-base-reports/reports.ts';

const REPO_ROOT = fileURLToPath(new URL('../../../../', import.meta.url));
const BASE_DIR = fileURLToPath(new URL('../fixtures/demo-files/phase23-base-reports/', import.meta.url));
const INDEX_FILE = path.join(BASE_DIR, 'index.json');

/** No files without the fixture, so that the cases below fail by an assertion. */
const index: BaseIndex = fs.existsSync(INDEX_FILE)
  ? (JSON.parse(fs.readFileSync(INDEX_FILE, 'utf8')) as BaseIndex) : { schemaVersion: 1, phaseBase: '', files: [] };

function storedPair(file: string): ReportPair {
  const read = (extension: string): string => fs.readFileSync(path.join(BASE_DIR, `${pairName(file)}${extension}`), 'utf8');
  return { json: read('.json'), text: read(TEXT_EXTENSION) };
}

/** What differs between the stored and today's report of a file; empty when nothing does. */
function differences(file: string, stored: ReportPair, today: ReportPair): string[] {
  const out: string[] = [];
  if (stored.json !== today.json) {
    const before = JSON.parse(stored.json) as Record<string, unknown>;
    const now = JSON.parse(today.json) as Record<string, unknown>;
    const members = [...new Set([...Object.keys(before), ...Object.keys(now)])].filter((m) => !isDeepStrictEqual(before[m], now[m]));
    out.push(`${file}: the report differs in ${members.join(', ') || 'its form'}`);
  }
  if (stored.text !== today.text) {
    const before = stored.text.split('\n');
    const now = today.text.split('\n');
    let at = 0;
    while (before[at] === now[at]) at += 1;
    out.push(`${file}: line ${String(at + 1)} of the text: ${JSON.stringify(before[at])} before, ${JSON.stringify(now[at])} today`);
  }
  return out;
}

describe('SC-001 the reports of the phase base', () => {
  it('every example and trial has the report of the phase base', () => {
    expect(index.files.length).toBeGreaterThan(0);
    expect(index.files.flatMap((file) => (fs.existsSync(path.join(REPO_ROOT, file))
      ? differences(file, storedPair(file), reportPair(file)) : [`${file}: the file is missing`]))).toEqual([]);
  });

  it('every source has rows', () => {
    expect(index.phaseBase).toMatch(/^[0-9a-f]{40}$/);
    const sources = [`${EXAMPLES}/profundum/`, `${EXAMPLES}/seraphis/`, ...TRIAL_FILES];
    expect(sources.filter((source) => !index.files.some((file) => file.startsWith(source)))).toEqual([]);

    const pairs = index.files.flatMap((file) => [`${pairName(file)}.json`, `${pairName(file)}${TEXT_EXTENSION}`]);
    const onDisk = fs.readdirSync(BASE_DIR, { recursive: true, withFileTypes: true }).filter((entry) => entry.isFile())
      .map((entry) => path.relative(BASE_DIR, path.join(entry.parentPath, entry.name)).replaceAll('\\', '/'));
    expect(onDisk.sort()).toEqual([...pairs, 'index.json', 'reports.ts'].sort());

    // FR-022: "still validate". A stored refusal would let the first case pass on a file that never did.
    expect(index.files.filter((file) => !(JSON.parse(storedPair(file).json) as { readonly valid: boolean }).valid)).toEqual([]);
  });

  it('a planted difference is reported', () => {
    const file = `${EXAMPLES}/seraphis/walkthrough.json`;
    expect(index.files).toContain(file);
    const stored = storedPair(file);
    const planted = {
      json: stored.json.replace('"omittedFindings":0', '"omittedFindings":1'),
      text: stored.text.replace('report: VALID', 'report: INVALID'),
    };
    const found = differences(file, planted, reportPair(file));
    expect(found).toHaveLength(2);
    expect(found[0]).toBe(`${file}: the report differs in omittedFindings`);
    expect(found[1]).toContain(`${file}: line 1 of the text: "krate-demo validation report: INVALID`);

    // One more space in the demo file: its hash and its size are in both forms of the report.
    const bytes = new Uint8Array([...fs.readFileSync(path.join(REPO_ROOT, file)), 0x20]);
    const changed = differences(file, stored, reportPair(file, bytes));
    expect(changed).toHaveLength(2);
    expect(changed[0]).toBe(`${file}: the report differs in demoFile`);
    expect(changed[1]).toContain(`${file}: line 2 of the text: "demo.json sha256 `);
  });
});
