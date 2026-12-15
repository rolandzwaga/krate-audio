# Lane L3: FFmpeg ddagrab (monitor 0, editor rectangle) capture

- **Confirmed by the user:** 2026-12-15T11:20:20.963Z
- **Command:** `node F:\projects\iterum\specs\krate-demo-phase1\evidence\lane-l3-ffmpeg-capture.js --grabber ddagrab --crop`
- **Step file:** `apps/krate-demo/probes/host-spike/steps/l2-l3-change-series.json` (process_start WAV moved to `F:/tmp/krate-demo-probes/P1-15/ddagrab-crop/change-series.wav`)
- **Spike:** exit 0; probe root {"removedBySpike":true,"deletedByLauncher":false,"leftInPlace":false}
- **FR-013 listings:** `specs/krate-demo/probes/records/P1-15/ddagrab-crop/listings.json`, outcome **identical**
- **Clock (FR-008):** 50 exchanges, offset -4000 ns, smallest round trip 35600 ns, bound 17800 ns
- **Capture:** start delay 1130.0759 ms; dropped 2, duplicated 0; ffmpeg exit 0
- **File:** 4034 frames, 60/1 fps, duration 67.500000 s, 960 x 600; wall clock 66.6043915 s
- **contentShares:** {"frames":4034,"black":0,"uniform":0}
- **Identical-frame share (moving interval, FR-083 Q12):** 0.8136030994403788 over 38.866 s; threshold 39 from a 2.866 s no-change interval
- **Six frames (the user's answers):** 0 %: editor; 20 %: editor; 40 %: editor; 60 %: editor; 80 %: editor; 100 %: editor
- **FR-052 editor content visible:** true (measured not black: true; all six "editor": true)
- **FR-055:** menu yes, tooltip yes (interaction at 6.6 s to 26.4 s of the file)
- **Crop (--crop):** client rectangle {"x":9,"y":38,"w":960,"h":600} on monitor 0 (physical pixels, window dpi 120); unchanged after the capture: true
- **SC-034 seed unchanged:** true
- **Record:** `specs/krate-demo/probes/records/P1-15/ddagrab-crop/result.json`, `env.json`, `command.txt`; media under `F:/tmp/krate-demo-probes/P1-15/ddagrab-crop` (paths, sizes, SHA-256 in result.json)

## Verdict

Every step completed.
