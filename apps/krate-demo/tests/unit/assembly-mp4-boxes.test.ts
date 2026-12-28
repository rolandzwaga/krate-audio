// The reader of an MP4 file's boxes (specs/krate-demo-phase22/plan.md section 3.8, PD14; tasks.md T037; FR-051), on small
// files built here. The boxes are those of ISO/IEC 14496-12: a 32-bit size, a name, the content; size 1 is followed by a
// 64-bit size, and size 0 reaches to the end.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { describe, expect, it } from 'vitest';

import { AssemblyError } from '../../src/assembly/errors.ts';
import { readMp4Facts } from '../../src/assembly/mp4-boxes.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

/** `size` replaces the right one. */
function box(name: string, content: readonly Uint8Array[] = [], size?: number): Buffer {
  const body = Buffer.concat(content);
  const header = Buffer.alloc(4);
  header.writeUInt32BE(size ?? 8 + body.length);
  return Buffer.concat([header, Buffer.from(name, 'latin1'), body]);
}

/** With a 64-bit size; `size` replaces the right one. */
function largeBox(name: string, content: readonly Uint8Array[] = [], size?: bigint): Buffer {
  const large = Buffer.alloc(8);
  large.writeBigUInt64BE(size ?? BigInt(16 + Buffer.concat(content).length));
  return box(name, [large, ...content], 1);
}

const FTYP = box('ftyp', [Buffer.from('isom')]);
const MDAT = box('mdat', [Buffer.from('elst moov media')]); // names in the media data are no boxes
const EDITS = box('edts', [box('elst', [Buffer.alloc(20)])]);
const track = (...edits: readonly Buffer[]): Buffer => box('trak', [box('tkhd', [Buffer.alloc(84)]), ...edits, box('mdia')]);
const moov = (...tracks: readonly Buffer[]): Buffer => box('moov', [box('mvhd', [Buffer.alloc(100)]), ...tracks]);

describe('readMp4Facts', () => {
  const temp = useTempDir('krate-demo-p22-boxes-');

  function fileOf(...parts: readonly Uint8Array[]): string {
    const file = path.join(temp.path, 'video.mp4');
    fs.writeFileSync(file, Buffer.concat(parts));
    return file;
  }

  async function refusal(file: string): Promise<string> {
    const error: unknown = await readMp4Facts(file).then(() => null, (reason: unknown) => reason);
    if (!(error instanceof AssemblyError)) throw new Error(`no AssemblyError but ${String(error)}`);
    expect(error.code, error.message).toBe('check_failed');
    expect(error.message).toContain('video.mp4');
    return error.message;
  }

  it.each<[string, readonly Buffer[], number]>([
    ['no track', [], 0],
    ['two tracks without one', [track(), track()], 0],
    ['one in the first track', [track(EDITS), track()], 1],
    ['one in the second track', [track(), track(EDITS)], 1],
    ['one in each of three tracks', [track(EDITS), track(EDITS), track(EDITS)], 3],
    ['an empty edts', [track(box('edts'))], 0],
    ['an elst that is in no edts', [track(box('elst')), box('elst')], 0],
  ])('the edit lists of an index with %s', async (_name, tracks, editLists) => {
    expect(await readMp4Facts(fileOf(FTYP, moov(...tracks), MDAT))).toEqual({ editLists, indexBeforeMedia: true });
  });

  it('an index after the media data', async () => {
    expect(await readMp4Facts(fileOf(FTYP, box('free'), MDAT, moov(track(EDITS)))))
      .toEqual({ editLists: 1, indexBeforeMedia: false });
  });

  it('64-bit sizes, of the media data and inside the index', async () => {
    const edits = largeBox('edts', [largeBox('elst', [Buffer.alloc(20)])]);
    const index = largeBox('moov', [largeBox('trak', [box('mdia')]), largeBox('trak', [edits])]);
    const media = largeBox('mdat', [Buffer.alloc(100)]);
    expect(await readMp4Facts(fileOf(FTYP, index, media))).toEqual({ editLists: 1, indexBeforeMedia: true });
    expect(await readMp4Facts(fileOf(FTYP, media, index))).toEqual({ editLists: 1, indexBeforeMedia: false });
  });

  it('size 0 reaches to the end of the file', async () => {
    const media = box('mdat', [Buffer.alloc(100, 0xff)], 0);
    expect(await readMp4Facts(fileOf(FTYP, moov(track(EDITS)), media))).toEqual({ editLists: 1, indexBeforeMedia: true });
    const index = box('moov', [track(EDITS), track(EDITS)], 0);
    expect(await readMp4Facts(fileOf(FTYP, MDAT, index))).toEqual({ editLists: 2, indexBeforeMedia: false });
  });

  describe('a file it cannot read is check_failed', () => {
    const whole = Buffer.concat([FTYP, moov(track()), MDAT]);
    const cut = (bytes: number): Buffer => whole.subarray(0, whole.length - bytes);

    it.each<[string, readonly Buffer[]]>([
      ['cut in the media data', [cut(1)]],
      ['cut in the header of the media data', [cut(MDAT.length - 5)]],
      ['cut in the index', [cut(MDAT.length + 3)]],
      ['cut in a 64-bit size', [FTYP, moov(track()), largeBox('mdat').subarray(0, 12)]],
      ['a 64-bit size longer than the file', [FTYP, moov(track()), largeBox('mdat', [], 17n)]],
      ['the largest 64-bit size', [FTYP, moov(track()), largeBox('mdat', [], 2n ** 64n - 1n)]],
      ['a track longer than the index', [FTYP, moov(box('trak', [box('mdia')], 17)), MDAT]],
      ['an edts longer than its track', [FTYP, moov(track(box('edts', [], 500))), MDAT]],
      ['an elst longer than its edts', [FTYP, moov(track(box('edts', [box('elst', [], 9)]))), MDAT]],
      ['a size shorter than the header', [FTYP, moov(box('trak', [], 7)), MDAT]],
      ['a 64-bit size shorter than the header', [FTYP, largeBox('free', [], 15n), moov(track()), MDAT]],
    ])('%s', async (_name, parts) => {
      expect(await refusal(fileOf(...parts))).toContain('box');
    });

    it('no index, or no media data', async () => {
      expect(await refusal(fileOf(FTYP, MDAT))).toContain('moov');
      expect(await refusal(fileOf(FTYP, moov(track())))).toContain('mdat');
      expect(await refusal(fileOf())).toContain('moov');
    });

    it('an index over 64 MiB', async () => {
      const size = 64 * 1024 * 1024 + 1;
      const file = fileOf(FTYP, box('moov', [], size));
      fs.truncateSync(file, FTYP.length + size);
      fs.appendFileSync(file, MDAT);
      expect(await refusal(file)).toContain('64 MiB');
    });

    it('a file that is not there', async () => {
      await refusal(path.join(temp.path, 'video.mp4'));
    });
  });
});
