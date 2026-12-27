# Lane A16: frame judgement (SC-015)

Look at both frames of each pair and write yes or no behind each "Answer:". Anything else counts as open. Then run
`node specs/krate-demo-phase16/evidence/acceptance.mjs <data file> --judge`. The lane passes only when every answer is yes.

## Pair 1 of 2: `fold.amount` in segment `the_anchor`

- First frame: `frames/pair-1-before.png`, SHA-256 `28dbcfb2be0b4d5d11c53c5f79d7d5308db73e61430e88536c2397a8acc7c204`, frame 339 at 5650 ms, value 0
- Second frame: `frames/pair-1-after.png`, SHA-256 `7f031ef8a17446f253f12d35f3c41aa4113bba23d617b1af3fd2bae5c9cdf2d9`, frame 455 at 7583 ms, value 0.8

Does the control for this parameter show another value in the second frame?

Answer: yes

Is the editor free of any other window?

Answer: yes

## Pair 2 of 2: `anchor.level` in segment `the_anchor`

- First frame: `frames/pair-2-before.png`, SHA-256 `1132394dccb8987f8b3540dc7548c8734b5feceee50852509a55f6261b50dd14`, frame 587 at 9783 ms, value 0.8
- Second frame: `frames/pair-2-after.png`, SHA-256 `1148b2f67ff307cee1345bff7b808a593aecc8ff2a791a3e3259cc197be7a118`, frame 619 at 10317 ms, value 0

Does the control for this parameter show another value in the second frame?

Answer: yes

Is the editor free of any other window?

Answer: yes
