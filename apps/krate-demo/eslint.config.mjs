import js from "@eslint/js";
import { defineConfig } from "eslint/config";
import tseslint from "typescript-eslint";

export default defineConfig(
  // Other phases' trees and their own tests: probes are never shipped, the fixture plugin and the Presentation API
  // wire tests belong to Phases 1 to 3, host/ is Phase 5's C++.
  { ignores: ["probes/", "fixture-plugin/", "host/", "contracts/presentation/"] },
  js.configs.recommended,
  tseslint.configs.strictTypeChecked,
  { languageOptions: { parserOptions: { projectService: true, tsconfigRootDir: import.meta.dirname } } },
  {
    files: ["**/*.mjs"],
    extends: [tseslint.configs.disableTypeChecked],
    languageOptions: { globals: { console: "readonly", process: "readonly", URL: "readonly" } },
  },
  { linterOptions: { reportUnusedDisableDirectives: "error" } },
);
