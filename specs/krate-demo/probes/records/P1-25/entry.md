Platform: Windows only (user ruling 2026-12-15).

### P1-25 — Libraries and frameworks (R3)
- **Question:** R3 (FR-070, SC-028), plan §20 "VST hosting" item 3: which libraries or frameworks for hosting a VST3 plugin are viable, actively maintained and compatible with the repo's MIT licence (roadmap R3, `specs/Krate-demo-roadmap.md:449`; source text https://github.com/steinbergmedia/vst3sdk for the baseline)?
- **Procedure:** documentation entry (T036), read on 2026-12-13; the repo files were re-opened this session and each web fact was read from the page named on its line:
  `sed -n 20,35p extern/vst3sdk/pluginterfaces/vst/vsttypes.h`
  `head -5 extern/vst3sdk/LICENSE.txt`
  `ls extern/vst3sdk/public.sdk/source/vst/hosting/`
  `sed -n 1,3p LICENSE`
  `gh api "repos/steinbergmedia/vst3sdk/commits?per_page=1" --jq '.[0].sha+" "+.[0].commit.committer.date+" "+(.[0].commit.message|split("\n")[0])'`
  `gh api repos/juce-framework/JUCE/releases/latest --jq '.tag_name+" "+.published_at+" "+.html_url'`
  `gh api repos/falkTX/Carla/releases/latest --jq '.tag_name+" "+.published_at+" "+.html_url'`
  `gh api "repos/falkTX/Carla/commits?per_page=1" --jq '.[0].sha+" "+.[0].commit.committer.date'`
  `gh api repos/Tracktion/tracktion_engine/releases/latest --jq '.tag_name+" "+.published_at+" "+.html_url'`
  `gh api repos/spotify/pedalboard/releases/latest --jq '.tag_name+" "+.published_at+" "+.html_url'`
  `gh api repos/DBraun/DawDreamer/releases/latest --jq '.tag_name+" "+.published_at+" "+.html_url'`
  WebFetch of each `https://` page cited below.
- **Environment:** commit SHA: 50cbe77bec8f156416b479c0d339064281c5767b; module: n/a: documentation entry; class ID: n/a: documentation entry; plugin version: n/a: documentation entry; Windows build: Microsoft Windows [Version 10.0.26200.6899]; tools: gh 2.89.0 (2026-03-26), WebFetch, sed, head, ls (Git Bash)
- **Records:** this file, `specs/krate-demo/probes/records/P1-25/entry.md` (no JSON record: documentation entry, see https://github.com/steinbergmedia/vst3sdk for the baseline row).
- **Result:**
  - Repo licence and platforms: the repo is MIT (`LICENSE:1` reads "MIT License", `LICENSE:3` "Copyright (c) 2025 Roland Zwaga"), and every plugin must be fully cross-platform on Windows, macOS and Linux (`CLAUDE.md:127`); the SDK baseline it is compared with is https://github.com/steinbergmedia/vst3sdk.
  - Helper scripts and tooling in this repo are Node, not Python (`CLAUDE.md:244`, roadmap `specs/Krate-demo-roadmap.md:2185`), which matters for the two Python candidates below (https://github.com/spotify/pedalboard, https://github.com/DBraun/DawDreamer).
  - **1. VST3 SDK (vendored, the baseline).**
    - Version 3.8.1: `extern/vst3sdk/pluginterfaces/vst/vsttypes.h:26` reads `#define kVstVersionString	"VST 3.8.1"	///< SDK version for PClassInfo2`, and lines 29-31 read major 3, minor 8, sub 1 (upstream https://github.com/steinbergmedia/vst3sdk/commit/3cdf9ca5d1f5b1b21e0a86832aa4abe55607bd96).
    - Licence MIT: `extern/vst3sdk/LICENSE.txt:1` reads "MIT License", and `LICENSE.txt:3` reads "Copyright (c) 2026, Steinberg Media Technologies GmbH"; the upstream page says "VST 3 SDK is under MIT license." and "Licensing under GPLv3 and the Steinberg proprietary license is no longer available." (https://github.com/steinbergmedia/vst3sdk).
    - Hosting classes in the tree: `extern/vst3sdk/public.sdk/source/vst/hosting/` holds `module.h` with `module_win32.cpp`, `module_mac.mm` and `module_linux.cpp`, plus `plugprovider`, `hostclasses`, `connectionproxy`, `eventlist`, `parameterchanges`, `processdata`, `pluginterfacesupport` and `hostdataexchangehandler` (listing of this session; upstream https://github.com/steinbergmedia/vst3sdk).
    - Platforms on the upstream page: Windows 11 (x86, x86_64, arm64, arm64EC), Windows 8.1/10 (x86, x86_64), macOS 10.14 to 26 (x86, x86_64, Apple Silicon), iOS 13 to 26, Linux Ubuntu 24.04 LTS x86_64 (https://github.com/steinbergmedia/vst3sdk).
    - Maintenance: the latest upstream commit on `master` is 3cdf9ca5, 2026-08-11T14:14:52Z, message "VST3 SDK 3.8.1", the same version as the vendored copy (https://github.com/steinbergmedia/vst3sdk/commit/3cdf9ca5d1f5b1b21e0a86832aa4abe55607bd96).
    - Fit: MIT matches the repo's MIT licence, all three desktop platforms are listed, and the code is already vendored and built by the repo (https://github.com/steinbergmedia/vst3sdk).
  - **2. JUCE, `juce_audio_processors` plugin hosting.**
    - Version 9.0.7, published 2026-12-07T11:04:37Z (https://github.com/juce-framework/JUCE/releases/tag/9.0.7).
    - Licence: "The JUCE Framework modules are dual-licensed under the AGPLv3 and the commercial JUCE licence." and, outside AGPLv3, the JUCE 9 End User Licence Agreement applies (https://github.com/juce-framework/JUCE/blob/master/LICENSE.md).
    - Hosting API: `AudioPluginFormatManager` "maintains a list of known AudioPluginFormats", the standard formats are added with `addDefaultFormatsToManager()` or `addHeadlessDefaultFormatsToManager()`, and `createPluginInstance(const PluginDescription&, double initialSampleRate, int initialBufferSize, String& errorMessage)` returns a `std::unique_ptr<AudioPluginInstance>` (https://docs.juce.com/master/classAudioPluginFormatManager.html).
    - The README names "VST, VST3, AU, AUv3, AAX and LV2 audio plug-ins and plug-in hosts" (https://github.com/juce-framework/JUCE).
    - Platforms: deployment to macOS 10.11 (x86_64, Arm64), Windows 10 version 1607 (x86_64, x86, Arm64, Arm64EC) and mainstream Linux distributions (x86_64, Arm64/aarch64), building with C++17 (https://github.com/juce-framework/JUCE).
    - Maintenance: one line, latest release 9.0.7 on 2026-12-07, with 8.0.18-security and 7.0.15-security published the same day (https://github.com/juce-framework/JUCE/releases).
    - Fit: platforms fit; the licence does not, since a demo host linking JUCE is distributed under AGPLv3 or needs a commercial JUCE licence, against the repo's MIT (https://github.com/juce-framework/JUCE/blob/master/LICENSE.md).
  - **3. Carla, its backend library (`libcarla`, C API `CarlaHost.h`).**
    - Version 2.5.10, published 2025-07-31T18:05:01Z (https://github.com/falkTX/Carla/releases/tag/v2.5.10).
    - Licence: "licensed under the GNU General Public License, version 2 or later." (https://github.com/falkTX/Carla), and `CarlaHost.h` carries `SPDX-License-Identifier: GPL-2.0-or-later` (https://github.com/falkTX/Carla/blob/main/source/backend/CarlaHost.h).
    - Hosting API: `bool carla_add_plugin(CarlaHostHandle handle, BinaryType btype, PluginType ptype, const char* filename, const char* name, const char* label, int64_t uniqueId, const void* extraPtr, uint options)` and `void carla_set_parameter_value(CarlaHostHandle handle, uint pluginId, uint32_t parameterId, float value)` (https://github.com/falkTX/Carla/blob/main/source/backend/CarlaHost.h).
    - Formats: "LADSPA, DSSI, LV2 and VST2, VST3 and AU plugin formats" (https://github.com/falkTX/Carla).
    - Platforms: "Pre-compiled binaries are available for Linux, macOS and Windows (version 2.5.10)", while the Linux download links on that page point to 2.2.0 (https://kx.studio/Applications:Carla).
    - Maintenance: one line, latest release v2.5.10 on 2025-07-31, latest commit on `main` 97a9e074 on 2026-03-19T18:04:22Z (https://github.com/falkTX/Carla/commits/main).
    - Fit: platforms fit; the licence does not for a linked host, since linking `libcarla` makes the demo host GPL-2.0-or-later, so Carla fits only as an external host controlled out of process, the Option B column examined in P1-24 (https://github.com/falkTX/Carla).
  - **4. Tracktion Engine (maintained, built on JUCE).**
    - Version v3.2.0, published 2025-05-15T10:37:59Z, with the default branch `develop` last pushed 2026-12-11T17:06:35Z (https://github.com/Tracktion/tracktion_engine/releases/tag/v3.2.0).
    - Licence: "Tracktion Engine is covered by a GPL/Commercial license.", the GPL link pointing to GPL v3; it is "supplied as a JUCE module", "utilises JUCE" and needs its own licence (https://github.com/Tracktion/tracktion_engine).
    - Platforms: macOS, Windows, Linux, Raspberry Pi, iOS and Android (https://github.com/Tracktion/tracktion_engine).
    - Fit: platforms fit; the licence does not, since it adds GPLv3-or-commercial to JUCE's AGPLv3-or-commercial (https://github.com/Tracktion/tracktion_engine).
  - **5. Spotify Pedalboard (maintained, Python, built on JUCE).**
    - Version v0.9.26, published 2026-10-07T19:48:04Z (https://github.com/spotify/pedalboard/releases/tag/v0.9.26).
    - Licence GPL-3.0, "licensed under the GNU General Public License v3"; "The core audio processing code is pulled from JUCE 6." (https://github.com/spotify/pedalboard).
    - VST3 and platforms: "Supports VST3® instrument and effect plugins on macOS, Windows, and Linux."; the README read does not mention showing a plugin's editor (https://github.com/spotify/pedalboard).
    - Fit: does not fit, since it is GPL-3.0, a Python library against the repo's Node-only tooling rule, and shows no editor in the README read (https://github.com/spotify/pedalboard).
  - **6. DawDreamer (maintained, Python, built on JUCE).**
    - Version v0.9.0, published 2026-08-12T17:01:55Z (https://github.com/DBraun/DawDreamer/releases/tag/v0.9.0).
    - Licence: "licensed under GPLv3"; "DawDreamer's foundation is JUCE", with a nanobind Python interface (https://github.com/DBraun/DawDreamer).
    - VST and platforms: VST support "with UI editing and state loading/saving", on macOS 11.0+, Windows x86_64 and Linux x86_64 or aarch64, with 64-bit Python 3.11 to 3.14 (https://github.com/DBraun/DawDreamer).
    - Fit: does not fit, since it is GPLv3 and a Python library against the repo's Node-only tooling rule (https://github.com/DBraun/DawDreamer).
- **Answer:** Of the six hosting libraries examined, only the vendored VST3 SDK 3.8.1 (MIT, `vsttypes.h:26`, `LICENSE.txt:1`) is compatible with the repo's MIT licence without relicensing the demo host or buying a licence, covers Windows, macOS and Linux, is maintained (upstream commit "VST3 SDK 3.8.1", 2026-08-11) and is already in the tree with its hosting classes (https://github.com/steinbergmedia/vst3sdk/commit/3cdf9ca5d1f5b1b21e0a86832aa4abe55607bd96).
  JUCE 9.0.7 (AGPLv3 or commercial, released 2026-12-07) is the most actively maintained alternative, and Tracktion Engine v3.2.0 builds on it, but linking either puts the demo host under AGPLv3 / GPLv3 or a commercial licence (https://github.com/juce-framework/JUCE/blob/master/LICENSE.md).
  Carla 2.5.10 (GPL-2.0-or-later, released 2025-07-31, last commit on `main` 2026-03-19) cannot be linked into an MIT host, so it remains a candidate only as the external Option B host of P1-24 (https://github.com/falkTX/Carla).
  Pedalboard and DawDreamer are GPLv3 Python libraries and fit neither the licence nor the repo's Node-only tooling (https://github.com/spotify/pedalboard, https://github.com/DBraun/DawDreamer).
  This entry answers R3 only; the Q1 verdict is taken in `hosting.md` from P1-24 and the measured entries, not here (P1-24).
