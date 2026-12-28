# Lane T8 trial record: 2026-12-18-profundum-phase8-1

## Measured (written by `lane-t8-trial.mjs finish`)

- Pack: profundum-authoring-pack, 14 files, 349318 bytes, 349318 characters (pack-listing.txt SHA-256 c84fb336a624db9a7175c5c9c8f62b938b85a0a72054de7a59839a9519bb2b27)
- Manual: manual.html SHA-256 5fef2f69aa45787c5b7c1209551171ab31d0903bd2f548c61217b0e7d98567ff
- Rounds: 1

| Round | Errors | Warnings | Review items | Invented IDs | Invented action types | Unsupported behaviour | Polish | Lower bounds |
|---|---|---|---|---|---|---|---|---|
| 1 | 0 | 0 | 0 | 0 | 0 | 0 | no | no |

First-round errors (rule IDs): none
First-round warnings (rule IDs): none
First valid round: 1
Paste-backs: 0
Meets the bar (at most five paste-backs): yes
Polish rounds: none

## Your fields

Fill the text after each `: `. The manual supply must read `whole`; the token figure is a positive integer and its
source the counter you read it from; each round attestation reads `yes`; `Format reminders sent:` is the number of
format reminders you sent after a refused extraction (0 when none); each milestone begins with `met` or `not met`.
Under `## Lessons`, one line per lesson: `- Lesson: <text> | Resolution: <commit> <path> [<path> ...]` or
`- Lesson: <text> | Resolution: no change: <reason>`, or the single line `- none`.

Model: Claude Opus 5.5
How the pack was supplied: the 14 pack files attached as files to a fresh chat, with manual.html and request.md, no other text
How the manual was supplied: whole
Pack size in tokens: 133601
Token count source: Anthropic's token counter (POST /v1/messages/count_tokens, model claude-opus-5-5) over the 14 pack files sent as one user message, each file prefixed by its path
Format reminders sent: 0
Round 1 file is the LLM's output, unedited: yes
Whole manual sufficed (R19): yes: round 1 was valid, its 18 manual references all resolve to manual.html anchors, and every narration claim matches MANUAL.md
Milestone 3 (your judgement, beginning met or not met): met: the user's judgement, 2026-12-18 (answered "Met" to the question; the main loop ran the checks below). The file describes Profundum from the pack and the manual (Mass and Anchor, MANUAL.md:11-12) and picks five documented features (fold, Mass, Drop, Bass Morph, the Anchor), each with its catalog hint; all 60 catalog and manual references resolve (198 catalog IDs, 60 anchors, 0 unknown)
Milestone 4 (your judgement, beginning met or not met): met: the user's judgement, 2026-12-18 (answered "Met" to the question; the main loop ran the checks below). Valid in round 1 with 0 errors, 0 warnings, 0 review items, 0 paste-backs; 0 invented IDs, 0 invented action types, 0 unsupported behaviour; each narration claim checked against MANUAL.md (311 Fold Feed, 161-162 Mass trim, 158 and 684 Drop with Lock, 532 and 538 Bedrock A to B within 3 dB)

## Lessons

- Lesson: the chat interface showed only a running total (2.4 million tokens), not the pack's size, so the figure came from the provider's token counter | Resolution: no change: DS7 already names the provider's counter as a valid source
