// The compositor's typed error (specs/krate-demo-phase15/plan.md section 3.12). The commands turn the code into an exit
// code (src/cli/assembly-inputs.ts).

export type AssemblyErrorCode =
  | 'input_changed' | 'assembly_version' | 'assembly_invalid' | 'write_failed' | 'tool_failed' | 'peak_over_limit'
  | 'check_failed' | 'stalled' | 'stopped';

export class AssemblyError extends Error {
  readonly code: AssemblyErrorCode;

  constructor(code: AssemblyErrorCode, message: string, options?: ErrorOptions) {
    super(message, options);
    this.name = 'AssemblyError';
    this.code = code;
  }
}
