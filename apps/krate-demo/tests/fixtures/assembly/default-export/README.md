# Texts of the default export and the preview

Written once by `specs/krate-demo-phase22/evidence/write-default-export.mjs` with the code of this commit, the phase base
of Krate Demo Phase 22:

    fd80da752b9dcdaea664595a4652da3d19719210

- `projects.ts`: the projects, and how their texts are made. The test and the script share it.
- `<project>/`: `render/assembly.json`, `render/preview-assembly.json` and `media/subtitles.srt` of that project. The
  hashes in `files` are digests of generated sound files, so one fixed word stands in their place.
- `render-configuration.schema.json`: the bytes of `contracts/assembly/render-configuration.schema.json` at that commit.

`tests/unit/assembly-default-unchanged.test.ts` compares them with today's code, byte for byte. A difference means that the
default export or the preview has changed. These files are never written again to make the test pass.
