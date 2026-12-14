# Lane L3: FFmpeg ddagrab (monitor 0) capture

- **Confirmed by the user:** 2026-12-14T22:22:41.725Z
- **Command:** `node F:\projects\iterum\specs\krate-demo-phase1\evidence\lane-l3-ffmpeg-capture.js --grabber ddagrab`
- **Step file:** `apps/krate-demo/probes/host-spike/steps/l2-l3-change-series.json` (process_start WAV moved to `F:/tmp/krate-demo-probes/P1-15/ddagrab/change-series.wav`)
- **Spike:** exit 0; probe root {"removedBySpike":true,"deletedByLauncher":false,"leftInPlace":false}
- **FR-013 listings:** `specs/krate-demo/probes/records/P1-15/ddagrab/listings.json`, outcome **identical**
- **Clock (FR-008):** 50 exchanges, offset -7050 ns, smallest round trip 55500 ns, bound 27750 ns
- **Capture:** start delay 1680.1542 ms; dropped 72, duplicated 0; ffmpeg exit 0
- **File:** 3986 frames, 60/1 fps, duration 67.834000 s, 2560 x 1600; wall clock 66.6249035 s
- **contentShares:** {"frames":3986,"black":0,"uniform":0}
- **Identical-frame share (moving interval, FR-083 Q12):** 0.6822801590808661 over 38.316 s; threshold 21 from a 2.316 s no-change interval
- **Six frames (the user's answers):** 0 %: editor; 20 %: editor; 40 %: editor; 60 %: editor; 80 %: editor; 100 %: editor
- **FR-052 editor content visible:** true (measured not black: true; all six "editor": true)
- **FR-055:** menu yes, tooltip yes (interaction at 6.6 s to 35.9 s of the file)
- **SC-034 seed unchanged:** true
- **Record:** `specs/krate-demo/probes/records/P1-15/ddagrab/result.json`, `env.json`, `command.txt`; media under `F:/tmp/krate-demo-probes/P1-15/ddagrab` (paths, sizes, SHA-256 in result.json)

## Verdict

Every step completed.
