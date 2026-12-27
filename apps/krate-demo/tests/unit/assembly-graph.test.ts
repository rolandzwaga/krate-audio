// The filter graph and the arguments of the render call (specs/krate-demo-phase15/plan.md section 3.7; tasks.md T023;
// FR-030, FR-051, FR-052, FR-070, SC-030). The expected texts are written out by hand.

import { describe, expect, it } from 'vitest';

import { filterGraph, recordingFiles, renderArguments } from '../../src/assembly/graph.ts';
import type { Assembly, Format } from '../../src/assembly/index.ts';
import { writeAssemblyFolder } from '../helpers/assembly-files.ts';
import type { Draft } from '../helpers/assembly-files.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p15-');

const CUTOFF = 'media/segments/cutoff/screen-recording.mkv';
const ENVELOPE = 'media/segments/envelope/screen-recording.mkv';

/** T016's assembly: a card, a run and a held piece of `cutoff`, a run of `envelope`, a card. */
const handMade = (change?: (assembly: Draft<Assembly>) => void): Assembly => writeAssemblyFolder(temp.path, change).assembly;
const withFormat = (change: Partial<Format>): Assembly => handMade((assembly) => {
  Object.assign(assembly.format, change);
});
const argumentsOf = (assembly: Assembly): readonly string[] =>
  renderArguments(assembly, recordingFiles(assembly).map((file) => `../../${file}`));

const INPUTS = [
  '-hide_banner', '-nostdin', '-y', '-v', 'error', '-progress', 'pipe:1',
  '-protocol_whitelist', 'file', '-f', 'matroska', '-threads', '4', '-i', `../../${CUTOFF}`,
  '-protocol_whitelist', 'file', '-f', 'matroska', '-threads', '4', '-i', `../../${ENVELOPE}`,
  '-protocol_whitelist', 'file', '-f', 'mov', '-i', 'audio.m4a',
  '-protocol_whitelist', 'file', '-f', 'ffmetadata', '-i', 'chapters.txt',
  '-/filter_complex', 'graph.txt', '-map', '[v]', '-map', '2:a:0', '-map_metadata:g', '-1', '-map_chapters', '3',
];
const OUTPUT = ['-c:a', 'copy', '-movflags', '+faststart', 'video.mp4'];

describe('renderArguments', () => {
  it('is the literal call for 1080p60 h264', () => {
    expect(argumentsOf(handMade())).toEqual([...INPUTS,
      '-c:v', 'libx264', '-preset', 'medium', '-crf', '18', '-pix_fmt', 'yuv420p', '-fps_mode', 'cfr', '-r', '60', ...OUTPUT]);
  });

  it('is the literal call for 720p30 hevc', () => {
    expect(argumentsOf(withFormat({ width: 1280, height: 720, frameRate: 30, videoCodec: 'hevc' }))).toEqual([...INPUTS,
      '-c:v', 'libx265', '-tag:v', 'hvc1', '-x265-params', 'log-level=error', '-preset', 'medium', '-crf', '18',
      '-pix_fmt', 'yuv420p', '-fps_mode', 'cfr', '-r', '30', ...OUTPUT]);
  });

  it('is the literal call for a preview', () => {
    expect(argumentsOf(withFormat({ width: 960, height: 540, frameRate: 30, videoPreset: 'veryfast' }))).toEqual([...INPUTS,
      '-c:v', 'libx264', '-preset', 'veryfast', '-crf', '18', '-pix_fmt', 'yuv420p', '-fps_mode', 'cfr', '-r', '30', ...OUTPUT]);
  });

  // specs/krate-demo-phase22/plan.md section 3.8, PD13: 216768 samples of sound, of which the first 1024 are not encoded.
  it('is the literal call for a file without an edit list', () => {
    expect(argumentsOf(withFormat({ editList: false }))).toEqual([...INPUTS,
      '-c:v', 'libx264', '-preset', 'medium', '-crf', '18', '-pix_fmt', 'yuv420p', '-fps_mode', 'cfr', '-r', '60',
      '-c:a', 'copy', '-bsf:a', 'setts=duration=min(DURATION\\,215744-PTS)', '-use_editlist', '0',
      '-movflags', '+faststart+negative_cts_offsets', 'video.mp4']);
    expect(filterGraph(withFormat({ editList: false }))).toBe(filterGraph(handMade()));
  });

  it('the end of the sound without an edit list is the assembly\'s', () => {
    const args = argumentsOf(handMade((assembly) => {
      assembly.format.editList = false;
      assembly.audio.totalSamples = 96_768;
    }));
    expect(args[args.indexOf('-bsf:a') + 1]).toBe('setts=duration=min(DURATION\\,95744-PTS)');
  });

  it('gives every -i its own whitelist and format before it', () => {
    const args = argumentsOf(handMade());
    const inputs = args.flatMap((arg, i) => (arg === '-i' ? [i] : []));
    expect(inputs).toHaveLength(4);
    inputs.forEach((at, i) => {
      const options = args.slice((inputs[i - 1] ?? 0) + 1, at).join(' ');
      expect(options).toContain('-protocol_whitelist file');
      expect(options).toMatch(/-f (matroska|mov|ffmetadata)\b/);
    });
  });

  it('counts the audio and the chapters after the recordings', () => {
    const args = argumentsOf(handMade((assembly) => {
      assembly.pieces = assembly.pieces.filter((piece) => piece.kind === 'card' || piece.file === CUTOFF);
    }));
    expect(args.filter((arg) => arg === 'matroska')).toHaveLength(1);
    expect(args[args.lastIndexOf('-map') + 1]).toBe('1:a:0');
    expect(args[args.indexOf('-map_chapters') + 1]).toBe('2');
  });
});

describe('each format member changes exactly its own argument', () => {
  /** The render call with the value after `option` replaced. */
  const callWith = (option: string, value: string): readonly string[] => {
    const args = argumentsOf(handMade());
    return args.with(args.indexOf(option) + 1, value);
  };

  it.each([
    [{ width: 2560 }, '2560x1080', '2560:1080'],
    [{ height: 1440 }, '1920x1440', '1920:1440'],
  ])('size %j', (change, ofCards, ofPads) => {
    const now = withFormat(change);
    const expected = filterGraph(handMade()).replaceAll('s=1920x1080', `s=${ofCards}`).replaceAll('pad=1920:1080', `pad=${ofPads}`);
    expect(filterGraph(now)).toBe(expected);
    expect(argumentsOf(now)).toEqual(argumentsOf(handMade()));
  });

  it('rate', () => {
    // The recordings have another rate than the video, so that their own `fps` can be told apart.
    const at = (frameRate: 30 | 60): Assembly => handMade((assembly) => {
      assembly.format.frameRate = frameRate;
      for (const piece of assembly.pieces) if (piece.kind !== 'card') piece.sourceFrameRate = 50;
    });
    expect(filterGraph(at(30))).toBe(filterGraph(at(60)).replaceAll(':r=60', ':r=30').replaceAll('fps=60', 'fps=30')
      .replaceAll('N/(60*TB)', 'N/(30*TB)'));
    expect(argumentsOf(at(30))).toEqual(callWith('-r', '30'));
  });

  it.each([
    [{ videoPreset: 'veryfast' }, '-preset', 'veryfast'],
    [{ crf: 23 }, '-crf', '23'],
  ] as const)('%j', (change, option, value) => {
    expect(argumentsOf(withFormat(change))).toEqual(callWith(option, value));
    expect(filterGraph(withFormat(change))).toBe(filterGraph(handMade()));
  });

  it('codec', () => {
    const args = [...argumentsOf(handMade())];
    args.splice(args.indexOf('libx264'), 1, 'libx265', '-tag:v', 'hvc1', '-x265-params', 'log-level=error');
    expect(argumentsOf(withFormat({ videoCodec: 'hevc' }))).toEqual(args);
    expect(filterGraph(withFormat({ videoCodec: 'hevc' }))).toBe(filterGraph(handMade()));
  });

  it('audio bit rate: none here, since the render copies the finished audio', () => {
    expect(argumentsOf(withFormat({ audioBitRate: 128_000 }))).toEqual(argumentsOf(handMade()));
  });
});

it.each(['h264', 'hevc'] as const)('no argument names a hardware encoder: %s', (videoCodec) => {
  expect(argumentsOf(withFormat({ videoCodec })).filter((arg) => /nvenc|qsv|amf|d3d12va|mf$/.test(arg))).toEqual([]);
});

const CONVERT = 'flags=lanczos:in_color_matrix=bt601:in_range=tv:out_color_matrix=bt709:out_range=tv,format=yuv420p';

describe('filterGraph', () => {
  it('is the literal graph of the hand-made assembly', () => {
    expect(filterGraph(handMade())).toBe([
      '[0:v]fps=60:start_time=0:round=near,trim=start_frame=48:end_frame=120,setpts=N/(60*TB),split=2[s0][s1];',
      '[1:v]fps=60:start_time=0:round=near,trim=start_frame=53:end_frame=101,setpts=N/(60*TB),split=1[s2];',
      'color=c=0x141414:s=1920x1080:r=60,format=yuv420p,trim=end_frame=60,setpts=N/(60*TB)[p0];',
      `[s0]trim=start_frame=0:end_frame=72,setpts=N/(60*TB),fps=60:start_time=0:round=near,scale=1440:900:${CONVERT},`
        + 'pad=1920:1080:240:90:color=0x141414,setsar=1,tpad=stop_mode=clone:stop=72,trim=end_frame=72,setpts=N/(60*TB)[p1];',
      `[s1]trim=start_frame=71:end_frame=72,setpts=N/(60*TB),fps=60:start_time=0:round=near,scale=1440:900:${CONVERT},`
        + 'pad=1920:1080:240:90:color=0x141414,setsar=1,tpad=stop_mode=clone:stop=31,trim=end_frame=31,setpts=N/(60*TB)[p2];',
      `[s2]trim=start_frame=0:end_frame=48,setpts=N/(60*TB),fps=60:start_time=0:round=near,scale=1280:720:${CONVERT},`
        + 'pad=1920:1080:320:180:color=0x141414,setsar=1,tpad=stop_mode=clone:stop=48,trim=end_frame=48,setpts=N/(60*TB)[p3];',
      'color=c=0x141414:s=1920x1080:r=60,format=yuv420p,trim=end_frame=60,setpts=N/(60*TB)[p4];',
      '[p0][p1][p2][p3][p4]concat=n=5:v=1:a=0,setpts=N/(60*TB),ass=filename=text.ass,'
        + 'setparams=range=tv:color_primaries=bt709:color_trc=bt709:colorspace=bt709[v]',
      '',
    ].join('\n'));
  });

  it('takes the background from the assembly', () => {
    const graph = filterGraph(handMade((assembly) => {
      assembly.background = '#203040';
    }));
    expect(graph).toBe(filterGraph(handMade()).replaceAll('0x141414', '0x203040'));
  });

  it("a source rate of 50 stays in the piece's own fps", () => {
    const lines = filterGraph(handMade((assembly) => {
      for (const piece of assembly.pieces) if (piece.kind !== 'card' && piece.file === ENVELOPE) piece.sourceFrameRate = 50;
    })).split('\n');
    expect(lines.filter((line) => line.includes('50'))).toEqual([
      '[1:v]fps=50:start_time=0:round=near,trim=start_frame=53:end_frame=101,setpts=N/(50*TB),split=1[s2];',
      expect.stringMatching(/^\[s2\]trim=start_frame=0:end_frame=48,setpts=N\/\(50\*TB\),fps=60:.*,setpts=N\/\(60\*TB\)\[p3\];$/),
    ]);
  });

  it('the graph holds no text of the assembly', () => {
    const assembly = handMade();
    const { texts, cues, chapters, settings, font } = assembly;
    const drawn = [...texts, ...cues].flatMap(({ lines }) => lines);
    const graph = filterGraph(assembly);
    for (const text of [...drawn, ...chapters.map(({ title }) => title), ...settings.closingLines, font]) {
      expect(graph).not.toContain(text);
    }
  });

  it('a recording used by three segments is one input with one split', () => {
    const assembly = handMade((draft) => {
      const run = draft.pieces[1];
      if (run?.kind !== 'run') throw new Error('piece 1 is not a run');
      draft.pieces = [
        { ...run, sourceFrom: 200, sourceFrames: 72 }, { ...run, sourceFrom: 48, sourceFrames: 72 },
        { ...run, sourceFrom: 300, sourceFrames: 10 },
      ];
    });
    expect(recordingFiles(assembly)).toEqual([CUTOFF]);
    expect(argumentsOf(assembly).filter((arg) => arg.endsWith('.mkv'))).toEqual([`../../${CUTOFF}`]);
    const graph = filterGraph(assembly);
    expect(graph.match(/\[\d+:v\]/g)).toEqual(['[0:v]']);
    expect(graph).toContain('trim=start_frame=48:end_frame=310,setpts=N/(60*TB),split=3[s0][s1][s2];');
    expect([...graph.matchAll(/^\[s\d\]trim=start_frame=(\d+):end_frame=(\d+)/gm)].map(([, from, to]) => [from, to]))
      .toEqual([['152', '224'], ['0', '72'], ['252', '262']]);
  });
});

it('recordingFiles gives the order of the [i:v] labels', () => {
  const assembly = handMade((draft) => {
    draft.pieces.reverse();
  });
  expect(recordingFiles(assembly)).toEqual([ENVELOPE, CUTOFF]);
  const lines = filterGraph(assembly).split('\n');
  expect(lines[0]).toMatch(/^\[0:v\].*start_frame=53:.*split=1\[s0\];$/);
  expect(lines[1]).toMatch(/^\[1:v\].*start_frame=48:.*split=2\[s1\]\[s2\];$/);
});
