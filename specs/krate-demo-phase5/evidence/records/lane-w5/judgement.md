# Lane W5 crop judgement (SC-022)

Written by `specs/krate-demo-phase5/evidence/lane-w5-window.mjs`. The main loop views each control's three crops in
`crops/` and fills **Change visible** (yes / no: the after crop shows the scheduled value, the two no-change crops
match) and **Note** (one line). The pixel counts are the lane's (image-pair.mjs countDiff, tolerance 8).

| Control | Parameter | Crops | No-change px | Change px | Change visible | Note |
|---|---|---|---|---|---|---|
| MacroWeight knob | macroWeight (100) -> 0.8 | `macroweight-knob-nc1.png`, `macroweight-knob-nc2.png`, `macroweight-knob-after.png` | 0 | 105 | yes | the value arc grows from the 0.5 position to 0.8 (about three quarters of the sweep) |
| VoiceMode segment control | voiceMode (1) -> 1 | `voicemode-segment-control-nc1.png`, `voicemode-segment-control-nc2.png`, `voicemode-segment-control-after.png` | 0 | 2597 | yes | the highlight moves from Mono to Poly |
| MorphIndicatorSlider | morphPosition (105) -> 0.6 | `morphindicatorslider-nc1.png`, `morphindicatorslider-nc2.png`, `morphindicatorslider-after.png` | 0 | 6324 | yes | the fill goes from empty to about 60 % of the bar |
| MorphPosition read-out | morphPosition (105) -> 0.6 | `morphposition-read-out-nc1.png`, `morphposition-read-out-nc2.png`, `morphposition-read-out-after.png` | 0 | 101 | yes | the read-out changes from 0% to 60% |
