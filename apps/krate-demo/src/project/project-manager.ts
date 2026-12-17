// createProject and openProject, the object behind the ProjectManager interface (plan §3.2.7; FR-014, FR-015, FR-027,
// FR-028, FR-103, PD11): the manifest is read once and held in memory, replaced only by a successful write.

import * as fs from 'node:fs';
import * as fsp from 'node:fs/promises';
import * as path from 'node:path';

import { ProjectError } from './errors.ts';
import { forget } from './forget.ts';
import { nodeFsOps } from './fs-ops.ts';
import type { ProjectManager, ProjectOptions } from './index.ts';
import { MANIFEST_SCHEMA_VERSION, readManifest, writeManifestAtomic } from './manifest.ts';
import type { Manifest, ToolId } from './manifest.ts';
import { checkModulePath } from './module-path.ts';
import { record } from './record.ts';
import { status } from './status.ts';
import { trace } from './trace.ts';

/** FR-014's layout directories, in creation order (a parent before its child). */
const LAYOUT_DIRS: readonly string[] = [
  'metadata',
  'validation',
  'execution',
  'execution/segments',
  'media',
  'media/segments',
  'voice',
  'render',
];

const MANIFEST_FILE = 'project.json';

let tool: ToolId | undefined;

/** This package's tool id, its version read once from package.json (plan §3.2.7). */
function toolId(): ToolId {
  if (tool === undefined) {
    const pkg: unknown = JSON.parse(fs.readFileSync(new URL('../../package.json', import.meta.url), 'utf8'));
    if (typeof pkg !== 'object' || pkg === null || !('version' in pkg) || typeof pkg.version !== 'string') {
      throw new Error('krate-demo: package.json has no string version');
    }
    tool = { name: 'krate-demo', version: pkg.version };
  }
  return tool;
}

function isNotFound(error: unknown): boolean {
  return error instanceof Error && 'code' in error && (error.code === 'ENOENT' || error.code === 'ENOTDIR');
}

/** lstat, or undefined when nothing is there. */
async function lstatOrNone(p: string): Promise<fs.Stats | undefined> {
  try {
    return await fsp.lstat(p);
  } catch (error) {
    if (isNotFound(error)) return undefined;
    throw error;
  }
}

/** The seven members of the interface and nothing else; the plugin is fixed at create (FR-103). */
function managerFor(projectDir: string, manifest: Manifest, options: ProjectOptions): ProjectManager {
  let current = manifest;
  const fsOps = options.fsOps ?? nodeFsOps;
  const now = options.now ?? ((): Date => new Date());
  return Object.freeze({
    projectDir,
    pluginModule: manifest.plugin.module,
    entries: () => current.artifacts,
    record: async (request) => {
      const result = await record(
        { projectDir, manifest: current, tool: toolId(), fsOps, hash: options.hash, now },
        request,
      );
      current = result.manifest;
      return result.entry;
    },
    forget: async (ref) => {
      current = await forget(projectDir, current, ref, fsOps);
    },
    status: () => status(projectDir, current, options.hash),
    trace: (ref) => trace(current, ref),
  } satisfies ProjectManager);
}

/**
 * Creates `projectDir` (FR-014): the checks first (E_PROJECT_NOT_DIR, E_PROJECT_EXISTS, then the module path, which
 * builds the three system VST3 roots first), then the directory, the eight layout directories and the empty manifest.
 * A relative `projectDir` or `moduleInput` is resolved against the process's working directory.
 */
export async function createProject(
  projectDir: string,
  moduleInput: string,
  options: ProjectOptions = {},
): Promise<ProjectManager> {
  const dir = path.resolve(projectDir);
  const existing = await lstatOrNone(dir);
  if (existing !== undefined && !existing.isDirectory()) {
    throw new ProjectError('E_PROJECT_NOT_DIR', `${dir} exists and is not a directory`, dir);
  }
  if (existing !== undefined && (await lstatOrNone(path.join(dir, MANIFEST_FILE))) !== undefined) {
    throw new ProjectError('E_PROJECT_EXISTS', `${dir} already holds ${MANIFEST_FILE}`, dir);
  }
  const module = checkModulePath(moduleInput, process.cwd(), options.env ?? process.env);

  await fsp.mkdir(dir, { recursive: true });
  for (const layout of LAYOUT_DIRS) await fsp.mkdir(path.join(dir, ...layout.split('/')), { recursive: true });
  const empty: Manifest = {
    schemaVersion: MANIFEST_SCHEMA_VERSION,
    tool: toolId(),
    createdAt: (options.now ?? ((): Date => new Date()))().toISOString(),
    plugin: { module },
    artifacts: [],
  };
  const written = await writeManifestAtomic(dir, empty, options.fsOps ?? nodeFsOps);
  return managerFor(dir, written, options);
}

/** Opens an existing project: reads and validates project.json once (FR-027). */
export async function openProject(projectDir: string, options: ProjectOptions = {}): Promise<ProjectManager> {
  const dir = path.resolve(projectDir);
  return managerFor(dir, await readManifest(dir), options);
}
