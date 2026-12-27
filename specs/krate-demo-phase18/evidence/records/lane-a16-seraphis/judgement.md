# Lane A16: frame judgement (SC-015)

Look at both frames of each pair and write yes or no behind each "Answer:". Anything else counts as open. Then run
`node specs/krate-demo-phase16/evidence/acceptance.mjs <data file> --judge`. The lane passes only when every answer is yes.

## Pair 1 of 2: `macro.bloom` in segment `bloom`

- First frame: `frames/pair-1-before.png`, SHA-256 `161ede532e83033b05bea2f791a5121fd7dcf6e479c413dab063a69185d2f534`, frame 382 at 6367 ms, value 0
- Second frame: `frames/pair-1-after.png`, SHA-256 `a52716617ffb5298d9f9c1dee4b021d6d59f216a06e2c7261e4146730ea5e612`, frame 594 at 9900 ms, value 0.8

Does the control for this parameter show another value in the second frame?

Answer: yes

Is the editor free of any other window?

Answer: yes

## Pair 2 of 2: `aether.mix` in segment `aether`

- First frame: `frames/pair-2-before.png`, SHA-256 `1a425da4b58aa69737a87ca9c121f75cfb2a62ef6bb703e9653cfd0a3b3f0373`, frame 502 at 8367 ms, value 0.2
- Second frame: `frames/pair-2-after.png`, SHA-256 `5d1549ee64318d181a1f99f5352fc253568222eedd0997714ce6dbc84a310254`, frame 684 at 11400 ms, value 0.7

Does the control for this parameter show another value in the second frame?

Answer: yes

Is the editor free of any other window?

Answer: yes
