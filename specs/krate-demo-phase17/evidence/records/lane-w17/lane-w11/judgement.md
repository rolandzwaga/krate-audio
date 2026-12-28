# Lane W11: frame judgement (SC-028)

Written by `specs/krate-demo-phase11/evidence/lane-w11-window.mjs`. The main loop views each PNG and replaces `yes / no` with its answer: does the frame show
what its line says? A menu or tooltip frame is a yes only when it is drawn in the editor's own colours and font (FR-059).
SC-028 holds only when every answer is yes.

| Frame | Must show | SHA-256 | Answer | Note |
|---|---|---|---|---|
| `zoom-100/page-main.png` | the MAIN page | 33676820e606b14a19a7e611aa6561c59a21531779a4a24948cdc061403211b0 | yes |  |
| `zoom-100/menu-anchor-waveform.png` | the Anchor Waveform menu, open and fully drawn, in the editor's own colours (panel, text, accent) and font | 191729e62b6597d31f3e5c37d4f937e18fa70f6a97831324bb1deb91e97025b8 | yes |  |
| `zoom-100/preset-browser.png` | the preset browser, open, with no preset of the user | d85764bea3ef3ef146277359d5859c1a0132435481afb7fe43222c6e6b350985 | yes |  |
| `zoom-100/tooltip-core-depth.png` | the tooltip of the Depth knob beside it, not covering it, in the editor's own colours (panel, text, accent) and font | 87728ed7859ff0656aec497418be0fb7d0788e54c6671546dcf9f5cad94b2a98 | yes |  |
| `zoom-100/highlight-core-depth.png` | a bright cyan outline around the Depth knob | 5c10e65fd8158105500d3998407b10ece35800d5bdd8943e450b67a316910929 | yes |  |
| `zoom-100/highlight-harmonic-display.png` | a bright cyan outline around the harmonic display of THE MASS | b291265c0075bfaec9ae064340d6c23d75d0916645bce7cef2a46bf53ea70fe1 | yes |  |
| `zoom-100/highlight-behind-preset-browser.png` | the preset browser over the outline of THE MASS: dimmed in the margin, hidden behind the browser's panel | cac72e73cf7b3576ab2c605a78fe057f5b02f28d263fd77e144520aa7391a87b | yes |  |
| `zoom-100/page-sections.png` | the ADVANCED page with the SECTIONS tab | 0f6c19086bd6f8f60420eb7ff05934f99a4d68067d01281b679d12ea31b68f14 | yes |  |
| `zoom-100/menu-character-type.png` | the Character Type menu, open and fully drawn, in the editor's own colours (panel, text, accent) and font | c44982867864d661b094049015df039eeeb6346a4adfb9c4d70c6e1aef542a4f | yes |  |
| `zoom-100/highlight-core-spectrum.png` | a bright cyan outline around the CORE SPECTRUM section | 7d359c7d4896976224f4e39057972165684800ee982d952a2247c7886acbf6e8 | yes |  |
| `zoom-100/page-modulation.png` | the ADVANCED page with the MODULATION tab | 2845d2d3d0326246aa6dd29ccc702ce5ee4e10011cdb5ec14d05639d97df5a6e | yes |  |
| `zoom-100/highlight-page-modulation.png` | a bright cyan outline around the MODULATION segment of the tab strip only | 89a6dd3e6cc85f87a171dc98631df34af38606065349f34f7195cf934bf7f784 | yes |  |
| `zoom-100/page-settings.png` | the ADVANCED page with the SETTINGS tab | a80a7ba123851206dd11e4440835848bdf9d26155d6fb312ddccfd19c3b6f705 | yes |  |
| `zoom-100/default-after-reset.png` | the MAIN page as in page-main: no popup, no tooltip, no highlight | 55c5cb9367bc66caa999e298aeaccab241f8c0cbded8735bc1bc7706fe5759b2 | yes |  |
| `zoom-150/page-main.png` | the MAIN page | 57338f4d3c5db9942598728ff9ebea032dcb1f9654bfbd4ce7f7f967ceaaa547 | yes |  |
| `zoom-150/menu-anchor-waveform.png` | the Anchor Waveform menu, open and fully drawn, in the editor's own colours (panel, text, accent) and font | f98bf78501add572f1517d02f84fd29b9fed56046a2f29ba00731c21e1511597 | yes |  |
| `zoom-150/preset-browser.png` | the preset browser, open, with no preset of the user | ddd24cec5167a4cef53896275d93e1cc7f270fc5820ceea4de23b4ebfe83fba6 | yes |  |
| `zoom-150/tooltip-core-depth.png` | the tooltip of the Depth knob beside it, not covering it, in the editor's own colours (panel, text, accent) and font | ec03e1fe32466c1de4377c9f7c5d6a0220695f437aefc9549672da2292dbb478 | yes |  |
| `zoom-150/highlight-core-depth.png` | a bright cyan outline around the Depth knob | afc1e78387f5e70bb567cc9f8ed2112e683f8edd929ea95b51b4f4227a58b5d4 | yes |  |
| `zoom-150/highlight-harmonic-display.png` | a bright cyan outline around the harmonic display of THE MASS | 65143c2e1f46b4d5aaabb710171db83542b5b4c16a17e8072729ef632d6fe3f8 | yes |  |
| `zoom-150/highlight-behind-preset-browser.png` | the preset browser over the outline of THE MASS: dimmed in the margin, hidden behind the browser's panel | 391c62a20631b3400a4863fe0b040722b722c397b4a59fa3023326aaed4aa34e | yes |  |
| `zoom-150/page-sections.png` | the ADVANCED page with the SECTIONS tab | 9ccd3e5bd89d17c0a829fc48a74c8a5c0a506c35d654af30d675b6228c5830b1 | yes |  |
| `zoom-150/menu-character-type.png` | the Character Type menu, open and fully drawn, in the editor's own colours (panel, text, accent) and font | 738d9a055e9270a1b441a12a6c3cd08550c7b86371170045ed838cb1de7f9f34 | yes |  |
| `zoom-150/highlight-core-spectrum.png` | a bright cyan outline around the CORE SPECTRUM section | 08405f0c2c75c32431a75a4e289d0d78f0b207533bc290a92aaba3f6b4e95c7d | yes |  |
| `zoom-150/page-modulation.png` | the ADVANCED page with the MODULATION tab | 0678409ee959de40fd5af7cfbb357eb705fe2a9bebda4a96f040df2f517d00ee | yes |  |
| `zoom-150/highlight-page-modulation.png` | a bright cyan outline around the MODULATION segment of the tab strip only | 19fa9b8711ffa15130b1c24d5cb4b6c32cc7e3eb232c472c6b6f56d9e339ac44 | yes |  |
| `zoom-150/page-settings.png` | the ADVANCED page with the SETTINGS tab | 203b7f5c9352cb0674363dd0d8129bd2b441f2b8edb59480a81a0be9aec92d79 | yes |  |
| `zoom-150/default-after-reset.png` | the MAIN page as in page-main: no popup, no tooltip, no highlight | 57338f4d3c5db9942598728ff9ebea032dcb1f9654bfbd4ce7f7f967ceaaa547 | yes |  |
