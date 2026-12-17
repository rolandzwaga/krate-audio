// The seven subcommands that are stubs until their roadmap phase (plan §3.8; FR-059). A stub reads no argument and no
// file, prints its one line and exits 3 (PD7, R-3).

export const STUB_PHASES = {
  'export-pack': 8, validate: 7, run: 10, 'narration-script': 14, 'import-voice': 14, preview: 15, export: 15,
} as const;

export type StubName = keyof typeof STUB_PHASES;

export function isStubName(word: string): word is StubName {
  return Object.hasOwn(STUB_PHASES, word);
}

/** The stub's stderr line, newline included. */
export function stubLine(name: StubName): string {
  return `krate-demo ${name}: not implemented yet (roadmap Phase ${String(STUB_PHASES[name])})\n`;
}
