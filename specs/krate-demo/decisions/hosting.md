# Hosting decision record — Krate Demo Phase 1

This record replaces the roadmap's starting comparison (`specs/Krate-demo-roadmap.md`, "Dedicated host versus existing
host (plan §7.1)") with the measured one (FR-071). Every Option A cell cites a `P1-NN` entry of
`specs/krate-demo/probes/results.md`, a repo `file:line` or a doc URL with its version; "not verified" is not allowed
there. Every Option B cell cites a doc URL with its version (Carla: also a source URL at a tag or commit), or reads
`not verified: <reason>`. The in-process extension row reads `has` or `has not` with a URL (FR-084). Rulings take their
verdicts under FR-083; Q1's `**Mechanism:**` is used only for the verdict `open for the user`. `apps/krate-demo/probes/checks/check-records.mjs` (FR-072) checks this layout.

Draft of 2026-12-13 (task T053): the Option B columns are copied verbatim from `specs/krate-demo/probes/records/P1-24/reaper.md`
(T037) and `specs/krate-demo/probes/records/P1-24/carla.md` (T038); the Option A cells and the research answers cite
the headless entries of T051 and repo files re-opened for this draft. A cell, answer or ruling that waits for a lane
reads `pending: L<n>`; the main loop fills it at "records close" (`specs/krate-demo-phase1/evidence/lanes.md`). Records close ran on 2026-12-14: every lane cell, answer and ruling is filled from the lane entries of results.md; D1 waits for the user's Q1 decision.

## Criteria (plan §7.1)

| Criterion | Option A: dedicated host | Option B: REAPER | Option B: Carla |
|---|---|---|---|
| VST3 support and licensing | The spike loaded Profundum (class 94C64960F7E844BEB439A0F395AF84C9, sdkVersion "VST 3.8.1") from the build tree with the vendored hosting classes (P1-01); the SDK is 3.8.1 (`extern/vst3sdk/pluginterfaces/vst/vsttypes.h:27`) under the MIT licence (`extern/vst3sdk/LICENSE.txt:1`); libraries compared in P1-25 | REAPER v7.86 hosts VST3: TrackFX_AddByName takes the type prefix "VST3:" and TrackFX_SetPreset takes full .vstpreset paths "for VST3 plug-ins" (https://www.reaper.fm/sdk/reascript/reascripthelp.html, REAPER v7.86). REAPER itself is commercial: "60 days of evaluation free, with full functionality", then "$60 : discounted license" or "$225 : commercial license" (https://www.reaper.fm/purchase.php, read 2026-12-13, site at v7.86). The extension SDK headers carry a zlib-style permissive licence (https://github.com/justinfrankel/reaper-sdk/blob/61cc0d4ada1e4d8438186ed8ba5e5f9d72b148b9/sdk/LICENSE). | VST3 supported ("LADSPA, DSSI, LV2 and VST2, VST3 and AU plugin formats", https://github.com/falkTX/Carla/blob/v2.5.10/README.md); licence GPL-2.0-or-later ("licensed under the GNU General Public License, version 2 or later", same README; the API header carries the GPL "version 2 of the License, or any later version" notice, https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/CarlaHost.h#L5-L8). Two VST3 code paths exist: JUCE's VST3 hosting when built with `USING_JUCE` (always on macOS and Windows builds, https://github.com/falkTX/Carla/blob/v2.5.10/source/Makefile.deps.mk#L344-L349), unless the environment variable `CARLA_DO_NOT_USE_JUCE_FOR_VST3` is set, else Carla's own `CarlaPluginVST3` (https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/plugin/CarlaPluginVST3.cpp#L2537-L2551). Controlling it from outside (OSC) does not link GPL code into Krate Demo; linking `libcarla` would make the linking program GPL-2.0-or-later (see P1-25). |
| Cross-platform support | Measured on Windows only in this phase (Windows build 10.0.26200, P1-01); the SDK's editorhost sample carries the Windows, macOS and Linux platform layers (`extern/vst3sdk/public.sdk/samples/vst-hosting/editorhost/source/platform/win32/platform.cpp:148`, `extern/vst3sdk/public.sdk/samples/vst-hosting/editorhost/source/platform/mac/platform.mm:213`, `extern/vst3sdk/public.sdk/samples/vst-hosting/editorhost/source/platform/linux/platform.cpp:195`); macOS and Linux are measured in Phase 21 (`specs/Krate-demo-roadmap.md:1818`) | v7.86 is offered for Windows (x64, 32-bit, arm64ec BETA), macOS (Universal, 64-bit Intel, 32-bit Intel) and Linux (x86_64, i686, aarch64, armv7l) (https://www.reaper.fm/download.php, v7.86, 2026-11-13). Whether the ReaScript, OSC and web-remote paths behave the same on each OS is not stated on that page and was not measured (https://www.reaper.fm/download.php). | "Linux, macOS and Windows as first-class platforms" (https://kx.studio/Applications:Carla, version 2.5.10 for Windows and macOS; that page's Linux download links point to 2.2.0); per-OS audio drivers in the engine factory: ALSA, CoreAudio, ASIO, DirectSound, WASAPI via JUCE, plus JACK (https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/engine/CarlaEngine.cpp#L318-L356). |
| Parameter automation / control access | A host set is one IParameterChanges point in the next block plus IEditController::setParamNormalized, both on the ui thread, addressed by ParamID, readback within 1e-6 for parameters 100, 1 and 105 (P1-03); one uploaded schedule applied 26 of 26 entries on their scheduled sample, 0 mismatched (P1-07, record p1-32-schedule); render pairs of FR-031 check 2 in P1-04 | ReaScript TrackFX_SetParamNormalized(track, fx, param, value) sets a normalized value addressed by FX index and parameter index, not by VST3 ParamID; TrackFX_GetParamIdent and TrackFX_GetParamFromIdent map a parameter to an "identifying string", and the page does not say whether that string is the VST3 ParamID (https://www.reaper.fm/sdk/reascript/reascripthelp.html, REAPER v7.86; https://github.com/justinfrankel/reaper-sdk/blob/61cc0d4ada1e4d8438186ed8ba5e5f9d72b148b9/sdk/reaper_plugin_functions.h#L7765). The page gives this call no sample or block timing; timed changes would be written as FX envelopes, GetFXEnvelope plus InsertEnvelopePoint (https://github.com/justinfrankel/reaper-sdk/blob/61cc0d4ada1e4d8438186ed8ba5e5f9d72b148b9/sdk/reaper_plugin_functions.h#L1787). OSC: the shipped OSC surface maps the FX_PARAM_VALUE pattern to TrackFX_SetParamNormalized (https://github.com/justinfrankel/reaper-sdk/blob/61cc0d4ada1e4d8438186ed8ba5e5f9d72b148b9/reaper-plugins/reaper_csurf/csurf_osc.cpp#L2468-L2520), with the messages defined by .ReaperOSC pattern files (https://www.reaper.fm/sdk/osc/osc.php, v7.86). Web remote: SET/TRACK covers VOL, PAN, WIDTH, MUTE, SOLO, FX (enable), RECARM, RECMON, SEL and SEND, no FX parameter (https://github.com/justinfrankel/reaper-sdk/blob/61cc0d4ada1e4d8438186ed8ba5e5f9d72b148b9/reaper-plugins/reaper_csurf/csurf_www.cpp#L222-L330). | out of process, OSC `/<name>/<pluginId>/set_parameter_value` with types `if` (parameter index, value) calls `plugin->setParameterValue(index, value, ...)` (https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/engine/CarlaEngineOscHandlers.cpp#L680-L692, path parsing #L100-L160, method table #L168-L203); in process, the C API `carla_set_parameter_value(handle, pluginId, parameterId, value)` where `parameterId` is the "Parameter index" (https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/CarlaHost.h#L1000-L1007). Neither carries a sample offset or a block number, so the change lands at a block the caller does not choose; addressing is by Carla's parameter index, not the VST3 `ParamID`. OSC is enabled and its TCP/UDP ports set by `ENGINE_OPTION_OSC_ENABLED` / `ENGINE_OPTION_OSC_PORT_TCP` / `ENGINE_OPTION_OSC_PORT_UDP` (https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/CarlaBackend.h#L1412-L1434). |
| MIDI injection | Three notes on the sample clock, onsets 48, 96 and 48 samples after their scheduled samples, rise 89.92 to 90.53 dB, in both runs (P1-07); the onsets of the two runs equal and the two WAVs null at >= 300 dB (P1-08) | StuffMIDIMessage(mode, msg1, msg2, msg3) "Stuffs a 3 byte MIDI message into either the Virtual MIDI Keyboard queue, or the MIDI-as-control input queue, or sends to a MIDI hardware output", with no time argument (https://www.reaper.fm/sdk/reascript/reascripthelp.html, REAPER v7.86; https://github.com/justinfrankel/reaper-sdk/blob/61cc0d4ada1e4d8438186ed8ba5e5f9d72b148b9/sdk/reaper_plugin_functions.h#L6704). OSC VKB_MIDI_NOTE, CC, PITCH and the rest go into the same keyboard queue (https://github.com/justinfrankel/reaper-sdk/blob/61cc0d4ada1e4d8438186ed8ba5e5f9d72b148b9/reaper-plugins/reaper_csurf/csurf_osc.cpp#L2849-L2907). Timed notes would be written into the project as a MIDI item, CreateNewMIDIItemInProj plus MIDI_InsertNote at PPQ positions (https://github.com/justinfrankel/reaper-sdk/blob/61cc0d4ada1e4d8438186ed8ba5e5f9d72b148b9/sdk/reaper_plugin_functions.h#L5019); the timing of the live queue is not documented (https://www.reaper.fm/sdk/reascript/reascripthelp.html). | OSC `note_on` (types `iii`: channel, note, velocity) and `note_off` call `sendMidiSingleNote` (https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/engine/CarlaEngineOscHandlers.cpp#L766-L779); C API `carla_send_midi_note(handle, pluginId, channel, note, velocity)`, velocity 0 = note-off, with no time argument (https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/CarlaHost.h#L1111-L1121). The note is appended to a queue (https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/plugin/CarlaPlugin.cpp#L2361-L2374); the native VST3 path drains it only when `extNotes.mutex.tryLock()` succeeds and writes each event zeroed apart from channel, pitch and velocity, so its sample offset is 0 (https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/plugin/CarlaPluginVST3.cpp#L1396-L1424): timing is block-quantised and a failed `tryLock` defers it to a later block, so deterministic note timing is not available through either route. |
| Plugin state / preset loading | PresetFile::loadPreset (`extern/vst3sdk/public.sdk/source/vst/vstpresetfile.h:186`) returned true for two Profundum presets and false for a Membrum preset, which left the state unchanged (P1-10); set_state, preset and recreate reset routes (P1-11); a non-automatable parameter set and read back (P1-12) | TrackFX_SetPreset "Activate a preset with the name shown in the REAPER dropdown. Full paths to .vstpreset files are also supported for VST3 plug-ins." (https://www.reaper.fm/sdk/reascript/reascripthelp.html, REAPER v7.86; https://github.com/justinfrankel/reaper-sdk/blob/61cc0d4ada1e4d8438186ed8ba5e5f9d72b148b9/sdk/reaper_plugin_functions.h#L7781). TrackFX_GetNamedConfigParm / TrackFX_SetNamedConfigParm read and write "vst_chunk[_program] : base64-encoded VST-specific chunk" (https://github.com/justinfrankel/reaper-sdk/blob/61cc0d4ada1e4d8438186ed8ba5e5f9d72b148b9/sdk/reaper_plugin_functions.h#L7695). A .vstpreset passed on the command line is applied to a new track, "supported since build 6.43" (https://github.com/ReaTeam/Doc/blob/a282e2a121b4459a7770bdb629f630289378df31/REAPER-CLI.md, a community transcription of REAPER's own command-line help). | over OSC only `set_program` / `set_midi_program`; `set_custom_data` and `set_chunk` are stubs that return 0 ("TODO", https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/engine/CarlaEngineOscHandlers.cpp#L192-L199). The C API has `carla_load_plugin_state` (Carla's own plugin-state file), `carla_load_project` and `carla_set_chunk_data` (https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/CarlaHost.h#L515-L519, #L680-L686, #L1083-L1089). The native `CarlaPluginVST3::setChunkData` is commented out at this tag (https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/plugin/CarlaPluginVST3.cpp#L720-L724); the JUCE path implements it with `setStateInformation` (https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/plugin/CarlaPluginJuce.cpp#L428-L438). The string `vstpreset` occurs in neither `CarlaHost.h` nor `CarlaPluginVST3.cpp` nor `CarlaPluginJuce.cpp` at the tag, so `.vstpreset` loading is not offered (same three URLs). |
| Audio routing and capture | The host writes its own WAV: 48000 Hz, 2 channels, format tag 3, 32 bit, frames = blocks x 256 (P1-02); two runs null at >= 300 dB on both channels (P1-08); the device, virtual-device and OBS routes are documented in P1-09; L2 assessed the OBS route (FR-050 item 2): the spike plays to no device, so OBS had no audio of it to capture (P1-14), and the WAV started 9901.931633 ms before the OBS video in that run, a per-run origin gap with a spread of 0.4819999999999709 ms over 20 changes (P1-17) | an offline render to a file is documented: "-renderproject filename.rpp : render project and exit" (https://github.com/ReaTeam/Doc/blob/a282e2a121b4459a7770bdb629f630289378df31/REAPER-CLI.md), with the target set through GetSetProjectInfo_String keys RENDER_FILE, RENDER_PATTERN and RENDER_FORMAT (https://github.com/justinfrankel/reaper-sdk/blob/61cc0d4ada1e4d8438186ed8ba5e5f9d72b148b9/sdk/reaper_plugin_functions.h#L3135, REAPER v7.86 API). Whether an offline render is repeatable sample for sample, and a real-time capture route beside the recorded window, are not documented on these pages (https://www.reaper.fm/sdk/reascript/reascripthelp.html). | output goes to an engine audio driver chosen by `ENGINE_OPTION_AUDIO_DRIVER` / `ENGINE_OPTION_AUDIO_DEVICE` (https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/CarlaBackend.h#L1400-L1410), or a "Dummy" driver (https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/engine/CarlaEngine.cpp#L323-L324); `CarlaHost.h` at the tag exports no offline-render, freewheel or record-to-file function (its only `render` export is `carla_render_inline_display`, https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/CarlaHost.h#L937), so capture would be a device or loopback route outside Carla, as P1-09 examines. |
| Window management | The host owns the editor window: the spike opened Profundum's editor in its own window (VSTSDK WindowClass, client 960 x 600, a known title), read its client size and the monitor scale 1.25, never forwarded that scale, and set the content scale to 1.0 and 2.0 itself, with kResultOk each time (P1-13); it captured the client area with PrintWindow and the editor was visible in it (P1-04, `apps/krate-demo/probes/host-spike/src/client_capture.cpp:178`) | TrackFX_Show "showflag=... =2 for hide floating window(index valid), =3 for show floating window (index valid)" and TrackFX_GetFloatingWindow "returns HWND of floating window for effect index, if any" (https://github.com/justinfrankel/reaper-sdk/blob/61cc0d4ada1e4d8438186ed8ba5e5f9d72b148b9/sdk/reaper_plugin_functions.h#L7797, REAPER v7.86 API). The v7.86 API page has no function that sets that window's position, size or focus (searched for "SetWindowPos" and "window position"), so anything beyond show and hide would need the OS window API on the returned HWND, which the cross-platform rule forbids for Krate code (https://www.reaper.fm/sdk/reascript/reascripthelp.html). | `carla_show_custom_ui`, `carla_set_custom_ui_title` and `carla_embed_custom_ui` ("very experimental and subject to change") (https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/CarlaHost.h#L1124-L1142), plus `ENGINE_OPTION_UIS_ALWAYS_ON_TOP` (default yes) and `ENGINE_OPTION_FRONTEND_WIN_ID` (parent window for plugin UIs) (https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/CarlaBackend.h#L1359-L1363, #L1484-L1487); no export sets a plugin window's position or size (the only `_pos` export is `carla_patchbay_set_group_pos`, a patchbay canvas position, https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/CarlaHost.h#L569), and there is no OSC method for the UI (https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/engine/CarlaEngineOscHandlers.cpp#L168-L203). |
| Headless or unattended operation | A window-mode run completes with nobody at the machine and on a locked workstation: in the hands-off run and in the run made while the session was locked (Winlogon lock 23:54:09, unlock 00:00:06), the spike exited 0, the WAV was complete (3289344 and 3287040 frames = blocks x 256) and OBS window capture recorded 3995 frames with the editor in all six sampled frames (P1-19); every headless probe runs from one Node command (P1-01 to P1-03, P1-07) | "reaper.exe projectfile.rpp scriptfile.lua" runs a script after loading a project "Since build 6.80", with -nosplash, -ignoreerrors, "-cfgfile file.ini : use full path for alternate resource directory" (which would keep a test off the user's own REAPER settings), -renderproject and -close with its :nosave and :exit arguments ("since 7.29") (https://github.com/ReaTeam/Doc/blob/a282e2a121b4459a7770bdb629f630289378df31/REAPER-CLI.md, community transcription, not a Cockos page). No option that runs without a main window is listed there (https://github.com/ReaTeam/Doc/blob/a282e2a121b4459a7770bdb629f630289378df31/REAPER-CLI.md). | "ways to run without audio, aka dummy driver, in order to detect leaks and memory issues" and "The backend can be running in one machine, while the frontend is in another" (https://kx.studio/Applications:Carla, version 2.5.10); a program can start the engine without the GUI through `carla_standalone_host_init` and `carla_engine_init(handle, driverName, clientName)`, and must "call carla_engine_idle() at regular intervals afterwards" (https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/CarlaHost.h#L394-L410). Unattended start, project load and exit of the Carla application itself from the command line: not verified: no documentation page states its command-line options. |
| Stability and maintainability | The client survived a simulated crash (spike exit 3235774465, detected as "channel closed") and a simulated hang (call timeout after 2000 ms, then killed), and kept both spike logs (P1-22); the host is our code on the SDK hosting classes (`extern/vst3sdk/public.sdk/source/vst/hosting/plugprovider.h:36`); SDK maintenance in P1-25 | v7.86 released 2026-11-13 (https://www.reaper.fm/download.php); the extension SDK repository head 61cc0d4 is dated 2026-11-13 (https://github.com/justinfrankel/reaper-sdk/commit/61cc0d4ada1e4d8438186ed8ba5e5f9d72b148b9). The API page itself says "NOTE: this file may not the latest version of this documentation" (https://www.reaper.fm/sdk/reascript/reascripthelp.html, REAPER v7.86). Project state lives in REAPER's .rpp and its resource directory, not in Krate code; behaviour across REAPER updates was not measured (https://www.reaper.fm/sdk/reascript/reascripthelp.html). | releases v2.5.8 (2024-01-18), v2.5.9 (2024-09-22), v2.5.10 (2025-07-31) (https://github.com/falkTX/Carla/releases/tag/v2.5.10); the README lists plugin bridges and transport sync as "In experimental phase / work in progress" (https://github.com/falkTX/Carla/blob/v2.5.10/README.md); VST3 behaviour depends on the build (JUCE or native path, row 1), and the native path still lacks `setChunkData` (row 5). One maintainer holds the copyright (https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/CarlaHost.h#L3). |
| Ease of automated testing | Every headless probe ran unattended from one Node command with machine-checked bars and recorded verdicts (P1-01 to P1-03, P1-07, P1-08, P1-10 to P1-12, P1-20 to P1-22); CI is measured by Phase 5's krate_demo_host_tests against the fixture plugin (`specs/Krate-demo-roadmap.md:971`) and Phase 4's demo-ci.yml (`specs/Krate-demo-roadmap.md:928`) | not verified: no Cockos page on CI runners or unattended licensing was found; the only licence terms stated are the 60-day evaluation and the paid licences (https://www.reaper.fm/purchase.php, read 2026-12-13). | the dummy driver exists for running "without audio" (https://kx.studio/Applications:Carla, version 2.5.10, and https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/engine/CarlaEngine.cpp#L323-L324), and the repository builds in GitHub Actions (`build.yml` badge, https://github.com/falkTX/Carla/blob/v2.5.10/README.md); a CI job would first have to install or build Carla on each OS, since it is not installed here (plan.md §5). |
| Addendum: invoke the Presentation API | In process: the host holds the plugin's IEditController (`extern/vst3sdk/public.sdk/source/vst/hosting/plugprovider.h:55`) and calls it on its ui thread (P1-03: 6 controller calls, 0 off the ui thread); the Presentation API itself is Phase 3's | only through the plugin's own cooperation: REAPER's documented VST3 interfaces hand the plugin's controller REAPER's extension API (IReaperHostApplication::getReaperApi) but hand no script or extension the plugin's IEditController; the route and its cost are the paragraph under row 12 (https://github.com/justinfrankel/reaper-sdk/blob/61cc0d4ada1e4d8438186ed8ba5e5f9d72b148b9/sdk/reaper_vst3_interfaces.h#L4-L13). | out of process, no: the OSC method table is fixed (https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/engine/CarlaEngineOscHandlers.cpp#L168-L203) and every other method goes to `plugin->handleOscMessage` (#L205-L206), whose base implementation does nothing (https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/plugin/CarlaPlugin.cpp#L2353-L2356) and which neither `CarlaPluginVST3.cpp` nor `CarlaPluginJuce.cpp` overrides (no occurrence of `handleOscMessage` in either file at the tag). In process, yes: through the mechanism of row 12. |
| In-process extension (FR-084) | Not needed: the dedicated host is itself the in-process code and owns the component and the controller (`extern/vst3sdk/public.sdk/source/vst/hosting/plugprovider.h:49`, P1-01) | has: "API functions can be called from a compiled C/C++ dynamic library that is loaded by REAPER, or at run-time by user-created ReaScripts", and "EEL2 and Lua are embedded within REAPER" (https://www.reaper.fm/sdk/reascript/reascripthelp.html, REAPER v7.86); REAPER queries its vendor interface IReaperUIEmbedInterface "from plug-in IEditController" and offers IReaperHostApplication, "available from IHostApplication in REAPER v5.02+", whose getReaperApi "Gets a REAPER Extension API function by name" (https://github.com/justinfrankel/reaper-sdk/blob/61cc0d4ada1e4d8438186ed8ba5e5f9d72b148b9/sdk/reaper_vst3_interfaces.h#L4-L20). No function in reaper_plugin_functions.h or reaper_plugin.h at 61cc0d4 hands an extension a plug-in's IEditController or FUnknown (both files searched for "IEditController" and "FUnknown": 0 hits), so the reach runs from the plugin's controller outward, as below (https://github.com/justinfrankel/reaper-sdk/blob/61cc0d4ada1e4d8438186ed8ba5e5f9d72b148b9/sdk/reaper_plugin_functions.h). | has. The backend library is a C API built to be loaded into another program's process (the Python frontend loads it with `CDLL(libName, ...)`, https://github.com/falkTX/Carla/blob/v2.5.10/source/frontend/carla_backend.py#L2614-L2621), and its C++-only accessor `carla_get_engine_from_handle` returns the `CarlaEngine*` (https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/CarlaHost.h#L396-L401, implementation https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/CarlaStandalone.cpp#L204-L209), whose `getPlugin(id)` returns the `CarlaPluginPtr` (https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/CarlaEngine.hpp#L1036-L1039); on the native VST3 path that plugin's `getExtraStuff()` returns `fV3.controller`, the plugin's `v3_edit_controller**` (https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/plugin/CarlaPluginVST3.cpp#L1981-L1989, member #L2263). |

## Research questions

### R1

A separate process on the vendored VST3 SDK hosting classes loads the plugin from an explicit build-tree path and
refuses the system VST3 folders (P1-01: Profundum loaded, every setup call on the ui thread with tresult 0 except
IAudioProcessor::setProcessing(true), -2147467263; 7 of 7 SC-005 refusal cases exit 3 with 0 module_create lines). Its
device-free process loop at 48000 / 256 processed every block of a 60 s run and wrote the WAV (P1-02: 11257 blocks,
2881792 frames); it sets parameters and sends notes on the sample clock (P1-03, P1-07, P1-08) and loads presets and
resets state (P1-10, P1-11). In window mode it opened the editor, and host-originated changes updated its custom controls with no GUI interaction (FR-031 checks 3 and 4 pass, P1-04), at a content scale the host fixed at 1.0 although the monitor is at 1.25 (P1-13).

### R2

Answered by the plan §7.1 comparison under FR-083: the in-process extension row reads `has` for REAPER and for Carla
(P1-24), so R2 goes to the user with Q1 (verdict "open for the user", below). The exit criterion Q1 also needs (SC-011)
is met (P1-04).

### R3

Of the six hosting libraries examined, only the vendored VST3 SDK 3.8.1 (MIT) fits the repo's MIT licence and its three
platforms without relicensing the demo host or buying a licence, and it is already in the tree with its hosting
classes; JUCE 9.0.7 and Tracktion Engine v3.2.0 (AGPLv3 / GPLv3 or commercial), Carla 2.5.10 (GPL-2.0-or-later) and the
Python libraries Pedalboard and DawDreamer (GPLv3) do not (P1-25).

### R4

Parameters: one IParameterChanges point at the next block (sample offset 0) plus IEditController::setParamNormalized,
readback within 1e-6 (P1-03); a timed series as one uploaded schedule, 26 of 26 entries applied on their scheduled
sample, 0 mismatched, 0 live calls between the first and the last entry (P1-07, record p1-32-schedule). MIDI: three
notes sent by the process loop on the sample clock, onsets 48, 96 and 48 samples after their scheduled samples on both
channels, rise 89.92 to 90.53 dB, spacing 88870 samples = tail 64870 + 24000 (P1-07); identical in two runs (P1-08).

### R5

Functionally yes: newline-delimited JSON-RPC over stdio and over a 127.0.0.1 socket answered 10000 of 10000 round trips
in each of the eight series (echo and echo_ui; no module, and Profundum loaded at 48000 / 256), with 0 lost, 0 late, 0
duplicated and 0 malformed (P1-20); a probe-version mismatch is refused with -32001 "probe version mismatch" and the
spike keeps running (P1-21). In the L5 run made alone, the stdio `echo` median was 32600 ns with no module and 36800 ns with Profundum loaded, the socket's 63800 ns in both conditions, and every series stayed within 224100 ns at p99 (P1-20).

### R6

A host-originated change is a point in the processor's input IParameterChanges for the next block (sample offset 0)
and IEditController::setParamNormalized on the controller, in either order (P1-03, P1-06). The component state moves
to the controller in three places, each of which Phase 5 must repeat (FR-043): after initialize, by the host itself
(IComponent::getState, 626 bytes, then IEditController::setComponentState, tresult 0, P1-01); after a state reset, by
the host itself (IComponent::setState with the stored bytes, then IEditController::setComponentState with the same 626
bytes, tresult 0, P1-11 set_state route); and inside PresetFile::loadPreset, which calls IComponent::setState and then
IEditController::setComponentState (both tresult 0, ui thread) on the component and controller the host passes it
(P1-10, P1-11 preset route; a preset of another class reaches neither call, P1-10). The live controller's values after
each preset load equal a fresh controller's readback of the resulting state (P1-10). The non-automatable list parameter
1001 is set the same way as the others (P1-12).

### R7

For host-originated sets of 100, 1 and 105 Profundum called nothing on the component handler (0 handler lines, 0
output parameter changes, P1-03). Each set of the non-automatable 1001 made it call restartComponent with flags 4
(kParamValuesChanged, `extern/vst3sdk/pluginterfaces/vst/ivsteditcontroller.h:134`) on the ui thread (P1-12). The
editor follows a host-originated set with no component-handler call: checks 3 and 4 pass for VoiceMode, MacroWeight, the MorphPosition slider and its read-out "60%" (P1-04), and the Edit Target segment button follows each set of 1001 (P1-12).

### R8

Every controller call ran on the ui thread (P1-03: 6 controller calls, 0 off the ui thread). A change reached the
processor only through process(): getState read back before the carrying block showed the old value and after it the
new one, for 100, 1 and 105 (P1-03, carrying blocks 4, 8 and 12). Preset loading ran on the ui thread while the
process loop ran (P1-10).

### R9

Host side: one value-queue point per live set, in the next block at sample offset 0. A ramp can be either form: four
MorphPosition points 64 samples apart were queued in one block (block 375, offsets 0 / 64 / 128 / 192, each applied on
its scheduled sample), and four MacroWeight points 256 samples apart went one per block (blocks 383 to 386); the
controller half ended at each ramp's last value (P1-06). The spike caps a parameter at 5 points per block (P1-06).
The only host-to-plugin edit bracket VST3 has is the optional IEditControllerHostEditing (beginEditFromHost /
endEditFromHost, `extern/vst3sdk/pluginterfaces/vst/ivsteditcontroller.h:708-718`), which no plugin under `plugins/`
implements; Profundum sent no beginEdit / performEdit / endEdit for a host set (P1-06). During a real drag of MacroWeight, Profundum sent beginEdit, 108 performEdit
(falling from 0.4950000047683716 to 0, then rising to 1; lane L1 re-run of 2026-12-15) and endEdit on the ui thread, and the spike forwarded each performEdit to the processor (P1-06). Ramps as demo actions are Phases 5 and 7.

### R10

The editor shows a host-originated change: FR-031 checks 3 and 4 pass for VoiceMode (2597 differing pixels after the change, 0 between two captures with no change), MacroWeight (104 / 0), the MorphPosition slider (6324 / 0) and its read-out (101 / 0), whose crop shows "60%" by the user's answer (P1-04). In the OBS window capture, 19 of 20 MorphPosition changes appeared in the slider rect, with a delay of median -2.050566666668601 ms and maximum 1131.4308666666693 ms including origin error, against an uncertainty budget of 138.41906666666668 ms; 17 of the 19 were already in the first frame examined, below what the method resolves (P1-05).

### R14

OBS Studio 33.0.3, driven over obs-websocket 5.7.6 alone, did everything FR-050 asks: items 1, 3, 4, 5 and 6 pass, 0 render and 0 output frames skipped over the recording, and ffprobe's 3997 frames are within 0.011927667206293312 % of wall clock x 60 (P1-14). Its window capture records the editor window only: the option menu and the tooltip, separate top-level windows, do not appear in it (P1-18). FFmpeg's gdigrab window grabber recorded 4040 frames, all uniform, so it does not see the editor on this machine; its ddagrab desktop-duplication grabber recorded the editor, the menu and the tooltip, at 2560 x 1600 with 72 frames dropped and 3986 in the file, and, cropped to the editor's 960 x 600 client rectangle, the editor, the menu and the tooltip with 2 frames dropped and 4034 in the file (P1-15). The WAV and the OBS video are offset by a per-run origin gap (-9901.931633 ms in the final L2 run, spread 0.4819999999999709 ms, budget 138.41906666666668 ms, P1-17). Q12 is overturned toward ddagrab (below).

### R15

On Windows the host-written WAV is deterministic: two runs of the same schedule gave equal onsets and a null of >= 300
dB on both channels over 898816 samples (P1-08), at 48000 Hz, 2 channels, 32-bit float, frames = blocks x 256 (P1-02).
The device, virtual-device and OBS routes run on a device clock with latency known only as a maximum, a pipe-size rule
or a manual offset (P1-09). OBS had no audio of the spike to capture, since the spike plays to no device (P1-14); other platforms are Phase 21's.

### R26

Functionally yes: a Node client drove the native spike over stdio for every headless job (P1-01 to P1-12), survived a
simulated crash and a simulated hang of the spike, detected each and kept the spike's log (P1-22), and the spike's
stdout carried only protocol in the headless session with the guard off (0 non-protocol bytes, subsystem windows-gui,
P1-21). In the window-mode session, with the editor open and the guard off, the spike wrote 0 non-protocol bytes and no console window appeared (P1-21).

### R27

Both stdio and a 127.0.0.1 socket answered every round trip (P1-20, the counts in R5); echo was answered on the ipc
thread and echo_ui on the ui thread, 10000 each per series (P1-20); the version check is in P1-21. The latency
comparison of the two transports, from the L5 run made alone: stdio was the faster, `echo` medians 32600 / 36800 ns against the socket's 63800 / 63800 ns (no module / Profundum loaded); the UI-thread hop added 28400 / 22400 ns on stdio and 11000 / 20600 ns on the socket (P1-20).

## Rulings

### Q1

**Verdict:** open for the user

**Evidence:** P1-24: the in-process extension row reads `has` for REAPER and for Carla, so under FR-083 and FR-084 Q1
is not recorded as held. The headless half of SC-010 is in P1-01, P1-02, P1-03, P1-07 and P1-08; FR-031 check 2 in
P1-04 gives MacroWeight pass (post-change null 3.0626317201124897 dB), MorphPosition pass (2.4503865847180286 dB) and
VoiceMode pass (1.4355337043844674 dB, the bar is below 20 dB; the 2026-12-15 re-run with the mode set before two
overlapping notes, `specs/krate-demo/probes/records/P1-04/p1-04-check2-voice.json`, replacing the first schedule's
47.41423382146023 dB fail), each with a pre-change null of >= 300 dB. The window
half: FR-031 checks 3, 4 and 5 pass (P1-04, P1-06), and the exit criterion SC-011 is met (P1-04).

**Mechanism:** REAPER: a Krate plugin's edit controller queries IReaperHostApplication from the host context it receives
in IPluginBase::initialize, takes GetExtState through getReaperApi and reads it on its UI thread, while a ReaScript
inside REAPER (SetExtState) or an outside process through the web remote (SET/EXTSTATE/) writes the command; it would
need a second, REAPER-only
Presentation API transport in every plugin's controller, a measurement that getReaperApi hands GetExtState to a VST3
controller in v7.86, and REAPER licensed on every recording and test machine
(https://github.com/justinfrankel/reaper-sdk/blob/61cc0d4ada1e4d8438186ed8ba5e5f9d72b148b9/sdk/reaper_vst3_interfaces.h#L4-L20,
https://www.reaper.fm/sdk/reascript/reascripthelp.html, REAPER v7.86; P1-24, `specs/krate-demo/probes/records/P1-24/reaper.md`).
Carla: a program of ours embeds Carla's backend library (C API `CarlaHost.h`) and reaches the plugin's edit controller
through `carla_get_engine_from_handle` → `CarlaEngine::getPlugin(id)` → `getExtraStuff()` on the native VST3 path; it
would need the native VST3 path, Carla's private C++ headers, plugin bridges off and GPL-2.0-or-later for the linking
program, and with all four the program is itself a host that owns the controller, Option A on Carla's engine
(https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/plugin/CarlaPluginVST3.cpp#L1981-L1989,
https://github.com/falkTX/Carla/blob/v2.5.10/source/backend/CarlaHost.h#L394-L410, Carla v2.5.10; P1-24,
`specs/krate-demo/probes/records/P1-24/carla.md`). Whether either counts against the dedicated host is the user's
decision.

### Q2

**Verdict:** held

**Evidence:** stdio
answered 10000 of 10000 round trips in each of its four series (echo and echo_ui, both conditions) with 0 lost, 0
duplicated and 0 malformed (P1-20); the headless stdout stayed clean with the guard off, 0 non-protocol bytes (P1-21);
the client survived the simulated crash and the simulated hang, detected each and kept the spike's log (P1-22). In the
window-mode session, with the editor open and the guard off, stdout carried 0 non-protocol bytes, with no mitigation
needed (P1-21). The latency figures, recorded and compared but judging nothing (DS9): stdio `echo` medians 32600 /
36800 ns against the socket's 63800 / 63800 ns, no module / Profundum loaded (P1-20).

### Q3

**Verdict:** held

**Evidence:** No Windows-specific blocker was recorded, headless (P1-01 to P1-03, P1-07, P1-08, P1-10 to P1-12,
P1-20 to P1-22) or in the window lanes L1 to L4 (P1-04, P1-13, P1-14, P1-15, P1-19). Two Windows behaviours needed
handling, and each has a working route: VSTGUI's Win32 tooltip is shown with TTM_POPUP, which needs the Common Controls
v6 manifest dependency (`apps/krate-demo/probes/host-spike/src/spike_app.cpp:32`, P1-18); and FFmpeg's gdigrab
recorded only uniform frames of the editor window, while ddagrab and OBS's window capture record it (P1-15, P1-14).
Not judged for other OSes; Phase 21.

### Q5

**Verdict:** held

**Evidence:** No probe needed another plugin format: every headless probe and every window lane (L1 to L5) hosted Profundum.vst3
through the VST3 SDK (P1-01, P1-04, P1-14, P1-15, P1-19, P1-20).

### Q12

**Verdict:** overturned

**Evidence:** Overturned toward FFmpeg ddagrab by the user's ruling of 2026-12-14 (`specs/krate-demo-phase1/spec.md`, FR-083 "Ruling 2026-12-14 (records close)"). OBS window capture passes FR-050 items 1, 3, 4, 5 and 6, skipped 0 of 4003 render and 0 of 3994 output frames (bar 0.1 %), and its 3997 frames are within 0.011927667206293312 % of wall clock x 60 (bar 0.5 %) (P1-14). The share rule is applied against the ddagrab variant of L3, because the gdigrab file's frames were all uniform (P1-15): OBS's identical-frame share 0.98875 exceeds ddagrab's 0.6822801590808661 by more than 5 points (P1-14, P1-15). ddagrab also records the option menu and the tooltip, which OBS window capture does not (P1-15, P1-18). ddagrab's whole-monitor run dropped 72 frames with 3986 in the file, above the 0.1 % bar Q12 applies to OBS, and below its wall-clock lower bound of 3997.49 frames (P1-15). Cropped to the editor's client rectangle (`video_size`, `offset_x`, `offset_y`, https://ffmpeg.org/ffmpeg-filters.html#ddagrab; lane L3c), it dropped 2 frames with 4034 in the file, 0.049554013875123884 % of 4036, inside the 0.1 % bar; its count lies between the wall-clock bounds 3996.26 and 4064.04 (the start delay of 1130.0759 ms is the span), and its identical-frame share is 0.8136030994403788, still more than 5 points below OBS's (P1-15). The shares are measured over different content (the editor rectangle, the whole monitor, OBS's 1920 x 1080 canvas), but that cannot reopen the ruling: OBS window capture does not record the option menus and tooltips a demo shows (P1-18), whatever its share (user, 2026-12-15). Open for Phase 9 (the capture controller): (1) crop or whole monitor: the editor rectangle dropped 2 frames but cuts off a menu or tooltip that reaches past the editor's edge, the whole monitor never cuts them but dropped 72 frames; a rectangle with a margin around the editor is one candidate; (2) where the rectangle comes from: the crop needs the window's screen position, which lane L3c finds by the window title outside the host protocol (`apps/krate-demo/probes/capture/window-rect.mjs`), and a moved window breaks the recording. The direct-capture candidate is noted in P1-16.

### Q15

**Verdict:** held

**Evidence:** The processor, the controller and the UI all follow an instant set of the non-automatable 1001. In the
window, the CSegmentButton at `plugins/profundum/resources/editor.uidesc:199` changed in 2596 pixels on the set to B
and in 2596 back to A, and the editor image after the return equals the one before the first set (P1-12). Headless: after an instant set of 1001 to 1 and back to 0, the processor's state (fresh-controller
readback) and getParamNormalized both returned the set value, and the controller called restartComponent with flags 4
each time (P1-12).

## Assumptions D1 to D4

- **D1:** pending: the user's Q1 decision (P1-24, Q1 above).
- **D2:** confirmed: Q2 holds; stdio carried every round trip, stdout stayed clean headless and in window mode, and the client survived a crash and a hang of the spike (P1-20, P1-21, P1-22).
- **D3:** confirmed by the headless runs: the onsets of two runs are equal for all three notes (P1-08: 48/48, 136966/136966, 273788/273788), and 26 of 26 scheduled entries were applied on their scheduled sample (P1-07, record p1-32-schedule).
- **D4:** confirmed for the host-written WAV: the device-free loop processed every block of a 60 s run with a WAV of exactly blocks x 256 frames (P1-02), and two runs null at >= 300 dB (P1-08). Paced alone, its blocks started a median 369767 ns, p99 7974034 ns and at most 18759367 ns after their due time, with 169 late blocks, each still processed and written (P1-02). OBS had no audio of the spike to capture (P1-14), and the WAV-to-video offset is a per-run origin gap that Phase 9 measures or replaces with a slate (P1-17); the other routes are documented in P1-09.
