// The Project manager's error model (plan §3.9). Every refusal is a thrown ProjectError before any write.

export type ProjectErrorCode =
  | 'E_MANIFEST_MISSING' | 'E_MANIFEST_NOT_JSON' | 'E_MANIFEST_VERSION' | 'E_MANIFEST_SCHEMA'
  | 'E_PROJECT_EXISTS' | 'E_PROJECT_NOT_DIR'
  | 'E_MODULE_ROOT_UNKNOWN' | 'E_MODULE_SYSTEM_FOLDER' | 'E_MODULE_MISSING' | 'E_MODULE_NOT_BUNDLE' | 'E_MODULE_MISMATCH'
  | 'E_KIND_UNKNOWN' | 'E_KEY_REQUIRED' | 'E_KEY_FORBIDDEN' | 'E_KEY_UNSAFE' | 'E_KEY_COLLIDES'
  | 'E_PATH_NOT_KIND_PATH' | 'E_PATH_ESCAPES' | 'E_FILE_MISSING'
  | 'E_PLUGIN_BUILD_INVALID' | 'E_PLUGIN_BUILD_VERSION' | 'E_PROVENANCE_BOUNDS'
  | 'E_PLUGIN_METADATA_INVALID' | 'E_PLUGIN_METADATA_VERSION' | 'E_PLUGIN_METADATA_STAMP' // Phase 6 PD8
  | 'E_INPUT_NOT_RECORDED' | 'E_INPUT_NOT_CURRENT' | 'E_PART_UNUSABLE' | 'E_NOT_GATED'
  | 'E_REPORT_INVALID' // Phase 7 FR-062
  | 'E_FORGET_ROOT' | 'E_FORGET_NO_ENTRY' | 'E_NO_ENTRY' | 'E_WRITE_FAILED'
  | 'E_RUN_CONFIGURATION'; // Phase 10 FR-009: run-configuration.json unreadable or invalid (validate exits 1)

export class ProjectError extends Error {
  override name = 'ProjectError';
  readonly code: ProjectErrorCode;
  readonly subject: string | undefined; // the kind[:key], input, path or file the message names

  constructor(code: ProjectErrorCode, message: string, subject?: string) {
    super(message);
    this.code = code;
    this.subject = subject;
  }
}
