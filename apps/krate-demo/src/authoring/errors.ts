// The authoring pack's error model (specs/krate-demo-phase8/plan.md PD9). Every refusal is a thrown PackError; the CLI
// prints it with failureLine('export-pack', error) and exits 1.

export type PackErrorCode =
  | 'E_PACK_EXISTS' | 'E_CATALOG_INVALID' | 'E_CATALOG_INCOMPLETE' | 'E_SCHEMA_BUNDLE'
  | 'E_NO_EXAMPLES' | 'E_EXAMPLE_COVERAGE' | 'E_EXAMPLE_INVALID' | 'E_WRITE_FAILED'
  | 'E_CHANGES_FROM';

export class PackError extends Error {
  override name = 'PackError';
  readonly code: PackErrorCode;
  readonly subject: string | undefined; // the file, directory or list the message names

  constructor(code: PackErrorCode, message: string, subject?: string) {
    super(message);
    this.code = code;
    this.subject = subject;
  }
}
