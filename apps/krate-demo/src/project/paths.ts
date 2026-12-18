// Path containment shared by the project's record checks and the metadata catalog's preset-root and bundle walks
// (specs/krate-demo-phase6/plan.md sections 3.5 and 3.9; moved verbatim from record.ts, tasks.md T002 step 7).

import * as path from 'node:path';

/** True when `candidate` is `root` or lies below it (path.relative compares without letter case on Windows). */
export function isInside(root: string, candidate: string): boolean {
  const relative = path.relative(root, candidate);
  return relative === '' || (relative.split(path.sep)[0] !== '..' && !path.isAbsolute(relative));
}
