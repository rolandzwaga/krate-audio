// The inputs the narration commands share (specs/krate-demo-phase14/plan.md section 3.13 first row; spec FR-002, FR-007;
// tasks.md T021): the project under a current, valid validation report, the demo file parsed from exactly the bytes the
// report judged, and the check for a folder inside the project.

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, describe, expect, it, vi } from 'vitest';

import { isFolderInProject, loadNarrationProject } from '../../src/cli/narration-inputs.ts';
import { validateCommand } from '../../src/cli/validate.ts';
import { openProject, ProjectError } from '../../src/project/index.ts';
import { DEMO_FILES_DIR } from '../helpers/demo-files.ts';
import { buildEngineProject } from '../helpers/engine-project.ts';
import type { EngineProject } from '../helpers/engine-project.ts';
import { listTree } from '../helpers/listing.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

// The project manager behind `openProject`, wrapped so a case can act right after one `status()` has read the project.
const pmSeam = vi.hoisted(() => ({ afterStatus: null as (() => void) | null }));
vi.mock('../../src/project/project-manager.ts', async (importOriginal) => {
  const real = await importOriginal<typeof import('../../src/project/project-manager.ts')>();
  return {
    ...real,
    openProject: async (...args: Parameters<typeof real.openProject>) => {
      const pm = await real.openProject(...args);
      return {
        ...pm,
        status: async () => {
          const report = await pm.status();
          const act = pmSeam.afterStatus;
          pmSeam.afterStatus = null;
          act?.();
          return report;
        },
      };
    },
  };
});
afterEach(() => {
  pmSeam.afterStatus = null;
});

const temp = useTempDir('krate-demo-p14-inputs-');

interface DemoDoc {
  readonly narration: readonly { readonly id: string; readonly text: string }[];
}
const DEMO = JSON.parse(fs.readFileSync(path.join(DEMO_FILES_DIR, 'profundum', 'demo.json'), 'utf8')) as DemoDoc;
const REPORT_PATH = 'validation/validation-report.json';

/** The fixture with its first narration's text changed; still valid. */
function withText(text: string): DemoDoc {
  return { ...DEMO, narration: DEMO.narration.map((n, i) => (i === 0 ? { ...n, text } : n)) };
}

function sha256(bytes: Uint8Array): string {
  return createHash('sha256').update(bytes).digest('hex');
}

function writeDemo(project: EngineProject, doc: DemoDoc): void {
  fs.writeFileSync(project.paths.demo, `${JSON.stringify(doc, null, 2)}\n`);
}

function validate(project: EngineProject): Promise<number> {
  return validateCommand([project.dir], { cwd: temp.path, env: project.env, stdout: () => undefined, stderr: () => undefined });
}

async function validProject(): Promise<EngineProject> {
  const project = await buildEngineProject(temp.path, { demo: DEMO });
  expect(await validate(project)).toBe(0);
  return project;
}

function reportFile(project: EngineProject): string {
  return path.join(project.dir, ...REPORT_PATH.split('/'));
}

/** Replaces the recorded report's bytes and its recorded hash, so its state stays `current`. */
function replaceRecordedReport(project: EngineProject, text: string): void {
  fs.writeFileSync(reportFile(project), text);
  const manifestFile = path.join(project.dir, 'project.json');
  const manifest = JSON.parse(fs.readFileSync(manifestFile, 'utf8')) as { artifacts: { kind: string; sha256: string }[] };
  const entry = manifest.artifacts.find((e) => e.kind === 'validation-report');
  if (entry === undefined) throw new Error('no validation-report entry');
  entry.sha256 = sha256(Buffer.from(text));
  fs.writeFileSync(manifestFile, JSON.stringify(manifest));
}

async function reportState(project: EngineProject): Promise<string | undefined> {
  const pm = await openProject(project.dir, { env: project.env });
  return (await pm.status()).lines.find((l) => l.kind === 'validation-report')?.state;
}

/** The refusal's error, after checking that it names the fix. */
async function refusal(project: EngineProject): Promise<ProjectError> {
  let caught: unknown;
  try {
    await loadNarrationProject(project.dir, project.env);
  } catch (error) {
    caught = error;
  }
  if (!(caught instanceof ProjectError)) throw new Error('no ProjectError was thrown', { cause: caught });
  expect(caught.message).toContain('krate-demo validate');
  return caught;
}

describe('loadNarrationProject (FR-002, FR-007)', () => {
  it('a valid project loads, with the hash of the parsed bytes, and nothing is written', async () => {
    const project = await validProject();
    const before = listTree(project.dir);
    const inputs = await loadNarrationProject(project.dir, project.env);
    expect(inputs.projectDir).toBe(project.dir);
    expect(inputs.pm.projectDir).toBe(project.dir);
    expect(inputs.demoSha256).toBe(sha256(fs.readFileSync(project.paths.demo)));
    expect(inputs.demo).toEqual(DEMO);
    expect(inputs.status.lines.find((l) => l.kind === 'validation-report')?.state).toBe('current');
    expect(listTree(project.dir)).toEqual(before);
  });

  it('missing report', async () => {
    const project = await buildEngineProject(temp.path, { demo: DEMO });
    expect((await refusal(project)).code).toBe('E_INPUT_NOT_RECORDED');

    // With demo.json recorded, the report itself is what is missing.
    const pm = await openProject(project.dir, { env: project.env });
    await pm.record({ kind: 'demo-file', path: 'demo.json' });
    const error = await refusal(project);
    expect(error.code).toBe('E_INPUT_NOT_RECORDED');
    expect(error.subject).toBe('validation-report');
  });

  it('stale report: the text edited afterwards', async () => {
    const project = await validProject();
    writeDemo(project, withText('Another sentence.'));
    expect((await refusal(project)).code).toBe('E_INPUT_NOT_CURRENT');

    // Recording the edited file makes demo-file current again and leaves the report stale.
    const pm = await openProject(project.dir, { env: project.env });
    await pm.record({ kind: 'demo-file', path: 'demo.json' });
    expect(await reportState(project)).toBe('stale');
    const error = await refusal(project);
    expect(error.code).toBe('E_INPUT_NOT_CURRENT');
    expect(error.subject).toBe('validation-report');
  });

  it('plugin-metadata that is not current', async () => {
    const project = await validProject();
    fs.appendFileSync(project.paths.snapshot, '\n');
    const error = await refusal(project);
    expect(error.code).toBe('E_INPUT_NOT_CURRENT');
    expect(error.subject).toBe('plugin-metadata');
  });

  it('report with errors', async () => {
    const project = await buildEngineProject(temp.path, {
      demo: { ...DEMO, narration: [...DEMO.narration, ...DEMO.narration.slice(0, 1)] },
    });
    expect(await validate(project)).toBe(1);
    expect(await reportState(project)).toBe('current');
    expect((await refusal(project)).code).toBe('E_REPORT_INVALID');
  });

  it('report of another version: refused by the version found, before the schema', async () => {
    const project = await validProject();
    replaceRecordedReport(project, JSON.stringify({ schemaVersion: 2, somethingNew: true }));
    expect(await reportState(project)).toBe('current');
    const error = await refusal(project);
    expect(error.code).toBe('E_REPORT_INVALID');
    expect(error.message).toContain('schemaVersion: found 2');
  });

  it('a report that is not JSON, and one that fails its schema', async () => {
    const project = await validProject();
    const report = JSON.parse(fs.readFileSync(reportFile(project), 'utf8')) as Record<string, unknown>;
    replaceRecordedReport(project, '{');
    expect((await refusal(project)).code).toBe('E_REPORT_INVALID');
    delete report.demoFile;
    replaceRecordedReport(project, JSON.stringify(report));
    expect((await refusal(project)).code).toBe('E_REPORT_INVALID');
  });

  it('demo.json changes between the status read and the parse: refused', async () => {
    const project = await validProject();
    pmSeam.afterStatus = () => {
      writeDemo(project, withText('Changed while the command was reading.'));
    };
    const error = await refusal(project);
    expect(pmSeam.afterStatus).toBeNull();
    expect(error.code).toBe('E_INPUT_NOT_CURRENT');
    expect(error.subject).toBe('demo-file');
  });

  it('demo.json disappears between the status read and the parse: refused', async () => {
    const project = await validProject();
    pmSeam.afterStatus = () => {
      fs.rmSync(project.paths.demo);
    };
    const error = await refusal(project);
    expect(error.code).toBe('E_INPUT_NOT_CURRENT');
    expect(error.subject).toBe('demo-file');
  });

  it('a missing project refuses as openProject does', async () => {
    const dir = path.join(temp.path, 'nowhere');
    await expect(openProject(dir)).rejects.toMatchObject({ code: 'E_MANIFEST_MISSING' });
    await expect(loadNarrationProject(dir, {})).rejects.toMatchObject({ code: 'E_MANIFEST_MISSING' });
  });
});

describe('isFolderInProject (FR-002, FR-007)', () => {
  function projectDir(): string {
    const dir = path.join(temp.path, 'My Project');
    fs.mkdirSync(path.join(dir, 'voice'), { recursive: true });
    return dir;
  }

  it('inside: the project, a folder below it, one that does not exist yet', () => {
    const dir = projectDir();
    expect(isFolderInProject(dir, dir)).toBe(true);
    expect(isFolderInProject(dir, path.join(dir, 'voice'))).toBe(true);
    expect(isFolderInProject(dir, path.join(dir, 'new', 'deeper'))).toBe(true);
  });

  it('inside: the same path in another letter case', () => {
    const dir = projectDir();
    expect(isFolderInProject(dir, dir.toUpperCase())).toBe(true);
    expect(isFolderInProject(dir, path.join(dir.toLowerCase(), 'VOICE'))).toBe(true);
  });

  it('inside: a junction into the project, and a new folder below it', () => {
    const dir = projectDir();
    const link = path.join(temp.path, 'recordings');
    temp.junction(link, path.join(dir, 'voice'));
    expect(isFolderInProject(dir, link)).toBe(true);
    expect(isFolderInProject(dir, path.join(link, 'new'))).toBe(true);
  });

  it('inside: the project itself named through a junction', () => {
    const dir = projectDir();
    const link = path.join(temp.path, 'project-link');
    temp.junction(link, dir);
    expect(isFolderInProject(link, path.join(dir, 'voice'))).toBe(true);
  });

  it('outside: a sibling whose name starts with the project name, a new sibling, the parent', () => {
    const dir = projectDir();
    fs.mkdirSync(`${dir} voices`);
    expect(isFolderInProject(dir, `${dir} voices`)).toBe(false);
    expect(isFolderInProject(dir, path.join(temp.path, 'new', 'deeper'))).toBe(false);
    expect(isFolderInProject(dir, temp.path)).toBe(false);
  });
});
