// Two facts of an MP4 file that ffprobe does not report (specs/krate-demo-phase22/plan.md section 3.8, PD14; FR-051).
// The box layout is that of ISO/IEC 14496-12: a 32-bit size with the header in it, then a name of 4 characters.

import * as fsp from 'node:fs/promises';
import * as path from 'node:path';

import { AssemblyError } from './errors.ts';

export interface Mp4Facts { readonly editLists: number; readonly indexBeforeMedia: boolean }

/** The content of a box lies in `from` up to `end`, not included. */
interface Box { readonly name: string; readonly from: number; readonly end: number }

const HEADER = 8;
/** The header of a box with a 64-bit size. */
const LARGE_HEADER = 16;
const MAX_INDEX_MIB = 64;

/** The box at `at`, in a parent that ends at `end`. `header` holds the bytes from `at` on, `LARGE_HEADER` if there are as many. */
function boxAt(header: Buffer, at: number, end: number): Box {
  const place = `the box at byte ${String(at)}`;
  const size32 = header.length < HEADER ? 0 : header.readUInt32BE(0);
  const headerSize = size32 === 1 ? LARGE_HEADER : HEADER;
  if (header.length < headerSize) throw new Error(`${place} is cut off`);
  // A 64-bit size that a number cannot hold exactly is longer than any file.
  const stated = size32 === 1 ? Number(header.readBigUInt64BE(HEADER)) : size32;
  const size = size32 === 0 ? end - at : stated;
  if (size < headerSize) throw new Error(`${place} is shorter than its header`);
  if (size > end - at) throw new Error(`${place} is longer than what holds it`);
  return { name: header.toString('latin1', 4, HEADER), from: at + headerSize, end: at + size };
}

function* boxesIn(data: Buffer, { from, end }: Pick<Box, 'from' | 'end'>): Generator<Box> {
  for (let at = from; at < end;) {
    const box = boxAt(data.subarray(at, Math.min(at + LARGE_HEADER, end)), at, end);
    yield box;
    at = box.end;
  }
}

function countEditLists(index: Buffer): number {
  let boxes: readonly Pick<Box, 'from' | 'end'>[] = [{ from: 0, end: index.length }];
  for (const name of ['trak', 'edts', 'elst']) {
    boxes = boxes.flatMap((parent) => [...boxesIn(index, parent)].filter((box) => box.name === name));
  }
  return boxes.length;
}

async function readBytes(handle: fsp.FileHandle, from: number, end: number): Promise<Buffer> {
  const { buffer, bytesRead } = await handle.read(Buffer.alloc(end - from), 0, end - from, from);
  if (bytesRead !== end - from) throw new Error('the file ends too early');
  return buffer;
}

async function readFacts(handle: fsp.FileHandle): Promise<Mp4Facts> {
  const { size } = await handle.stat();
  let index: Box | undefined;
  let media: Box | undefined;
  for (let at = 0; at < size;) {
    const box = boxAt(await readBytes(handle, at, Math.min(at + LARGE_HEADER, size)), at, size);
    if (box.name === 'moov') {
      if (box.end - at > MAX_INDEX_MIB * 1024 * 1024) throw new Error(`its moov box is over ${String(MAX_INDEX_MIB)} MiB`);
      index ??= box;
    }
    if (box.name === 'mdat') media ??= box;
    at = box.end;
  }
  if (index === undefined) throw new Error('it has no moov box');
  if (media === undefined) throw new Error('it has no mdat box');
  return { editLists: countEditLists(await readBytes(handle, index.from, index.end)), indexBeforeMedia: index.from < media.from };
}

/** Reads the top-level box headers by position and `moov` into memory. Rejects with AssemblyError `check_failed`. */
export async function readMp4Facts(file: string): Promise<Mp4Facts> {
  try {
    const handle = await fsp.open(file, 'r');
    try {
      return await readFacts(handle);
    } finally {
      await handle.close();
    }
  } catch (error) {
    const reason = error instanceof Error ? error.message : String(error);
    throw new AssemblyError('check_failed', `the boxes of ${path.basename(file)} cannot be read: ${reason}`, { cause: error });
  }
}
