#!/usr/bin/env node
// ==============================================================================
// check-auv3-midi-output.js  —  does the AUv3 wrapper give the plug-in's MIDI output to the host?
// ==============================================================================
// The SDK's AUv3Wrapper.mm hands process() an EventList for its output events and never reads it: no AUv3 host got a
// note from Gradus (or Ruinae), while the AUv2 wrapper sends the same events (Gradus audit GRA-F201). The wrapper is
// compiled from a corrected copy that cmake/KrateAuv3WrapperPatch.cmake writes at configure time; this check reads the
// wrapper that is really compiled and requires:
//   - a MIDIOutputNames override that depends on midiOutCount (a plug-in without a MIDI output names none),
//   - the host's MIDIOutputEventBlock, taken in allocateRenderResourcesAndReturnError, dropped in
//     deallocateRenderResources,
//   - in internalRenderBlock, after process(): the events go to that block, then outputEvents.clear (),
//   - room for 2048 events (the SDK's own BaseWrapper size); 128 were too few (GRA-F202).
// The code between process() and clear() is plain C++, so where a C++ compiler is found it is also compiled against the
// SDK's EventList and run: note, channel, velocity and sample time of every message.
//
// Usage: node tools/check-auv3-midi-output.js [--build <dir>] [--self-test]
//   --build <dir>  the patched copy of this configured build tree (<dir>/krate_auv3_patch/AUv3Wrapper.mm): macOS CI
//   without it     the patch script writes a copy to a temporary folder, on any OS:
//                  cmake -DKRATE_AUV3_PATCH_DIR=<dir> -P cmake/KrateAuv3WrapperPatch.cmake  ->  <dir>/AUv3Wrapper.mm
//   Where there is no patched copy, the SDK's own file is what is compiled, and is read.
// Exit codes: 0 = the MIDI output reaches the host, 1 = it does not (the reasons are printed), 2 = usage.
// ==============================================================================
'use strict';

const { spawnSync } = require('child_process');
const fs = require('fs');
const os = require('os');
const path = require('path');

const ROOT = path.resolve(__dirname, '..');
const SDK = path.join(ROOT, 'extern', 'vst3sdk');
const ORIGINAL = path.join(SDK, 'public.sdk', 'source', 'vst', 'auv3wrapper', 'Shared', 'AUv3Wrapper.mm');
const PATCH = path.join(ROOT, 'cmake', 'KrateAuv3WrapperPatch.cmake');
const MIN_ROOM = 2048;

function withTempDir(fn) {
    const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-auv3-'));
    try {
        return fn(dir);
    } finally {
        fs.rmSync(dir, { recursive: true, force: true });
    }
}

/// Comments out, strings stay: a `//` inside a string literal is no comment.
const stripComments = (text) =>
    text.replace(/"(?:\\.|[^"\\\n])*"|\/\/[^\n]*|\/\*[\s\S]*?\*\//g, (m) => (m[0] === '"' ? m : ' '));

/// The body, braces included, of the first block that opens after `head` matches; null without one.
function bodyAfter(text, head) {
    const m = head.exec(text);
    if (!m) return null;
    const open = text.indexOf('{', m.index + m[0].length);
    if (open < 0) return null;
    for (let i = open, depth = 0; i < text.length; ++i) {
        if (text[i] === '{') ++depth;
        if (text[i] === '}' && --depth === 0) return text.slice(open, i + 1);
    }
    return null;
}

/// { problems, block, forwarding }: what is missing, the variable that holds the host's block, and the code that
/// stands between process() and the clear of the output events.
function inspect(source) {
    const text = stripComments(source);
    const problems = [];

    const names = bodyAfter(text, /-\s*\(NSArray\s*<\s*NSString\s*\*\s*>\s*\*\s*\)\s*MIDIOutputNames\b/);
    if (!names) problems.push('no MIDIOutputNames override: a host sees no MIDI output');
    else if (!/\bmidiOutCount\b/.test(names)) problems.push('MIDIOutputNames does not depend on midiOutCount: a plug-in without a MIDI output would name one');

    const allocate = bodyAfter(text, /-\s*\(BOOL\)\s*allocateRenderResourcesAndReturnError\s*:/) || '';
    const taken = /\b(\w+)\s*=\s*self\.MIDIOutputEventBlock\s*;/.exec(allocate);
    const block = taken ? taken[1] : null;
    if (!block) problems.push('allocateRenderResourcesAndReturnError does not take self.MIDIOutputEventBlock');
    else {
        const deallocate = bodyAfter(text, /-\s*\(void\)\s*deallocateRenderResources\b/) || '';
        if (!new RegExp(`\\b${block}\\s*=\\s*(nil|nullptr)\\s*;`).test(deallocate)) problems.push(`deallocateRenderResources does not set ${block} to nil`);
    }

    const render = bodyAfter(text, /-\s*\(AUInternalRenderBlock\)\s*internalRenderBlock\b/) || '';
    const call = /audioProcessor\s*->\s*process\s*\(\s*processData\s*\)\s*;/.exec(render);
    if (!call) problems.push('internalRenderBlock does not call audioProcessor->process (processData)');
    const after = call ? render.slice(call.index + call[0].length) : '';
    const clear = /\boutputEvents\s*\.\s*clear\s*\(\s*\)\s*;/.exec(after);
    if (!clear) problems.push('internalRenderBlock never clears outputEvents after process(): the list fills up and then refuses every event');
    const forwarding = clear ? after.slice(0, clear.index + clear[0].length) : '';
    if (!block || !new RegExp(`\\b${block}\\s*\\(`).test(forwarding)) problems.push('internalRenderBlock does not give the output events to the MIDI output block after process()');
    if (/\bself\b/.test(forwarding)) problems.push('the forwarding code uses self on the render thread: take the block in allocateRenderResourcesAndReturnError');

    const room = /\boutputEvents\s*\.\s*setMaxSize\s*\(\s*(\d+)\s*\)/.exec(text);
    if (!room || Number(room[1]) < MIN_ROOM) problems.push(`outputEvents has room for ${room ? room[1] : 'no'} events, not ${MIN_ROOM}`);
    return { problems, block, forwarding };
}

// ------------------------------------------------------------------------------
// The forwarding code, run
// ------------------------------------------------------------------------------
const harness = (block, forwarding) => `
#include "pluginterfaces/vst/ivstevents.h"
#include "public.sdk/source/vst/hosting/eventlist.h"
#include "public.sdk/source/vst/utility/midiconvert.h"
#include <cstdint>
#include <cstdio>
#include <functional>
#include <vector>
using namespace Steinberg;
using namespace Vst;
#define nil nullptr
#define YES true
#define NO false
using UInt8 = std::uint8_t;
using OSStatus = std::int32_t;
using NSInteger = long;
using AUEventSampleTime = std::int64_t;
struct AudioTimeStamp { double mSampleTime; };
using AUMIDIOutputEventBlock = std::function<OSStatus (AUEventSampleTime, std::uint8_t, NSInteger, const std::uint8_t*)>;
static void forward (EventList& outputEvents, const AUMIDIOutputEventBlock& ${block}, const AudioTimeStamp* timestamp,
                     [[maybe_unused]] int32 midiOutCount)
{
${forwarding}
}
struct Message { std::int64_t time; int cable; std::vector<int> bytes; };
static void note (EventList& list, bool on, int16 channel, int16 pitch, float velocity, int32 offset)
{
	Event e {};
	e.type = on ? Event::kNoteOnEvent : Event::kNoteOffEvent;
	e.sampleOffset = offset;
	if (on) { e.noteOn.channel = channel; e.noteOn.pitch = pitch; e.noteOn.velocity = velocity; e.noteOn.noteId = -1; }
	else { e.noteOff.channel = channel; e.noteOff.pitch = pitch; e.noteOff.velocity = velocity; e.noteOff.noteId = -1; }
	list.addEvent (e);
}
int main ()
{
	EventList list;
	list.setMaxSize (${MIN_ROOM});
	const auto fill = [&list] {
		note (list, true, 0, 60, 1.f, 100);
		Event pressure {};
		pressure.type = Event::kPolyPressureEvent;
		pressure.sampleOffset = 200;
		list.addEvent (pressure);
		note (list, false, 0, 60, 0.f, 300);
		note (list, true, 3, 61, 0.5f, 511);
	};
	const AudioTimeStamp timestamp {48000.};
	std::vector<Message> got;
	const AUMIDIOutputEventBlock record = [&got] (AUEventSampleTime time, std::uint8_t cable, NSInteger length, const std::uint8_t* bytes) -> OSStatus {
		got.push_back ({time, cable, std::vector<int> (bytes, bytes + length)});
		return 0;
	};
	fill ();
	forward (list, record, &timestamp, 1);
	const std::vector<Message> want {{48100, 0, {0x90, 60, 127}}, {48300, 0, {0x80, 60, 0}}, {48511, 0, {0x93, 61, midi7BitFromNormalized (0.5f)}}};
	bool ok = got.size () == want.size ();
	for (std::size_t i = 0; ok && i < want.size (); ++i)
		ok = got[i].time == want[i].time && got[i].cable == want[i].cable && got[i].bytes == want[i].bytes;
	if (!ok)
	{
		std::printf ("the host got %zu messages, not the 3 notes:", got.size ());
		for (const auto& m : got)
		{
			std::printf (" [%lld:", static_cast<long long> (m.time));
			for (int b : m.bytes) std::printf (" %02x", static_cast<unsigned> (b));
			std::printf ("]");
		}
		std::printf ("\\n");
	}
	if (list.getEventCount () != 0) { std::printf ("the output events are not cleared\\n"); ok = false; }
	fill ();
	forward (list, nullptr, &timestamp, 1);  // a host without a MIDI output block
	if (list.getEventCount () != 0) { std::printf ("without a MIDI output block the output events are not cleared\\n"); ok = false; }
	return ok ? 0 : 1;
}
`;

const compiler = () => [process.env.CXX, 'c++', 'clang++'].filter(Boolean).find((c) => spawnSync(c, ['--version']).status === 0) || null;

/// The problems of the forwarding code as it runs; null when there is no compiler to try it with.
function runForwarding(block, forwarding) {
    const cxx = compiler();
    if (!cxx) return null;
    return withTempDir((dir) => {
        const src = path.join(dir, 'forwarding.cpp');
        const exe = path.join(dir, process.platform === 'win32' ? 'forwarding.exe' : 'forwarding');
        fs.writeFileSync(src, harness(block, forwarding));
        const sdk = (...p) => path.join(SDK, ...p);
        const built = spawnSync(cxx, ['-std=c++20', '-DRELEASE=1', '-I', SDK, src,
            sdk('public.sdk', 'source', 'vst', 'hosting', 'eventlist.cpp'), sdk('pluginterfaces', 'base', 'funknown.cpp'), sdk('pluginterfaces', 'base', 'coreiids.cpp'),
            sdk('public.sdk', 'source', 'vst', 'vstinitiids.cpp'), '-o', exe,
            ...(process.platform === 'darwin' ? ['-framework', 'CoreFoundation'] : [])], { encoding: 'utf8' });
        if (built.status !== 0) return [`the forwarding code does not compile as C++:\n${(built.stderr || String(built.error)).split('\n').slice(0, 20).join('\n')}`];
        const ran = spawnSync(exe, [], { encoding: 'utf8' });
        return ran.status === 0 ? [] : [`the forwarding code: ${(ran.stdout || `exit ${ran.status} ${ran.signal || ''}`).trim()}`];
    });
}

// ------------------------------------------------------------------------------
// Which file is compiled
// ------------------------------------------------------------------------------
function compiledWrapper(build) {
    if (build) {
        const copy = path.join(path.resolve(build), 'krate_auv3_patch', 'AUv3Wrapper.mm');
        const file = fs.existsSync(copy) ? copy : ORIGINAL;
        return { label: file, text: fs.readFileSync(file, 'utf8') };
    }
    if (!fs.existsSync(PATCH)) return { label: ORIGINAL, text: fs.readFileSync(ORIGINAL, 'utf8') };
    return withTempDir((dir) => {
        const r = spawnSync(process.env.CMAKE || 'cmake', [`-DKRATE_AUV3_PATCH_DIR=${dir}`, '-P', PATCH], { encoding: 'utf8' });
        const copy = path.join(dir, 'AUv3Wrapper.mm');
        if (r.status !== 0 || !fs.existsSync(copy)) throw new Error(`cmake -P ${PATCH} wrote no AUv3Wrapper.mm:\n${r.stdout || ''}${r.stderr || r.error || ''}`);
        return { label: `the copy that ${path.relative(ROOT, PATCH)} writes`, text: fs.readFileSync(copy, 'utf8') };
    });
}

// ------------------------------------------------------------------------------
// Self-test
// ------------------------------------------------------------------------------
const GOOD = `
	outputEvents.setMaxSize (2048);
- (NSArray<NSString*>*)MIDIOutputNames { return midiOutCount > 0 ? @[ @"MIDI Out" ] : @[]; }
- (BOOL)allocateRenderResourcesAndReturnError:(NSError* __autoreleasing*)outError
{
	midiOutputBlock = self.MIDIOutputEventBlock;
	return YES;
}
- (void)deallocateRenderResources
{
	midiOutputBlock = nil;
}
- (AUInternalRenderBlock)internalRenderBlock
{
	return ^AUAudioUnitStatus (const AudioTimeStamp* timestamp) {
		  audioProcessor->process (processData); // http://example
		  for (int32 i = 0; i < outputEvents.getEventCount (); i++)
		  {
			  Event e {};
			  if (!midiOutputBlock || outputEvents.getEvent (i, e) != kResultTrue)
				  continue;
			  if (e.type == Event::kNoteOnEvent)
			  {
				  const uint8_t bytes[3] = {(uint8_t)(0x90 | (e.noteOn.channel & 0x0F)), (uint8_t)(e.noteOn.pitch & 0x7F), midi7BitFromNormalized (e.noteOn.velocity)};
				  midiOutputBlock ((AUEventSampleTime)timestamp->mSampleTime + e.sampleOffset, 0, 3, bytes);
			  }
			  else if (e.type == Event::kNoteOffEvent)
			  {
				  const uint8_t bytes[3] = {(uint8_t)(0x80 | (e.noteOff.channel & 0x0F)), (uint8_t)(e.noteOff.pitch & 0x7F), midi7BitFromNormalized (e.noteOff.velocity)};
				  midiOutputBlock ((AUEventSampleTime)timestamp->mSampleTime + e.sampleOffset, 0, 3, bytes);
			  }
		  }
		  outputEvents.clear ();
		  return noErr;
	};
}
`;

function check(source) {
    const r = inspect(source);
    if (r.problems.length > 0) return { problems: r.problems, ran: false };
    const run = runForwarding(r.block, r.forwarding);
    return { problems: run || [], ran: run !== null };
}

function selfTest() {
    const broken = [
        ['no MIDIOutputNames', (t) => t.replace('MIDIOutputNames', 'otherNames'), /MIDIOutputNames override/],
        ['a name for every plug-in', (t) => t.replace('midiOutCount > 0 ? @[ @"MIDI Out" ] : @[]', '@[ @"MIDI Out" ]'), /midiOutCount/],
        ['the block is not taken', (t) => t.replace('self.MIDIOutputEventBlock', 'nil'), /does not take/],
        ['the block is kept after deallocate', (t) => t.replace('midiOutputBlock = nil;', ''), /to nil/],
        ['the events are not sent', (t) => t.replace(/midiOutputBlock \(\(/g, 'ignore (('), /does not give/],
        ['the clear is a comment', (t) => t.replace('outputEvents.clear ();', '// outputEvents.clear ();'), /never clears/],
        ['room for 128', (t) => t.replace('2048', '128'), /room for 128/],
    ];
    const wrongWhenRun = [
        ['NoteOff as NoteOn', (t) => t.replace('0x80', '0x90')],
        ['the offset in the buffer is lost', (t) => t.replace(/ \+ e\.sampleOffset/g, '')],
        ['no velocity', (t) => t.replace('midi7BitFromNormalized (e.noteOn.velocity)', '0')],
        ['no channel', (t) => t.replace('(e.noteOn.channel & 0x0F)', '0')],
    ];
    const failures = [];
    const good = check(GOOD);
    if (good.problems.length > 0) failures.push(`the right wrapper fails: ${good.problems.join('; ')}`);
    for (const [name, change, want] of broken) {
        if (change(GOOD) === GOOD) failures.push(`${name}: the change did not apply`);
        if (!inspect(change(GOOD)).problems.some((p) => want.test(p))) failures.push(`${name}: not found`);
    }
    for (const [name, change] of wrongWhenRun) {
        if (change(GOOD) === GOOD) failures.push(`${name}: the change did not apply`);
        if (good.ran && check(change(GOOD)).problems.length === 0) failures.push(`${name}: not found`);
    }
    if (inspect(fs.readFileSync(ORIGINAL, 'utf8')).problems.length === 0) failures.push("the SDK's own wrapper passes: the patch may no longer be needed");
    for (const f of failures) console.error(`check-auv3-midi-output self-test: ${f}`);
    if (failures.length === 0) console.log(`check-auv3-midi-output self-test: ok${good.ran ? '' : ' (no C++ compiler: the forwarding code was not run)'}`);
    return failures.length === 0 ? 0 : 1;
}

function main(argv) {
    if (argv.length === 1 && argv[0] === '--self-test') return selfTest();
    const build = argv[0] === '--build' ? argv[1] : null;
    if (argv.length !== (build ? 2 : 0)) {
        console.error('usage: node tools/check-auv3-midi-output.js [--build <dir>] [--self-test]');
        return 2;
    }
    const { label, text } = compiledWrapper(build);
    const { problems, ran } = check(text);
    if (problems.length > 0) {
        console.error(`check-auv3-midi-output: FAILED: the AUv3 build sends no MIDI output (${label})`);
        for (const p of problems) console.error(`  - ${p}`);
        return 1;
    }
    console.log(`check-auv3-midi-output: ok (${label}${ran ? '; the forwarding code was run' : '; no C++ compiler, the forwarding code was only read'})`);
    return 0;
}

process.exitCode = main(process.argv.slice(2));
