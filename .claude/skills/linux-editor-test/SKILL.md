---
name: linux-editor-test
description: Run a plugin's real editor on Linux inside WSL and drive it by mouse and keyboard, with screenshots — the VST3 SDK editorhost on a virtual X screen (Xvfb), clicks through xdotool, captures through ImageMagick. Use to reproduce or verify a Linux-only UI bug (VSTGUI's GenericOptionMenu, X11 run loop, popups, focus, redraw) that a Windows host or a headless test frame cannot show, e.g. "the dropdowns work but have no effect" on CachyOS / Ubuntu / Bitwig on Linux. Proves a diagnosis on the old build and the fix on the new one.
---

# Linux Editor Test (WSL + Xvfb + editorhost)

A headless test frame has no platform frame, so anything VSTGUI does through the platform on Linux (its drawn
`GenericOptionMenu`, the X11 run loop, popups) is invisible to the Catch2 suites and to a Windows host. This runs the
plugin's real editor on a virtual X screen in WSL and drives it like a user. First used 2026-11-29: the Gradus
sequencer dropdowns lost every pick on Linux; the old build reproduced it, the fixed build took all five picks.

Never shut down or restart WSL (the user runs it in other sessions; a hook blocks it).

## 1. Build the plugin for Linux

`~/lin-verify` is the Ninja Release tree of `/mnt/f/projects/iterum` (sources read from the Windows checkout, so the
working tree's edits are what gets built). One plugin, incremental, in the background (minutes):

```bash
wsl -e bash -lc 'cmake --build ~/lin-verify --parallel 4 --target Gradus > ~/lin-verify-gradus.log 2>&1; echo "BUILD EXIT $?"'
```

The bundle lands at `~/lin-verify/VST3/Release/<Plugin>.vst3`; the host is `~/lin-verify/bin/Release/editorhost`
(SDK hosting examples are ON in that tree). For a "before" run, build a pre-fix commit in a separate tree, or use an
older bundle (a Nov 25 Gradus is at `~/gcb/VST3/Release/Gradus.vst3`).

## 2. Start the screen and the host (one WSL session, background task)

```bash
wsl -e bash -lc 'bash /mnt/f/projects/iterum/.claude/skills/linux-editor-test/run-host.sh /mnt/f/tmp/le/host.log ~/lin-verify/bin/Release/editorhost ~/lin-verify/VST3/Release/Gradus.vst3'
```

Run it with `run_in_background: true`. `run-host.sh` (next to this file) starts `Xvfb :99 -noreset`, creates the
`_XEMBED_INFO` atom editorhost insists on, runs the host, then stops the screen when the host exits.

Wait for the editor window (it opens at 0,0, so screen coordinates are editor coordinates):

```bash
wsl -e bash -lc 'export DISPLAY=:99; for i in $(seq 1 40); do ids=$(xdotool search --onlyvisible --name ".+" 2>/dev/null); [ -n "$ids" ] && break; sleep 1; done; for id in $ids; do xwininfo -id $id | grep -E "Width|Height"; done; import -window root /mnt/f/tmp/le/screen-0.png'
```

Then Read `F:\tmp\le\screen-0.png` and pick coordinates from it.

## 3. Drive it

Each step from its own `wsl -e bash -lc '... export DISPLAY=:99; ...'` call:

| Action | Command |
|---|---|
| click | `xdotool mousemove X Y click 1` |
| right-click | `xdotool mousemove X Y click 3` |
| drag | `xdotool mousemove X Y mousedown 1 mousemove X2 Y2 mouseup 1` |
| key | `xdotool key Escape` (`Return`, `Tab`, `ctrl+z`) |
| screenshot | `import -window root /mnt/f/tmp/le/shot.png` |
| zoom on a region | `convert shot.png -crop WxH+X+Y crop.png` |

Wait ~1.5 s after a click before the screenshot (VSTGUI's menus animate). Crops are easier to read than full shots.

## 4. Stop

```bash
wsl -e bash -lc 'pkill -x editorhost'
```

Never `pkill -f <path>`: the pattern matches the `bash -lc` command line itself and kills the caller (exit 15). A
leftover screen: `pgrep -a Xvfb`, then `kill <pid>`.

## Pitfalls (each cost a round)

- **"_XEMBED_INFO does not exist", then a segfault at exit:** the atom was missing. editorhost aborts and its teardown
  unloads the plugin mid-shutdown; it is not a plugin crash. `run-host.sh` prevents it.
- **The atom vanished although xprop succeeded:** Xvfb without `-noreset` resets when its last client disconnects.
- **"unable to open X server :99":** the screen died with the WSL session that started it; start screen and host
  together through `run-host.sh` in one background task.
- **Carla is no shortcut here:** `carla-single` needs a JACK server (not installed; sudo needs a password), and Carla's
  Python backend (`/usr/share/carla/carla_backend.py`, Dummy driver, rack mode, internal transport) loads the plugin
  but segfaults inside `carla_show_custom_ui` before any plugin code runs.
- `F:\tmp` is wiped by `tools/clean-test-output.js`; keep nothing there that must survive.
