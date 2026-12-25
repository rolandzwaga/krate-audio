import { availableParallelism } from "node:os";

import { defineConfig } from "vitest/config";

// Only this package's Vitest cases: the node:test files under contracts/, probes/ and fixture-plugin/ match Vitest's
// default include ('**/*.{test,spec}.?(c|m)[jt]s?(x)', https://vitest.dev/config/include, v5.1.2) and are not Vitest's.
//
// The tests that build a project mostly wait for the disk. On 32 cores 31 workers take as long as 10 (132 and 129 s,
// 2026-12-25), and the slowest test takes 24 s instead of 12 of its 30.
export default defineConfig({
  test: { include: ["tests/unit/**/*.test.ts"], environment: "node", testTimeout: 30_000,
    maxWorkers: Math.max(1, Math.min(10, availableParallelism() - 1)) },
});
