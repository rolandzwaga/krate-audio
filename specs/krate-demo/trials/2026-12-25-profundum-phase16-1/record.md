# Trial record: 2026-12-25-profundum-phase16-1

## Measured (written by `trial.mjs finish`)

- Data file: specs/krate-demo-phase16/evidence/acceptance-profundum.json
- Pack: pack-listing.txt SHA-256 c1c1f53ced39448c753aeecaf7c8be8a171c47f548176ad9f6386d576badc76c
- Manual: manual.html SHA-256 5fef2f69aa45787c5b7c1209551171ab31d0903bd2f548c61217b0e7d98567ff, https://krateaudio.com/profundum/manual.html
- Run configuration: run-configuration.json SHA-256 a9d31a6b81a7e7a6b6a8ca240b3aadaec4d383a9d32df4a4cbbcadd9f6dcdde8
- Rounds: 1

| Round | Errors | Warnings | Review items | Missing points | Polish | Feedback |
|---|---|---|---|---|---|---|
| 1 | 0 | 0 | 0 | none | no | no |

First-round errors (rule IDs): none
First complete round: 1
Paste-backs: 0
Meets the bar (at most five paste-backs): yes
Polish rounds: none

| | In the request | In the last file |
|---|---|---|
| Video type / demoType | short_feature_walkthrough | short_feature_walkthrough |
| Approximate duration / targetDurationMs | 45 seconds | 45000 |

## Your fields

Fill in the text after each `:`. The manual must have been supplied whole; each round's line reads `yes`; the reminders are
the ones about the format of a reply, 0 when none. Under "Lessons" write one line per lesson, or the single line `- none`:
`- Lesson: <text> | Resolution: <commit> <path> [<path> ...]` or `- Lesson: <text> | Resolution: no change: <reason>`.

Model: Claude Opus 5.6 (as the file's provenance names it)
How the pack was supplied: the whole pack folder with request.md and manual.html, byte for byte, in an empty folder outside the repository, opened in a new Claude session with file access; the only message was "Read request.md, manual.html and the profundum-authoring-pack folder, and do what request.md says." By its own list the session read these files and its own output and nothing else: of the pack all of AUTHORING.md, FORMAT.md and one walkthrough example, part of catalog.json and of the other walkthrough, and none of the 19 examples/action-*.json. It checked its file with a script it wrote itself
How the manual was supplied: whole
Format reminders sent: 0
Round 1 file is the LLM's output, unedited: yes

## Lessons

- Lesson: an LLM with file access saves demo.json itself instead of printing it in a json block, so its reply holds no file | Resolution: 2aae47aa1 specs/krate-demo-phase16/evidence/trial.mjs specs/krate-demo-phase16/evidence/trial-record.mjs
- Lesson: a session that can see the project is no fresh chat: a first file was written after its session had read a conversation about this project and told the writer that it was a trial | Resolution: no change: the user ruled for one clean run in a folder outside the repository (specs/krate-demo-phase16/spec.md, session 2026-12-26); the first file was never a round
