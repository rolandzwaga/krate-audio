# Krate Demo user guide

Krate Demo makes a demonstration video of a VST3 plugin from one file, `demo.json`. The file says what to do and when:
set this parameter, play these notes, show this page, say this sentence. An LLM of your choice writes the file, outside
the application, from the plugin's manual and an authoring pack that the application exports. The application checks the
file, replays it on the real plugin, records the plugin's editor window and its sound, adds your voice recordings,
subtitles and titles, and makes the finished video.

This guide is for a person who has this repository on a Windows computer. Prepare once ("What you need" to "Which plugin
is loaded"), then follow the ten steps. The sections after the steps explain the parts that need more words.

Text in angle brackets is a placeholder. Put your own value in its place, without the brackets:

| Placeholder | Meaning |
|---|---|
| `<plugin>` | The plugin's name. Its folder is `plugins/<plugin>`; `name` in `plugins/<plugin>/version.json` has the right capital letters |
| `<build tree>` | The folder CMake builds in, for example `build/krate-demo` |
| `<bundle.vst3>` | The plugin you built: `<build tree>/VST3/Release/<plugin>.vst3` |
| `<projectDir>` | The folder of one demonstration. Use a new folder outside the repository |
| `<pack folder>`, `<script folder>`, `<voice folder>` | Folders of your own, outside `<projectDir>` |
| `<segment id>`, `<narration id>` | Names from `demo.json`. The report and the narration script show them |
| `<id>` | The name of a publishing preset, from the table in "Publish for a destination" |

Put a path that has a space in it in double quotes. Do not use `%` in a folder name: Windows can change it before the
application sees it. Relative paths start at the folder you are in. The commands in this guide expect that you are in the
root folder of the repository.

## What the application never does

- It contains no AI. It calls no model, neither on the network nor on your computer. The LLM runs in your own tool.
- It generates no speech. You record the voice files yourself, or make them with a tool of your own.
- It does not publish or upload anything. The result is a video file on your disk.
- It does not read the manual. You give the manual to the LLM.
- It never replays a file that has an error. There is no way around the check.

## What you need

- Windows, with a desktop you can leave alone while a demonstration is recorded.
- Node.js 24, version 24.12 or later.
- FFmpeg 9.1 or newer, with `ffmpeg.exe` and `ffprobe.exe`. Put its folder on `PATH`, or set the environment variable
  `KRATE_DEMO_FFMPEG` to the folder that holds both files. While `KRATE_DEMO_FFMPEG` is set, `PATH` is not searched.
- To build the plugin and the host: Git, CMake 3.20 or later, and Visual Studio 2022 with C++.
- An LLM tool that accepts several files and a long manual.
- A way to record or make voice files.

The plugin needs two things in this repository: a description for demonstrations, `plugins/<plugin>/demo/metadata.json`,
and a folder of example files under `apps/krate-demo/authoring/examples/`. Without them `metadata` or `export-pack`
refuses.

## Build once

Do this once on Windows, and again when the plugin or the host has changed. Run it in the root folder of the repository:

```
git submodule update --init --recursive
cd apps/krate-demo
npm ci
cd ../..
cmake -S . -B <build tree> -G "Visual Studio 17 2022" -A x64 -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF
cmake --build <build tree> --config Release --target krate_demo_host <plugin>
```

- `KRATE_PRESENTATION_API=ON` builds the plugin with the interface through which the application shows pages, opens popups
  and highlights controls. Such a build is for demonstrations only. Do not install it or give it to anyone.
- `VSTWORK_COPY_TO_VST3_FOLDER=OFF` and `VSTWORK_INSTALL_PRESETS=OFF` keep the build out of your system: without them it
  copies the plugin and its presets into the folders your music software uses.
- Use a build tree of its own, not the one you build the plugins for daily use in.

Afterwards you have three files that the commands ask for:

| What | Where |
|---|---|
| The plugin bundle, `<bundle.vst3>` | `<build tree>/VST3/Release/<plugin>.vst3` |
| The host, the program that loads the plugin | `<build tree>/bin/Release/krate_demo_host.exe` |
| The sidecar, the plugin's description for demonstrations | `plugins/<plugin>/demo/metadata.json`. It is part of the repository; the build does not make it |

## Start the application

The application is started by `apps/krate-demo/krate-demo.cmd`. Nothing has to be installed. Call it by its path:

```
apps\krate-demo\krate-demo.cmd --help
```

Or add the folder `apps\krate-demo` to your `PATH`. In PowerShell this does it for the open window:

```
$env:Path += ";$PWD\apps\krate-demo"
```

After that the lines in this guide work as they are printed: `krate-demo`, then the name of a command.
Without the `PATH` entry, write the path of `krate-demo.cmd` in place of `krate-demo`.

## Configuration files

Two files in `<projectDir>` hold settings. You write them yourself, with any text editor.

`run-configuration.json` is needed by `run`. Copy it into `<projectDir>` after `init` and before `metadata` and
`validate`:

```json
{
  "schemaVersion": 1,
  "process": { "sampleRate": 48000, "blockSize": 256, "channels": "stereo" },
  "capture": { "videoSize": { "width": 960, "height": 600 } },
  "seeds": [
    {
      "relativePath": "<vendor>/<plugin>/update_state.json",
      "content": "{\"last_check_epoch\": 0}",
      "sessionStartKeys": ["last_check_epoch"]
    }
  ]
}
```

- `videoSize` is the size of the plugin's editor in pixels, without the window's frame. Both numbers are even. When they
  are wrong, `run` stops with `size_mismatch`. The report names the folder of the attempt, and `capture-record.json` in
  that folder says which size the editor has.
- `seeds` are small settings files that the plugin finds when it starts. Every start of the plugin gets a new, empty
  settings folder, so your own settings are neither used nor changed. In that empty folder the editor of a plugin from
  this repository finds no date of its last update check. It then looks for updates on the network during the recording, and
  an update notice can get into the video. The seed above prevents this: `sessionStartKeys` names the entry that is set to
  the current time, so the last check looks as if it had just been made.
- `<vendor>` is the plugin's maker and `<plugin>` its name. For a plugin from this repository `<vendor>` is `Krate Audio`.
  A plugin of another maker keeps such a file somewhere else, or has none.

`render-configuration.json` is optional. It changes the look and the sound of the finished video. Every entry but
`schemaVersion` can be left out. The values here are the ones you get without the file, except the closing lines, which
are then the plugin's name and its maker:

```json
{
  "schemaVersion": 1,
  "openingTitleMs": 3000,
  "sectionTitleMs": 4000,
  "closingCardMs": 4000,
  "closingLines": ["Thank you for watching"],
  "drawSubtitles": true,
  "voiceLevelDb": 0,
  "pluginLevelDb": 0,
  "output": { "size": { "width": 1920, "height": 1080 }, "frameRate": 60, "codec": "h264" }
}
```

You can change this file at any time. The next `export` makes the video again. Nothing has to be recorded again.

## Which plugin is loaded

The application loads exactly the plugin whose path you give to `init` with `--module`. It never searches your computer for
plugins, and it refuses a path in one of the system's VST3 folders. Give it the bundle from your build tree. One project
belongs to one plugin; for another plugin make another project.

When you have built the plugin again, run `metadata` and then `validate` again. All recordings are then stale, because they
show the old build, and have to be made again with `run`. For a new version of the plugin follow "After an update of the
plugin".

## Prepare the desktop

`run` records the real editor window from the screen, in real time. Before you start it:

- unlock the computer, and make sure that it does not lock itself or switch the screen off during the recording;
- turn notifications off (Do Not Disturb), because a message in front of the editor gets into the video. The warning
  `notifications_not_suppressed` can appear although Do Not Disturb is on. It does not stop the run;
- make sure that the whole editor fits on the main screen.

During the run leave the mouse and the keyboard alone. The mouse pointer is not recorded, but a click or a movement over
the editor can change what it shows.

## The ten steps

Steps 2 to 4 happen outside the application, in your own LLM tool. You can come back to a project at any time. This
command shows what is there, what is missing and what is stale, and changes nothing:

```
krate-demo status <projectDir>
```

If a command says `lock_held`, another command is working on the same project. Wait until it has ended. The message also
says what to do when no other command is running.

### Step 1: Select a plugin

**Who:** you choose the plugin; the application does the work.

**Command:** first make the project:

```
krate-demo init <projectDir> --module <bundle.vst3>
```

Now copy your `run-configuration.json` into `<projectDir>` (see "Configuration files"). Then read the plugin's data and
write the authoring pack:

```
krate-demo metadata <projectDir> --host <build tree>/bin/Release/krate_demo_host.exe --sidecar plugins/<plugin>/demo/metadata.json
krate-demo export-pack <projectDir> --out <pack folder>
```

**What you see:** `init` prints `initialised` with the project folder and the plugin. `metadata` prints the plugin's name
and version and how many parameters, pages, features and presets it has. `export-pack` prints the name of the pack, a
folder inside `<pack folder>` whose name ends in `-authoring-pack`, and one line for each file in it.

**If it is refused:**

- `E_PROJECT_EXISTS`: the folder already holds a project. Choose another folder.
- `E_MODULE_MISSING` or `E_MODULE_SYSTEM_FOLDER`: give the path of the bundle in your build tree.
- `drift`: the sidecar does not describe the plugin you built. The message lists each difference. Build the plugin from the
  same state of the repository, or correct the sidecar.
- `E_PACK_EXISTS`: an older pack is in the way. Move it away, or choose another `<pack folder>`.
- The line "the plugin has no Presentation API" is no refusal, but the demonstration can then show no page and highlight no
  control. Check that the build tree was configured with `KRATE_PRESENTATION_API=ON`. Not every plugin has the interface.

### Step 2: Select or provide its manual

**Who:** you.

**Command:** none

**What you see:** the plugin's manual as one file on your disk, for the same version of the plugin, and its SHA-256, which
the request in step 3 asks for. See "Give the pack and the manual to the LLM".

**If it is refused:** the LLM tool can refuse a manual because of its size or its file type. Use a tool that accepts it
whole. Do not shorten the manual.

### Step 3: Choose a demonstration type and approximate duration

**Who:** you. Choose one of these types:

| Type | What it is for |
|---|---|
| `short_feature_walkthrough` | Shows one or a few features of the plugin in a small tour. |
| `product_overview` | Introduces the plugin to a viewer who does not know it: what it is for and its characteristic sounds. |
| `full_feature_walkthrough` | Shows the features of the plugin one after the other, for a viewer who wants to see all of it. |
| `feature_deep_dive` | Explains one feature thoroughly: its important parameters one by one, then together. |
| `preset_showcase` | Plays presets of the plugin one after the other, so that a viewer can compare them. |
| `sound_design_tutorial` | Builds one sound from a starting point, one decision at a time. |
| `promotional_clip` | Makes a viewer curious with the plugin's strongest moments and few words. |
| `feature_update` | Shows what is new or changed in a new version of the plugin. |

No type has a shortest or a longest length. The subject and the audience decide it. If you have no duration in mind, leave
it out: the LLM then plans the segments first and adds up their lengths.

**Command:** none

**What you see:** the request from "What to ask for", with the type, your duration and your wishes filled in. The LLM writes
the type and the duration into the file as `demoType` and `targetDurationMs`, and you can compare them there.

**If it is refused:** nothing is checked in this step. Step 6 refuses a `demoType` that is not in the table. A file has at
most 64 segments of at most two minutes each. A destination can take less, see "Publish for a destination".

### Step 4: Generate a draft plan

**Who:** the LLM, in your own tool.

**Command:** none

**What you see:** an answer with one code block marked `json`. This block is the whole demonstration: the outline, the
actions and the narration. Save it as "Save the answer" describes.

**If it is refused:** if the answer has no `json` block, more than one, or one that stops in the middle, ask in the same
chat for the whole file in one `json` block.

### Step 5: Review/edit the outline, execution plan and narration

**Who:** you.

**Command:**

```
krate-demo validate <projectDir>
```

**What you see:** a report. At its end is the outline: each segment with its title, start, duration and purpose, and its
actions with their times. Lines that start with `REVIEW` are statements you should check against the manual. See "Read the
outline and the review flags".

**If it is refused:** `E_FILE_MISSING` means that there is no `demo.json` in `<projectDir>`. If the report starts with
`INVALID`, go on with step 6. An outline can then be incomplete.

### Step 6: Validate the plan

**Who:** the application checks the file; the LLM or you correct it.

**Command:** the same command, after every change of the file:

```
krate-demo validate <projectDir>
```

**What you see:** the first line of the report says `VALID` or `INVALID`, with the number of errors, warnings and review
items. The report is also saved in the project, in `validation/validation-report.json`. A file with warnings only is
valid.

**If it is refused:** each `ERROR` names the place in the file, the value, what is allowed there and how to fix it. Give
the report back to the LLM as "Paste a report back" describes, save the new answer and validate again. If the message says
that you should run `krate-demo metadata` first, do that and validate again.

### Step 7: Run the demonstration

**Who:** the application. You prepare the desktop first, see "Prepare the desktop". You can do step 8 before this step;
"Record the voice files" says why that is better.

**Command:**

```
krate-demo run <projectDir> --host <build tree>/bin/Release/krate_demo_host.exe
```

**What you see:** the plugin's editor opens and plays the demonstration, one segment after the other. The terminal prints a
line when a segment starts and when it ends. At the end a report lists every segment as `completed` with its recorded
files. To check the timing without starting the plugin, add `--dry-run`.

**If it is refused:**

- `run-configuration.json: missing`: copy the file into the project, see "Configuration files".
- The validation report with `INVALID`: go back to step 6. The plugin was not started.
- `input_not_current` or `plugin_build_changed`: the plugin or its data has changed. Run `metadata` and `validate` again.
- `recorder_unavailable`: FFmpeg was not found or cannot record the screen, see "What you need".
- `size_mismatch`: correct `videoSize`, see "Configuration files".
- `window_off_output`: the editor is not completely on the main screen.
- A segment is `failed`: the line gives the reason. The other segments are still recorded. Remove the cause, then record
  this segment alone, see "Change one segment", or add `--resume` to the command above to record everything that is still
  missing.

### Step 8: Generate or import voiceover

**Who:** the application writes the script; you record the voice; the application imports it.

**Command:** first write the script. After you have recorded the files, import them:

```
krate-demo narration-script <projectDir> --out <script folder>
krate-demo import-voice <projectDir> --from <voice folder>
```

**What you see:** `narration-script` writes `narration-script.txt` and `narration-script.json`. `import-voice` prints one
line for each imported file with its length and the length the LLM had estimated. If there are recordings already, it also
says for each segment whether the voice fits. Before step 7 it says "no narration track yet" and names the missing
recordings. That is no error.

**If it is refused:** the message names each file and the reason, and nothing is imported until all files are right.
`unknown_narration_segment` means that the file name is not a narration id, letter case included. `ambiguous_voice_file`
means that there are two files for one id. The folder with your voice files must be outside the project.

### Step 9: Preview the assembled video

**Who:** the application makes the preview; you watch it.

**Command:**

```
krate-demo preview <projectDir>
```

**What you see:** `rendering` lines, then the name of the video, `render/preview.mp4` in the project. It is small, with 30
frames per second, and made for checking. It also works while voice files are missing. After the result the command lists
what still stands in the way of the final video, one line for each reason, with the command that repairs it.

**If it is refused:** a preview needs a recording of every segment. For each one that is missing or no longer current the
message has a `krate-demo run` command with `--segment`. Run it, then try again.

### Step 10: Regenerate individual sections or export the finished video

**Who:** you decide what to do again; the application does it and makes the final video.

**Command:** the first two only if you want to change something. The first records one segment again, the second takes in
new voice files. The third makes the final video:

```
krate-demo run <projectDir> --host <build tree>/bin/Release/krate_demo_host.exe --segment <segment id>
krate-demo import-voice <projectDir> --from <voice folder>
krate-demo export <projectDir>
```

**What you see:** `rendering` lines, then the name of the video, its length and its loudness. The video is
`render/final-demo.mp4` in the project, with subtitles in the picture and chapters. The subtitles are also in
`media/subtitles.srt`. If nothing has changed since the last export, the command prints `up to date`. To make the video in the
size and loudness that a destination asks for, see "Publish for a destination".

**If it is refused:** `export` makes no video while something it needs is missing, changed or stale. Each line names one
reason and the command that repairs it. Run these commands, then `export` again. "Change only the narration" and "Change
one segment" explain the usual cases.

## Give the pack and the manual to the LLM

Start a new chat in your LLM tool and attach:

1. every file of the pack: `AUTHORING.md`, which tells the LLM how to plan a demonstration; `FORMAT.md`, the format of the
   file; `catalog.json`, the plugin's parameters, pages, presets and controls; `demo-file.schema.json`; and all files in
   `examples/`;
2. the whole manual, as one file. Do not cut it and do not summarise it: what the LLM says about the plugin has to come
   from there. An HTML manual is best, because the LLM can then name the heading that supports a sentence.

The manuals of the plugins in this repository are at `https://krateaudio.com/<plugin>/manual.html`. Save the page as a file
and give the LLM that file. The request also asks for the file's SHA-256, so that the demonstration records which manual it
was written from. This prints it:

```
certutil -hashfile <manual file> SHA256
```

After `metadata` has read a new build of the plugin, write a new pack and use that one. An old pack can name things the
plugin no longer has.

## What to ask for

Copy this request into the chat. After `Video type:` write one of the types from step 3, exactly as the table shows it. The
other fields are your wishes and may stay empty, the approximate duration (for example `60 seconds`) too. Replace
`<manual URL>` and `<manual SHA-256>`, and leave everything else as it is:

```text
# Request

Write one demo file for the plugin of the attached authoring pack, from the pack and the attached manual.

Video type:
Approximate duration:
Audience:
Tone:
Depth:
Musical style:

The file must follow the section of AUTHORING.md for this video type. It must also have both of these:

- demoType, with the video type given above.
- provenance, with manualUrl <manual URL>, manualSha256 <manual SHA-256> and your own model name as model.
```

`AUTHORING.md` in the pack has a section for each type. It tells the LLM in which order the segments come and what the type
needs, so the request does not repeat it.

Four types need at least two parameters with a change that a viewer can see: `short_feature_walkthrough`,
`full_feature_walkthrough`, `feature_deep_dive` and `sound_design_tutorial`. `feature_update` needs them when the new thing
is a parameter. For the other types this does not matter. You can check such a change in the file by eye:

- The page with the control is shown first, then the parameter changes, and the page stays for a moment afterwards. All of
  this is in one segment.
- Nothing covers the control, and nothing else changes the same parameter in that moment.
- The new value is clearly different from the old one: for a continuous parameter by at least 0.10, where 0 to 1 is the
  whole range, for a parameter with steps by at least one step.
- After a preset is loaded nobody knows the parameter's value from the file. The file therefore sets the parameter once,
  and changes it visibly after that.

## Save the answer

Copy the content of the one `json` block and save it as `demo.json` in `<projectDir>`, without editing it: no comment, no
correction, and without the lines of three backticks around it. Save it as UTF-8, which is what Notepad does. A file in
UTF-16 is refused with `not_json`.

If you want to change something yourself, validate the file once as it is, and make your change after that.

## Paste a report back

If the report has errors, send two things to the LLM, in the same chat. First this sentence:

```text
Fix the findings in this report and return the whole corrected file.
```

Then the whole report, unchanged, from its first line to its last. The LLM needs the paths, the values and the allowed
values in it. Save the new answer over the old `demo.json` and validate again.

A report lists at most 200 findings. If there are more, a line says how many are not listed. Correct the listed ones; the
next report shows the rest. A few rounds are normal, because an early error can hide later ones.

A valid file can still lack something you asked for, or show something you do not like. Say so in the same chat, in your own
words, and ask for the whole corrected file.

## Read the outline and the review flags

The outline is the last part of the report. For each segment it shows the title, when it starts and how long it lasts, its
purpose, and every action with its time. Read it as the plan of your video. Is the order right? Does each segment show what
its purpose says? The words that will be spoken are not in the outline. Read them in `demo.json`, under `narration`.

A line that starts with `REVIEW` is no error. It marks a sentence of the narration that a person should check:

- `needs_review`: the LLM was not sure about this sentence. Its reason is in the line.
- `unreferenced_narration`: the sentence names no place in the manual or in the catalog that supports it.

Look the statement up in the manual. The application cannot do this for you.

You may change `demo.json` by hand, for example a title or a sentence. After every change validate again. `run` never plays
a file that has an error, and `export` refuses a file that was changed after its last check:

```
krate-demo validate <projectDir>
```

There is no other approval. When you run a valid file, you have accepted it.

## Record the voice files

`narration-script` writes `narration-script.txt`. For each part it shows the file name, the estimated duration, hints for
the pronunciation, notes about the delivery, and the text. Read each text aloud and save it as one file:

- The name is `<narration id>.wav`, as printed after `File:` in the script. The letter case must be the same.
- `.wav`, `.flac`, `.mp3` and `.m4a` are accepted, with one or two channels.
- Cut long silences at the start and at the end. They count as speech, and `import-voice` warns about them.
- Put all files into one folder outside the project. The script may be in the same folder.

You can do step 8 before step 7: write the script, record the voice, import it, and only then run the demonstration. This is
better. `run` then knows how long each text really is, and waits at suitable places while the plugin goes on playing, up to
10 seconds at each place. If the voice comes after the recording, the picture has to stand still where the voice needs more
time, for at most 3 seconds at each place, and a segment that needs more has to be recorded again.

If you import first, you do not have to import the same files again after the run. `export` puts the voice under the
picture by itself.

## Stop a run

Type `abort` in the terminal where the run is going on, and press Enter. The run ends all notes, stops the recording and
closes the plugin. This is the recommended way. Segments that were already complete stay recorded; add `--resume` to the
same command later to record the others.

`Ctrl+C` stops a run as well when the application was started with `node src/cli/main.ts`. With `krate-demo.cmd` it goes
through a batch file, and this has not been tried. Use `abort`.

You can also type `pause` and later `continue`. The segment that was interrupted is then recorded again from its start.

## Change only the narration

A new voice or a new text needs no new recording of the plugin, as long as the voice fits.

For a new recording of the same text, save it under the same name in your voice folder:

```
krate-demo import-voice <projectDir> --from <voice folder>
krate-demo export <projectDir>
```

For a new text, change `text` of that part under `narration` in `demo.json`, record the new text, and then:

```
krate-demo validate <projectDir>
krate-demo import-voice <projectDir> --from <voice folder>
krate-demo export <projectDir>
```

If the old recording still fits the changed text, for example after a corrected typing error, you do not have to record it
again. Without your word the old file is skipped. Accept it with `--confirm-text`:

```
krate-demo import-voice <projectDir> --from <voice folder> --confirm-text <narration id>
```

A longer voice may no longer fit. `import-voice` and `status` then show one of two results for the segment, and `export`
refuses until it is repaired:

- `needs_rerecording`: the finished picture cannot stand still for long enough. Record this segment again with
  `run` and `--segment`, as in the next section. The run then gives the voice the time it needs.
- `does_not_fit`: a new recording does not help either. Shorten the text and record a shorter voice, or make the
  demonstration longer: add waiting time to the segment and let the later segments start later. You can ask the LLM to do
  this. Then validate, and follow the messages.

## Change one segment

Change the segment's actions in `demo.json`, by hand or with the LLM, and check the file. Then record only this segment and
make the video again:

```
krate-demo validate <projectDir>
krate-demo run <projectDir> --host <build tree>/bin/Release/krate_demo_host.exe --segment <segment id>
krate-demo export <projectDir>
```

After `validate`, `status` shows the three recordings of the changed segment as stale: its log, its picture and its sound.
Until they are made again `export` refuses and names the `run` command. All other segments keep their recordings. For
several segments repeat `--segment` with each id in one command.

A changed title or start time needs no new recording. `validate` and `export` are enough.

## After an update of the plugin

A new version of the plugin can have new, renamed or changed parameters, presets and controls. An older `demo.json` may then
no longer say what you mean. Build the new version first, see "Build once". Then:

1. Read the new version's data. The command prints what has changed:

```
krate-demo metadata <projectDir> --host <build tree>/bin/Release/krate_demo_host.exe --sidecar plugins/<plugin>/demo/metadata.json
```

   When the version is another one, the old data stays in the project as `metadata/plugin-metadata.previous.json`. After a
   new build of the same version it is not kept.

2. Find out which files use something that has changed. Repeat `--demo` for every demo file you have for this plugin, those of
   other projects too:

```
krate-demo catalog-diff <projectDir>/metadata/plugin-metadata.previous.json <projectDir>/metadata/plugin-metadata.json --demo <projectDir>/demo.json
```

   After the list of changes there is one line for each file. `invalid` means that the file no longer fits the plugin,
   `uses changes` that it uses something that has changed, and `valid` neither. Under the first two you see the segments and
   the places in the file. Keep this output.

3. Write a new pack that also holds the list of changes, `changes.json`. Use an empty `<pack folder>`:

```
krate-demo export-pack <projectDir> --out <pack folder> --changes-from <projectDir>/metadata/plugin-metadata.previous.json
```

4. Give the author, which is the LLM or you, the new pack, the old `demo.json`, the output of `catalog-diff` and the new
   version's manual, and ask for the whole corrected file. Do this for each file that is not `valid`.

5. Save the corrected file and check it:

```
krate-demo validate <projectDir>
```

6. Record the demonstration again:

```
krate-demo run <projectDir> --host <build tree>/bin/Release/krate_demo_host.exe
```

   Then go on with step 9 of the ten steps. The voice files stay usable where the text has not changed.

Every recording is stale after a new build, also of the segments that use nothing that has changed. `status` therefore does
not say which segments an update affects. Only `catalog-diff` does.

A file that `catalog-diff` calls `uses changes` can still be right. If you have checked it and it suits the new version, set
its `pluginVersion` to the new version. That confirms the file, and `catalog-diff` then calls it `valid`.

## Publish for a destination

`export` makes one video with your own settings. With a publishing preset it makes the video that a destination asks for, from
the same recordings and voice files. Nothing has to be recorded again:

```
krate-demo export <projectDir> --preset <id>
```

| Preset | Destination | Size | Shape | Frames per second | Loudness | Longest video |
|---|---|---|---|---|---|---|
| `youtube` | YouTube | 1920 x 1080 | 16:9 | 60 | -14 LUFS | 15 min |
| `youtube-shorts` | YouTube Shorts | 1080 x 1920 | 9:16 | 60 | -14 LUFS | 3 min |
| `instagram-reels` | Instagram Reels | 1080 x 1920 | 9:16 | 30 | -14 LUFS | 15 min |
| `square-post` | Square post | 1080 x 1080 | 1:1 | 30 | -14 LUFS | 1 min |
| `web` | Web page | 1280 x 720 | 16:9 | 30 | -16 LUFS | 10 min |

The result is the folder `publish/<id>/` in the project, with four files:

- `video.mp4`: the video;
- `subtitles.srt`: its subtitles;
- `thumbnail.jpg`: a still picture for the destination, a moment of the longest segment with the title above it;
- `assembly.json`: the plan the video was made from. You do not need it for publishing.

The application does not upload them. You do that yourself.

A preset replaces these settings of `render-configuration.json`: `output`, `targetLufs` and `truePeakDbtp`. The command prints
one line for each setting of yours that it replaces. All other settings, such as the cards, the closing lines and
`drawSubtitles`, stay yours and are the same for every preset.

If the finished video, with its opening and closing cards, is longer than the preset allows, the command says how long both
are and makes nothing. You have three ways out:

- Make the cards shorter: `openingTitleMs` and `closingCardMs` in `render-configuration.json`.
- Make the file shorter: remove or shorten segments in `demo.json`, then validate and record what has changed.
- Use another preset that takes a longer video.

You cannot choose the thumbnail. If you want a picture of your own, keep it outside `publish/` and upload it from there. The
next export of the preset overwrites a `thumbnail.jpg` that you have replaced.

## All commands

Each command with its options. Square brackets mark what you can leave out, and three dots what you can repeat. `presentation`
tries out one operation of the plugin's Presentation API; the ten steps do not need it.

```text
Usage: krate-demo <subcommand> [options]
Usage: krate-demo init <projectDir> --module <bundle.vst3>
Usage: krate-demo metadata <projectDir> --host <krate_demo_host.exe> --sidecar <metadata.json>
Usage: krate-demo export-pack <projectDir> --out <parentDir> [--changes-from <old snapshot>]
Usage: krate-demo validate <projectDir>
Usage: krate-demo run <projectDir> --host <krate_demo_host.exe> [--dry-run] [--segment <id>]... [--resume]
Usage: krate-demo narration-script <projectDir> --out <dir>
Usage: krate-demo import-voice <projectDir> --from <dir> [--confirm-text <id>]...
Usage: krate-demo preview <projectDir>
Usage: krate-demo export <projectDir> [--preset <id>]
Usage: krate-demo status <projectDir>
Usage: krate-demo catalog-diff <old snapshot> <new snapshot> [--demo <demo.json>]...
Usage: krate-demo presentation <operation> <projectDir> --host <krate_demo_host.exe>
  [--element <id>] [--action <action>] [--style <style>] [--duration-ms <n>] [--timeout-ms <n>] [--hold-ms <n>]
  [--change <element>:<property>=<true|false>]... [--operation-id <id>] [--before <step>]...
```
