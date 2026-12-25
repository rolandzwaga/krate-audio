import { defineConfig } from "vitest/config";

// The opt-in assembly cases (specs/krate-demo-phase15/plan.md section 8.1): `npm run test:assembly` only, never
// collected by the gate. vitest.config.ts includes tests/unit/**/*.test.ts alone, so these files are never collected
// there and never counted as skipped; they run real FFmpeg on recordings generated in a temporary folder. One file at a
// time: a render uses every core itself (PD14; https://vitest.dev/config/fileparallelism).
export default defineConfig({
  test: { include: ["tests/assembly-real/**/*.test.ts"], environment: "node", testTimeout: 300_000,
    fileParallelism: false },
});
