#!/bin/bash
# Runs a virtual X screen (:99) and one host command on it, in ONE WSL session. WSL ends a session's background
# processes when the session ends, so the screen must live exactly as long as the host.
#
# Usage (from Windows, as a background Bash task):
#   wsl -e bash -lc 'bash /mnt/f/projects/iterum/.claude/skills/linux-editor-test/run-host.sh <log> <command...>'
# e.g. <command...> = ~/lin-verify/bin/Release/editorhost ~/lin-verify/VST3/Release/Gradus.vst3
log="$1"
shift
# -noreset: Xvfb otherwise resets (atoms and all) whenever its last client disconnects, which drops the atom below.
Xvfb :99 -screen 0 1600x1000x24 -noreset > /tmp/xvfb99.log 2>&1 &
xvfb=$!
sleep 2
export DISPLAY=:99
# The SDK editorhost refuses to start unless the _XEMBED_INFO atom already exists on the server
# (XInternAtom(..., only_if_exists = true), editorhost window.cpp:226); a fresh Xvfb has none. Setting a root property
# of that name creates it.
xprop -root -f _XEMBED_INFO 32c -set _XEMBED_INFO "0,1"
"$@" > "$log" 2>&1
echo "HOST EXIT $?"
kill "$xvfb"
