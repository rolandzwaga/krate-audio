# Lane H18: judgement of the frames (FR-025a)

Look at both frames of each pair: is what must be seen there, and is the editor free of any other window? Write `pass` or
`fail` and the reason into the last two cells of every row, then run `node specs/krate-demo-phase18/evidence/lane-h18.mjs judge <data file>`.

| Pair | First frame | Second frame | What must be seen | Verdict | Reason |
|---|---|---|---|---|---|
| parameter-1 | `frames/parameter-1-first.png`, SHA-256 `9f4b81b44d5754ec999a46a868a3031a0d03c27eeb3f6ac7f49d9a251bc4f3c7` | `frames/parameter-1-second.png`, SHA-256 `0c6dc6a9e203180aabcfec1fd39cbdc6a008ca47bf14111121e62dfc0cd1e653` | macros.macro_bloom shows macro.bloom at 0, then at 0.8 | pass | The Bloom ring is at its lowest point, then at about four fifths; the highlight is around it; no other window |
| parameter-2 | `frames/parameter-2-first.png`, SHA-256 `c6f7bcbe3878c3f59bc68ec38db526dc9c02ae7effe6b702f941c23729ca46c3` | `frames/parameter-2-second.png`, SHA-256 `59f5de034d4c53475dc7e54674e04a45feceabb368d78b28badd88306a152b89` | life_env.life_voice_width shows life.voice_width at 0, then at 1 | pass | The Voice Width knob is at its lowest point, then at its highest; the highlight is around it; no other window |
| covered-1 | `frames/covered-1-first.png`, SHA-256 `ab2825fd9e79c91372e6030455b780e2058b2c2a10955ee0cbbacda3852fc3a0` | `frames/covered-1-second.png`, SHA-256 `4d9bc1cd6a2eaa710c46ea38aeb927df186dfaa3115e689916c78b8edfdd74d4` | macros.macro_dissolve is highlighted, then drawer is open over it | pass | Dissolve has the highlight, then the open drawer lies over it and no highlight is drawn; no other window |
| covered-2 | `frames/covered-2-first.png`, SHA-256 `4d9bc1cd6a2eaa710c46ea38aeb927df186dfaa3115e689916c78b8edfdd74d4` | `frames/covered-2-second.png`, SHA-256 `4d9bc1cd6a2eaa710c46ea38aeb927df186dfaa3115e689916c78b8edfdd74d4` | just before and just after the clear: drawer is open and nothing on it changes | pass | Both frames are the same bytes: the drawer is open on Cloud, nothing on it changes; no other window |
