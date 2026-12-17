import { defineConfig } from "vitest/config";

// Only this package's Vitest cases: the node:test files under contracts/, probes/ and fixture-plugin/ match Vitest's
// default include ('**/*.{test,spec}.?(c|m)[jt]s?(x)', https://vitest.dev/config/include, v5.1.2) and are not Vitest's.
export default defineConfig({
  test: { include: ["tests/unit/**/*.test.ts"], environment: "node", testTimeout: 30_000 },
});
