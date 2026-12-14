# Lane L3: FFmpeg ddagrab (monitor 0) capture

- **Confirmed by the user:** 2026-12-13T23:06:00.442Z
- **Command:** `node F:\projects\iterum\specs\krate-demo-phase1\evidence\lane-l3-ffmpeg-capture.js --grabber ddagrab`
- **Step file:** `apps/krate-demo/probes/host-spike/steps/l2-l3-change-series.json` (process_start WAV moved to `F:/tmp/krate-demo-probes/P1-15/ddagrab/change-series.wav`)
- **Spike:** exit 0; probe root {"removedBySpike":true,"deletedByLauncher":false,"leftInPlace":false}
- **FR-013 listings:** `specs/krate-demo/probes/records/P1-15/ddagrab/listings.json`, outcome **identical**
- **Clock (FR-008):** 50 exchanges, offset -6350 ns, smallest round trip 44500 ns, bound 22250 ns
- **Capture:** start delay 1168.1774 ms; dropped 55, duplicated 0; ffmpeg exit 0
- **File:** 4012 frames, 60/1 fps, duration 67.834000 s, 2560 x 1600; wall clock 66.5588231 s
- **contentShares:** {"frames":4012,"black":0,"uniform":0}
- **Identical-frame share (moving interval, FR-083 Q12):** 0.6071428571428571 over 38.816 s; threshold 495 from a 2.816 s no-change interval
- **Six frames (the user's answers):** 0 %: editor; 20 %: editor; 40 %: editor; 60 %: editor; 80 %: editor; 100 %: editor
- **FR-052 editor content visible:** true (measured not black: true; all six "editor": true)
- **FR-055:** menu yes, tooltip no (interaction at 6.5 s to 46.3 s of the file)
- **SC-034 seed unchanged:** true
- **Record:** `specs/krate-demo/probes/records/P1-15/ddagrab/result.json`, `env.json`, `command.txt`; media under `F:/tmp/krate-demo-probes/P1-15/ddagrab` (paths, sizes, SHA-256 in result.json)

## Verdict

Every step completed.
