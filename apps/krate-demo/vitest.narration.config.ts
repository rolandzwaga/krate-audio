import { defineConfig } from "vitest/config";

// The opt-in narration cases (specs/krate-demo-phase14/plan.md section 8.1): `npm run test:narration` only, never
// collected by the gate. vitest.config.ts includes tests/unit/**/*.test.ts alone, so these files are never collected
// there and never counted as skipped; they run real FFmpeg on tones generated in a temporary folder.
export default defineConfig({
  test: { include: ["tests/narration-real/**/*.test.ts"], environment: "node", testTimeout: 300_000 },
});
