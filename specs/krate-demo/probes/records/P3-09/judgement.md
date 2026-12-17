# Lane W frame judgement (P3-09; FR-064, SC-015)

Written by `specs/krate-demo-phase3/evidence/lane-w-window.mjs`. The main loop views each PNG and fills **Visible**
(yes / no: is the subject visible in the frame) and **Description** (one line). The frames stay in `frames/`, so the
user can re-judge any of them. A "no" on an overlay refutes DS8; a "no" on (b) fails FR-102 (FR-066 stops the run).

FFmpeg: `ffmpeg version 9.1-full_build-www.gyan.dev Copyright (c) 2000-2026 the FFmpeg developers`; ddagrab output_idx 0 (the primary monitor, window-rect.mjs regionOnMonitor).

| Frame | Subject | Kind | SHA-256 | Visible | Description |
|---|---|---|---|---|---|
| `a-popup-cropped.png` | native COptionMenu (TrackPopupMenu) (probe.native_popup) open | cropped | 6725281a137ab2234b4c75f2ce51b8c07ff87a370b5b9764b75b13b6b56de40d | yes | the native menu (Probe option 1-3, light system style) open below Native popup, inside the editor crop |
| `a-popup-whole.png` | native COptionMenu (TrackPopupMenu) (probe.native_popup) open | whole | f25a13fa48b6273d6b040fb8b489df8f4b9e264cb30444c31168e3def9202580 | yes | the same native menu below Native popup; whole-monitor ddagrab captures the TrackPopupMenu window |
| `b-popup-cropped.png` | generic in-frame menu (setupGenericOptionMenu) (probe.generic_popup) open | cropped | 4ab38b3c6f819f7a2b7e817d2bda65b026357e33ab9ff0d467c3d372d8e1ff8a | yes | the generic in-frame menu (Probe option 1-3, dark VSTGUI style) open below Generic popup |
| `b-popup-whole.png` | generic in-frame menu (setupGenericOptionMenu) (probe.generic_popup) open | whole | e088c8b68e3ffecd5f5bb83a5ff8d1056a96a17607ec6ec074cd5b69391938c3 | yes | the same generic menu below Generic popup in the editor window |
| `c-popup-cropped.png` | the fixture's in-frame overlay popup (controls.mode_popup) open | cropped | bd437441aeaafd99addd1f18b529a789b2956042c3c091aa5398ccd15fa31f22 | yes | the Mode overlay (Clean, Warm, Bright) open below Mode, drawn over the Native popup button |
| `c-popup-whole.png` | the fixture's in-frame overlay popup (controls.mode_popup) open | whole | 60d92db75243c935f22f9d008f6c67f87ce90b7543c1db14ff4bd71af3bedb43 | yes | the same Mode overlay in the editor window |
| `probe-platform-tooltip-cropped.png` | platform tooltip (IPlatformFrame::showTooltip) of controls.gain_control | cropped | 25554ee5cf4f04001be53ae946bd2519d4b1c1f286df0727268f2d6f02ccc7e9 | no | no tooltip anywhere in the editor; Win32Frame::showTooltip ends in TTM_POPUP, which shows the tip at the last mouse position, and no input is synthesised (FR-063: cannot be shown without input) |
| `probe-platform-tooltip-whole.png` | platform tooltip (IPlatformFrame::showTooltip) of controls.gain_control | whole | b59ad3f7b40965485adc2db4f4c31e51333e863bb69cb88317e57f86fc1fc53e | no | no tooltip window anywhere on the monitor; the native menu (a), also a platform window, is captured, so the tip was not shown rather than missed by the capture |
| `std-highlight-cropped.png` | highlight overlay on controls.gain_control | cropped | fa2198ba10413047536b15a592f6758712d66f788d109e6a5d843ccc83692a36 | yes | a cyan outline around the gain bar (controls.gain_control) |
| `std-highlight-whole.png` | highlight overlay on controls.gain_control | whole | 6959d85655d3977f0a0a4f1da761cdf663d01771bfc1e5ddca5a9e10d8bdea9d | yes | the same cyan outline around the gain bar |
| `std-inframe-tooltip-cropped.png` | in-frame tooltip view of controls.gain_control | cropped | 031071de961f72a9b317129895f6a4a407742c777f077424c64f9872c44b81cf | yes | the in-frame tooltip "Gain: the output level" (pale yellow) under the gain bar |
| `std-inframe-tooltip-whole.png` | in-frame tooltip view of controls.gain_control | whole | 0a7661d159ed43da2e0c848c362f6c1f97c881a81fc3858e97c984f69fee32ef | yes | the same in-frame tooltip under the gain bar |

**Main loop, 2026-12-17.** All three plugin-drawn overlays (c, the highlight, the in-frame tooltip) are captured in both kinds, so DS8 holds; (b) shows its menu, so FR-102 holds. The platform tooltip is not a DS8 overlay (DS8 names plugin-drawn overlays; FR-063 lists the platform tooltip as the probe's second realisation). Its finding is FR-063's "cannot be shown without input": VSTGUI's only code path, `Win32Frame::showTooltip` (`vstgui4/vstgui/lib/platform/win32/win32frame.cpp:467-494`), shows the tip through `TTM_POPUP` at the last mouse position, and the lane synthesises no input. Unlike P1-18's window capture, whole-monitor `ddagrab` does capture the native menu (a).
