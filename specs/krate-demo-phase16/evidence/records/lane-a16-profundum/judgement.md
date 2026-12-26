# Lane A16: frame judgement (SC-015)

Look at both frames of each pair and write yes or no behind each "Answer:". Anything else counts as open. Then run
`node specs/krate-demo-phase16/evidence/acceptance.mjs <data file> --judge`. The lane passes only when every answer is yes.

## Pair 1 of 2: `fold.amount` in segment `the_anchor`

- First frame: `frames/pair-1-before.png`, SHA-256 `28dbcfb2be0b4d5d11c53c5f79d7d5308db73e61430e88536c2397a8acc7c204`, frame 339 at 5650 ms, value 0
- Second frame: `frames/pair-1-after.png`, SHA-256 `1aaf37712a7e4f8bd401552f5d6777996c12c8f775860e8bb27d71e0e3f115ba`, frame 455 at 7583 ms, value 0.8

Does the control for this parameter show another value in the second frame?

Answer: yes

Is the editor free of any other window?

Answer: yes

## Pair 2 of 2: `anchor.level` in segment `the_anchor`

- First frame: `frames/pair-2-before.png`, SHA-256 `bea151ff30b067678aaf0106984bdb0b3962cd99f0f112b883aae0ea80c2d801`, frame 587 at 9783 ms, value 0.8
- Second frame: `frames/pair-2-after.png`, SHA-256 `7346015fcc236ca49213c3273f959e486bb9b6cb73e42f339126d5a042fa8979`, frame 619 at 10317 ms, value 0

Does the control for this parameter show another value in the second frame?

Answer: yes

Is the editor free of any other window?

Answer: yes
