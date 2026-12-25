// SC-003, the half with two processes (specs/krate-demo-phase15/tasks.md T063; plan section 7.2; FR-020, FR-022): copies
// of one project in different folders give the same assembly and the same subtitles. `assembly-build.test.ts` has the
// pure half.

import { spawn } from 'node:child_process';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { sha256Hex } from '../../src/project/hash.ts';
import { buildAssemblyProject } from '../helpers/assembly-project.ts';
import type { AssemblyTestProject } from '../helpers/assembly-project.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p15-same-bytes-');

const CHILD = fileURLToPath(new URL('../helpers/build-assembly-child.ts', import.meta.url));
const ASSEMBLY = 'render/assembly.json';
const SUBTITLES = 'media/subtitles.srt';

const fileIn = (projectDir: string, relative: string): string => path.join(projectDir, ...relative.split('/'));

/** Copies the project as it is now to `<temp>/<name>`. */
function copyOf(project: AssemblyTestProject, name: string): string {
  const dir = fileIn(temp.path, name);
  fs.cpSync(project.dir, dir, { recursive: true });
  return dir;
}

/** Exports in a new process, started in the project's own folder. */
async function exportInChild(project: AssemblyTestProject, projectDir: string): Promise<void> {
  const child = spawn(process.execPath, [CHILD, projectDir],
    { cwd: projectDir, env: project.toolsEnv, stdio: ['ignore', 'pipe', 'pipe'], timeout: 20_000, windowsHide: true });
  let output = '';
  for (const stream of [child.stdout, child.stderr]) {
    stream.setEncoding('utf8').on('data', (text: string) => {
      output += text;
    });
  }
  const code = await new Promise<number | null>((resolve, reject) => {
    child.on('error', reject).on('close', resolve);
  });
  expect(code, output).toBe(0);
}

/** What ties a text to one folder or one day: a folder's path in any spelling, a drive letter, an ISO date. */
function placesAndDates(text: string, folders: readonly string[]): readonly string[] {
  const plain = text.replaceAll('\\\\', '\\').replaceAll('\\', '/').toLowerCase();
  return [
    ...folders.filter((folder) => plain.includes(folder.replaceAll('\\', '/').toLowerCase())),
    ...Array.from(plain.matchAll(/\b[a-z]:\/|\b\d{4}-\d{2}-\d{2}/g), ([found]) => found),
  ];
}

describe('SC-003: same project, same bytes', () => {
  it('two processes over two copies in different folders', async () => {
    const project = await buildAssemblyProject(temp.path);
    const first = copyOf(project, 'a');
    const second = copyOf(project, 'another place/for the copy');
    for (const file of [ASSEMBLY, SUBTITLES]) expect(fs.existsSync(fileIn(project.dir, file)), file).toBe(false);
    await Promise.all([first, second].map((folder) => exportInChild(project, folder)));

    for (const file of [ASSEMBLY, SUBTITLES]) {
      const bytes = fs.readFileSync(fileIn(first, file));
      expect(bytes.length, file).toBeGreaterThan(0);
      expect(bytes.equals(fs.readFileSync(fileIn(second, file))), file).toBe(true);
      expect(placesAndDates(bytes.toString('utf8'), [project.dir, first, second]), file).toEqual([]);
    }

    // The search finds them where they are: a log names its recordings by absolute path, and holds times.
    const log = fs.readFileSync(fileIn(project.dir, 'execution/segments/first/execution-log.json'), 'utf8');
    expect(placesAndDates(log, [project.dir])).toEqual(expect.arrayContaining([
      project.dir, `${project.dir.slice(0, 1).toLowerCase()}:/`, expect.stringMatching(/^\d{4}-\d{2}-\d{2}$/)]));
  });

  it('one changed title, one changed setting and one changed recording give three other assemblies', async () => {
    const project = await buildAssemblyProject(temp.path);
    const unchanged = copyOf(project, 'unchanged');
    /** A copy of the project with this one change; the project itself is then as it was. */
    const changed = async (name: string, change: () => void | Promise<void>): Promise<string> => {
      await change();
      const folder = copyOf(project, name);
      fs.rmSync(project.dir, { recursive: true });
      fs.cpSync(unchanged, project.dir, { recursive: true });
      return folder;
    };
    const folders = [
      unchanged,
      await changed('title', () => project.editDemo((demo) => ({ ...demo, title: 'Another title' }))),
      await changed('setting', () => {
        project.writeSettings({ schemaVersion: 1, loweringDb: 6 });
      }),
      await changed('recording', () => project.replaceRecording('second', 'video', 'recorded')),
    ];
    await Promise.all(folders.map((folder) => exportInChild(project, folder)));
    const hashes = folders.map((folder) => sha256Hex(fs.readFileSync(fileIn(folder, ASSEMBLY))));
    expect(new Set(hashes).size, hashes.join('\n')).toBe(4);
  });
});
