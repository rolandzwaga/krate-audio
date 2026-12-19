import { defineConfig } from "vitest/config";

// The opt-in capture cases (specs/krate-demo-phase9/plan.md section 7.3): `npm run test:capture` only, opt-in: never
// collected by the gate. vitest.config.ts includes tests/unit/**/*.test.ts alone, so these files are never collected
// there and never counted as skipped; they run real FFmpeg and the real Windows queries on the dev box, and lane C9's
// desktop file throws at collection unless its environment is set.
export default defineConfig({
  test: { include: ["tests/capture-real/**/*.test.ts"], environment: "node", testTimeout: 300_000 },
});
