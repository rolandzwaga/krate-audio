# Lane W11: frame judgement (SC-028)

Written by `specs/krate-demo-phase11/evidence/lane-w11-window.mjs`. The main loop views each PNG and replaces `yes / no` with its answer: does the frame show
what its line says? A menu or tooltip frame is a yes only when it is drawn in the editor's own colours and font (FR-059).
SC-028 holds only when every answer is yes.

| Frame | Must show | SHA-256 | Answer | Note |
|---|---|---|---|---|
| `zoom-100/page-main.png` | the MAIN page | 33676820e606b14a19a7e611aa6561c59a21531779a4a24948cdc061403211b0 | yes | MAIN marked |
| `zoom-100/menu-anchor-waveform.png` | the Anchor Waveform menu, open and fully drawn, in the editor's own colours (panel, text, accent) and font | 191729e62b6597d31f3e5c37d4f937e18fa70f6a97831324bb1deb91e97025b8 | yes | 5 rows on panel, nothing shows through; no row under a pointer, so no accent row |
| `zoom-100/preset-browser.png` | the preset browser, open, with no preset of the user | d85764bea3ef3ef146277359d5859c1a0132435481afb7fe43222c6e6b350985 | yes | only [Factory] rows in the visible part of the list |
| `zoom-100/tooltip-core-depth.png` | the tooltip of the Depth knob beside it, not covering it, in the editor's own colours (panel, text, accent) and font | 87728ed7859ff0656aec497418be0fb7d0788e54c6671546dcf9f5cad94b2a98 | yes | below the knob, accent frame |
| `zoom-100/highlight-core-depth.png` | a bright cyan outline around the Depth knob | 5c10e65fd8158105500d3998407b10ece35800d5bdd8943e450b67a316910929 | yes |  |
| `zoom-100/highlight-harmonic-display.png` | a bright cyan outline around the harmonic display of THE MASS | dfd545d000fd521e47f95d886d516be8bc046051129015e8940c6998c1631f87 | yes |  |
| `zoom-100/highlight-behind-preset-browser.png` | the preset browser over the outline of THE MASS: dimmed in the margin, hidden behind the browser's panel | d7da5d92eb469b11af0df0a072b6cf6ab26dd5c1d1a3c92af9d0868c9d230faa | yes |  |
| `zoom-100/page-sections.png` | the ADVANCED page with the SECTIONS tab | f1fc4976f301110df3d3238987a4ff4907582ec185527a9dea0f105f1b76eeb5 | yes | ADVANCED and SECTIONS marked |
| `zoom-100/menu-character-type.png` | the Character Type menu, open and fully drawn, in the editor's own colours (panel, text, accent) and font | 5988bf5c4a8ac41451bf5f72d3a5ef3b58580c3f5f541bcf699a7fe344f7013f | yes | 6 rows on panel, nothing shows through; no row under a pointer, so no accent row |
| `zoom-100/highlight-core-spectrum.png` | a bright cyan outline around the CORE SPECTRUM section | a27ceca600ed0a63deda81774ff2ead7a68d20d41ef20c543829cc53d8338d24 | yes |  |
| `zoom-100/page-modulation.png` | the ADVANCED page with the MODULATION tab | 9d74ba4052e33b9858e74cf797e2f28b747a408876ac1216fdf3e22de9d443d5 | yes | ADVANCED and MODULATION marked |
| `zoom-100/highlight-page-modulation.png` | a bright cyan outline around the MODULATION segment of the tab strip only | 875a235b05653026ee1f6076c7ca41170b237eee8276a8a9aecb7a30c93dcadb | yes |  |
| `zoom-100/page-settings.png` | the ADVANCED page with the SETTINGS tab | c3e16c26f140dbdef8bf68bd47ed7e25d752ab9932e655106ff32a8ed7fcd4a1 | yes | ADVANCED and SETTINGS marked |
| `zoom-100/default-after-reset.png` | the MAIN page as in page-main: no popup, no tooltip, no highlight | d12b3072ad85962e324fd5d55e3c8d43dd85402c063043092421c44e25a682a4 | yes | MAIN marked; same picture as page-main |
| `zoom-150/page-main.png` | the MAIN page | 57338f4d3c5db9942598728ff9ebea032dcb1f9654bfbd4ce7f7f967ceaaa547 | yes | MAIN marked |
| `zoom-150/menu-anchor-waveform.png` | the Anchor Waveform menu, open and fully drawn, in the editor's own colours (panel, text, accent) and font | f98bf78501add572f1517d02f84fd29b9fed56046a2f29ba00731c21e1511597 | yes | 5 rows on panel, nothing shows through; no row under a pointer, so no accent row |
| `zoom-150/preset-browser.png` | the preset browser, open, with no preset of the user | ddd24cec5167a4cef53896275d93e1cc7f270fc5820ceea4de23b4ebfe83fba6 | yes | only [Factory] rows in the visible part of the list |
| `zoom-150/tooltip-core-depth.png` | the tooltip of the Depth knob beside it, not covering it, in the editor's own colours (panel, text, accent) and font | ec03e1fe32466c1de4377c9f7c5d6a0220695f437aefc9549672da2292dbb478 | yes | below the knob, accent frame |
| `zoom-150/highlight-core-depth.png` | a bright cyan outline around the Depth knob | afc1e78387f5e70bb567cc9f8ed2112e683f8edd929ea95b51b4f4227a58b5d4 | yes |  |
| `zoom-150/highlight-harmonic-display.png` | a bright cyan outline around the harmonic display of THE MASS | 65143c2e1f46b4d5aaabb710171db83542b5b4c16a17e8072729ef632d6fe3f8 | yes |  |
| `zoom-150/highlight-behind-preset-browser.png` | the preset browser over the outline of THE MASS: dimmed in the margin, hidden behind the browser's panel | 391c62a20631b3400a4863fe0b040722b722c397b4a59fa3023326aaed4aa34e | yes |  |
| `zoom-150/page-sections.png` | the ADVANCED page with the SECTIONS tab | e9ee8a3d6b1431d545eacb7671ab3cd38eac3cf249e478b7de18442418d50f28 | yes | ADVANCED and SECTIONS marked |
| `zoom-150/menu-character-type.png` | the Character Type menu, open and fully drawn, in the editor's own colours (panel, text, accent) and font | 2556c088e709c4bc27b2695b19abcc27f3b2b0018f0b7d303c7406921fc9d3e9 | yes | 6 rows on panel, nothing shows through; no row under a pointer, so no accent row |
| `zoom-150/highlight-core-spectrum.png` | a bright cyan outline around the CORE SPECTRUM section | 08405f0c2c75c32431a75a4e289d0d78f0b207533bc290a92aaba3f6b4e95c7d | yes |  |
| `zoom-150/page-modulation.png` | the ADVANCED page with the MODULATION tab | 0678409ee959de40fd5af7cfbb357eb705fe2a9bebda4a96f040df2f517d00ee | yes | ADVANCED and MODULATION marked |
| `zoom-150/highlight-page-modulation.png` | a bright cyan outline around the MODULATION segment of the tab strip only | 19fa9b8711ffa15130b1c24d5cb4b6c32cc7e3eb232c472c6b6f56d9e339ac44 | yes |  |
| `zoom-150/page-settings.png` | the ADVANCED page with the SETTINGS tab | 203b7f5c9352cb0674363dd0d8129bd2b441f2b8edb59480a81a0be9aec92d79 | yes | ADVANCED and SETTINGS marked |
| `zoom-150/default-after-reset.png` | the MAIN page as in page-main: no popup, no tooltip, no highlight | 57338f4d3c5db9942598728ff9ebea032dcb1f9654bfbd4ce7f7f967ceaaa547 | yes | MAIN marked; same picture as page-main |
