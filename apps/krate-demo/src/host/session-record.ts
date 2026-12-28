// The session record (specs/krate-demo-phase5/plan.md section 3.21 `session-record.ts`, section 4; FR-090): validated
// with `validateSessionRecord` before writing, then written as `<recordDir>/host-session.json` atomically (a temporary
// file beside it, then a rename), so a reader never sees half a record.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { validateSessionRecord } from './schemas.ts';
import type { HostSessionRecord } from './types.ts';

const RECORD_NAME = 'host-session.json';

/** Returns the path written. */
export function writeSessionRecord(recordDir: string, record: HostSessionRecord): string {
  const check = validateSessionRecord(record);
  if (!check.ok) throw new Error(`host-session record refused by its contract: ${check.path} ${check.message}`);
  const file = path.join(recordDir, RECORD_NAME);
  const temp = `${file}.${String(process.pid)}.tmp`;
  try {
    fs.writeFileSync(temp, `${JSON.stringify(record, null, 2)}\n`);
    fs.renameSync(temp, file);
  } catch (error: unknown) {
    fs.rmSync(temp, { force: true });
    throw error;
  }
  return file;
}
