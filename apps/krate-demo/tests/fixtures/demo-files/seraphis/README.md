# The plugin metadata snapshot of seraphis

`plugin-metadata.json` holds the bytes that `krate-demo metadata` wrote for the plugin through the real host. Never edit it:
run the command again.

- Snapshot SHA-256: `2a725a9d83fe874a1122847cc3aa57f59e58944aa319bd086d170f5c2e6e723d`
- Commit (the base of Phase 25, whose uncommitted work made it): `b632cafa23a9ac1c6a50e31379fe8c30faa1e390`
- Command, in a project whose `run-configuration.json` is `specs/krate-demo-phase18/evidence/projects/seraphis/run-configuration.json`:
  `node src/cli/main.ts metadata <project> --host F:/projects/iterum/build/krate-demo-probes/bin/Release/krate_demo_host.exe --sidecar F:/projects/iterum/plugins/seraphis/demo/metadata.json`
- Record: `specs/krate-demo-phase25/evidence/records/snapshots.md`
- 2026-12-28: `highlightStyles` (schema and capabilities) and `schemaRevision` are those of a new run of the command on Seraphis 1.1.5
  (phase 23, first half). The version stays 1.1.3.1, the one the example demo files name; apart from it and `build` the file equals that
  run. Phase 23 T091 replaces the list by the looks the user keeps.
