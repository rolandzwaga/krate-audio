# Texts of the assembly without shots

Written once by `specs/krate-demo-phase23/evidence/write-base-assemblies.mjs` with the code of this commit, the phase base of
Krate Demo Phase 23:

    313e13a22d5d32c6d7c2dc78793faeb4128650a3

- `projects.ts`: the four projects, and how their texts are made. The test and the script share it.
- `<project>/<run>/`: the texts of one run. A run is `preview`, `export` or the ID of a publishing preset; the runs of a
  project are made one after the other, in this order.
  - `assembly.json`, `subtitles.srt`: as the run writes them. A preview writes no subtitles: its file holds the text that
    its cues would give.
  - `project.json`: the manifest after the run. A preview records nothing.
  - `graph.txt`, `text.ass`, `chapters.txt`: the filter graph, the drawn texts and the chapters that FFmpeg gets.
  - `thumbnail-plan.json`: only for a preset, what `planThumbnail` gives.

Fixed words stand in place of what varies: the hash of a file that is generated sound, is made from it, or holds a folder or
the limits (in the assembly and the plan: every hash), and in the manifest the times, the plugin's folder and the sizes of
the files that hold a folder or the limits.

`tests/unit/assembly-unchanged.test.ts` compares them with today's code, byte for byte. A difference means that the output
of a project without shots and without a template has changed. These files are never written again to make the test pass.
