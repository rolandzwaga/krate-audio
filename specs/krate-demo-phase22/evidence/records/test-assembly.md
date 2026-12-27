# Krate Demo Phase 22: `npm run test:assembly` (T090; SC-023 to SC-026)

- **Date:** 2026-12-27, nothing heavy beside it.
- **Tools:** `ffmpeg version 9.1-full_build-www.gyan.dev`, Node v24.23.0, Vitest 5.1.2.
- **Full run:** `vitest run --config vitest.assembly.config.ts` (the command of `npm run test:assembly`, with `--reporter=verbose --silent=false` so
  that the measured values are printed): `Test Files 11 passed (11)`, `Tests 91 passed (91)`, exit 0, **253 s** wall clock.
- **Single runs, one at a time:** `presets` 43 s, `upright` 18 s, `thumbnail` 34 s, `talk-then-listen` 7 s.
- **Result:** SC-023 to SC-026 pass with the bars of the spec. No file of `src/` was changed. Two defects of `presets.test.ts` were corrected (below).

## SC-023 Presets from one set of recordings: 27 of 27

| | Bar | `youtube` | `youtube-shorts` | `instagram-reels` | `web` |
|---|---|---|---|---|---|
| Size, frame rate, codec, shape | the preset's | as wanted | as wanted | as wanted | as wanted |
| Bit rate of the sound, bit/s | within 5 % of the preset | 384 189 of 384 000 | 384 189 of 384 000 | 128 243 of 128 000 | 256 188 of 256 000 |
| Loudness, LUFS | within 1 LU | -14.14 of -14 | -14.14 of -14 | -14.28 of -14 | -16.19 of -16 |
| True peak, dBTP | at most -1 | -1.99 | -1.99 | -4.17 | -2.72 |
| Picture, ms (assembly 12 433.333) | within one frame | 12 433.333 | 12 433.333 | 12 433.333 | 12 433.333 |
| Sound, ms (assembly 12 433.000) | within one frame | 12 433.000 | 12 433.000 | 12 433.000 | 12 433.000 |
| `elst` boxes; `moov` before `mdat` | 0; yes | 0; yes | 0; yes | 0; yes | 0; yes |
| Clicks of the three voices, ms off | at most 16.7 | 0.000 each | 0.000 each | 0.000 each | 0.000 each |

- The default export of the same project has more than 0 `elst` boxes, and its clicks are 0.000 ms off.
- Positive control, `-use_editlist 0` as the only change, at 30 fps: every click is **45.334 ms early**, so the measure fails as it must (more than 16.7).

## SC-024 Upright picture: 6 of 6

| | Bar | `youtube-shorts` | `square-post` |
|---|---|---|---|
| Largest distance of an edge from the placement | 2 px | 0 px | 0 px |
| Frames with a drawn pixel outside the picture and both bands | 0 | 0 | 0 |
| Frames whose planned text is not seen in its band | 0 | 0 | 0 |

The two cases "the checks can fail" of the file pass: a picture expected 3 px further right, and bands of half the height.

## SC-025 Thumbnail: 20 of 20

| | Bar | All five presets |
|---|---|---|
| File | a JPEG of the video's size | yes |
| Frame number in the picture | 84 (FR-061) | 84 |
| Edges: left, top, right, bottom | 2 px | 0, 0, 0, 0 px, also with the long title |
| Drawn pixels beside the picture, below the top quarter | 0 | 0 |
| Title of 128 characters | the lines join to the whole title, each line's box holds drawn pixels | yes |

## SC-026 Voice, then sound: 3 of 3

| | Bar | Left | Right |
|---|---|---|---|
| Level at 3000 Hz after the wait | | -21.78 dBFS | -21.78 dBFS |
| From 10 ms after the wait's planned end to 300 ms after the voice (199 windows): the least distance under it | at least 60 dB | 85.45 dB | 85.45 dB |
| From 10 ms after the planned start (398 windows): the largest distance from the gain curve | at most 1 dB | 0.004 dB | 0.004 dB |

## Reds and corrections

The first run of `presets.test.ts` had 5 reds of 27. The other three files were green in their first run.

1. **Bit rate, all four presets:** 350 920 (`youtube`, `youtube-shorts`; -8.6 %), 114 401 (-10.6 %) and 231 389 (-9.6 %) bit/s.
   - The application gives the encoder the right rate (`-b:a 384000`, read from the call). The generated sound was the cause: one steady tone, the
     same in both channels. With a different tone in each channel `youtube` still read 362 087 (-5.7 %).
   - The packets of that file show where it is lost: the first second has 197 kbit/s, all later ones 376 to 385 except the second one (320). FFmpeg's rate control climbs
     slowly on steady tones. Noise is at the target from the third packet on. The trim of 1024 samples is not the cause: the same samples read 374 619
     without a trim, 359 819 with 256, 361 961 with 1024 and 379 992 with 2048.
   - Correction, in the test: the plugin's sound of this file is now white noise at -20 dBFS RMS, another one in each channel. **The bar is
     unchanged.** The default export and the presets still read the same files.
   - **What this means for a real video:** on sparse, steady material the rate can stay under the preset's. The slow start weighs less in a longer
     video, but a sound that is the same in both channels stays 5 to 14 % under at 256 and 384 kbit/s for steady tones (at most 0.8 % for noise; generated sounds of 12.4 s). Lane E22 has the same bar on a real
     recording. A red there on such a sound is this effect and not a wrong argument. `-aac_ms 0` would reach the rate for tones too; it was not added,
     because it only makes the encoder spend bits on a channel difference that is not there.
2. **Positive control:** the render was refused, `the duration of the audio stream is 12.504000, expected 12.433333 (seconds, within 33.3 ms)`.
   - The test expected the application's own check to accept this file; it does not, because the late start of the sound lengthens its track. The
     application is right.
   - Correction, in the test: the file is copied when FFmpeg has written it and before the check. The case now also asserts the refusal (`check_failed`,
     the duration of the audio stream), and measures the copy. The assembly is still compared with the default export's.

`thumbnail.test.ts` prints the frame number and the edge distances now; no assertion changed. The fake FFmpeg needed no change.

## Each file can fail

One wrong value planted in `src/assembly/`, one file run, then the source restored (its hash compared):

| File | Planted | Red |
|---|---|---|
| `presets` | `audio.ts`: 0 samples trimmed in place of 1024 | 15 of 27. Clicks 21.333 ms late at 30 fps (bar 16.7); at 60 fps the application's own check refuses the file |
| `upright` | `graph.ts`: the picture 3 px further right (`pad` rounds to 2 px for 4:2:0) | 2 of 6, drawn pixels outside the picture and the bands. The edges read 2 px, which the bar allows; the file's own case shows that 3 px fail |
| `thumbnail` | `thumbnail.ts`: the next frame | 5 of 20, frame 85 in place of 84 |
| `talk-then-listen` | `mix.ts`: the sound after a hold 20 ms early | 2 of 3, 4.92 dB in place of 60; 61.6 dB from the curve in place of 1 |

It runs again only when `src/assembly/` or `src/narration/fit.ts` changes.
