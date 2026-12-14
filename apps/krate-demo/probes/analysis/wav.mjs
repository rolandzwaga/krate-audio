// RIFF/WAVE reader and writer for 32-bit IEEE float audio (specs/krate-demo-phase1, T017; plan §3.7 "wav.mjs",
// plan §3.2.5 "WAV"; FR-024, FR-015). Spike code, never shipped. Node built-ins only.
//
// readWav reads the spike's WAV: `fmt ` (format tag 3, 32 bits), an optional `fact` chunk and `data`; any other
// chunk is skipped. A file whose header sizes were never patched (a killed spike leaves the RIFF, fact and data sizes
// at 0) is reported as `truncated: true` with `frames` 0, and is never a result (FR-015).

const WAVE_FORMAT_IEEE_FLOAT = 3;

/**
 * @param {Buffer|Uint8Array} input
 * @returns {{sampleRate: number, channels: number, formatTag: number, bits: number, frames: number,
 *            truncated: boolean, ch: Float32Array[]}}
 */
export function readWav(input) {
  const buf = Buffer.isBuffer(input) ? input : Buffer.from(input.buffer, input.byteOffset, input.byteLength);
  if (buf.length < 12 || buf.toString('latin1', 0, 4) !== 'RIFF' || buf.toString('latin1', 8, 12) !== 'WAVE') {
    throw new Error('wav: not a RIFF/WAVE file');
  }
  const riffSize = buf.readUInt32LE(4);

  let fmt = null;
  let factFrames = null;
  let dataOffset = -1;
  let dataSize = 0;
  // Chunks are walked by the buffer length, not the RIFF size, which a killed writer leaves at 0.
  for (let off = 12; off + 8 <= buf.length; ) {
    const id = buf.toString('latin1', off, off + 4);
    const size = buf.readUInt32LE(off + 4);
    const body = off + 8;
    if (id === 'fmt ') {
      if (size < 16 || body + 16 > buf.length) throw new Error('wav: fmt chunk too short');
      fmt = {
        formatTag: buf.readUInt16LE(body),
        channels: buf.readUInt16LE(body + 2),
        sampleRate: buf.readUInt32LE(body + 4),
        blockAlign: buf.readUInt16LE(body + 12),
        bits: buf.readUInt16LE(body + 14),
      };
    } else if (id === 'fact') {
      if (size >= 4 && body + 4 <= buf.length) factFrames = buf.readUInt32LE(body);
    } else if (id === 'data') {
      dataOffset = body;
      dataSize = size;
      break; // `data` is the last chunk the spike writes; its size may be 0 (unpatched).
    }
    off = body + size + (size & 1);
  }

  if (!fmt) throw new Error('wav: no fmt chunk');
  if (fmt.formatTag !== WAVE_FORMAT_IEEE_FLOAT) {
    throw new Error(`wav: format tag ${fmt.formatTag} is not IEEE float (${WAVE_FORMAT_IEEE_FLOAT})`);
  }
  if (fmt.bits !== 32) throw new Error(`wav: ${fmt.bits} bits, expected 32-bit IEEE float`);
  if (fmt.channels < 1 || fmt.blockAlign !== fmt.channels * 4) {
    throw new Error(`wav: block align ${fmt.blockAlign} does not match ${fmt.channels} channels of 32 bits`);
  }

  const header = {
    sampleRate: fmt.sampleRate,
    channels: fmt.channels,
    formatTag: fmt.formatTag,
    bits: fmt.bits,
  };
  const available = dataOffset < 0 ? 0 : buf.length - dataOffset;
  const frames = Math.floor(dataSize / fmt.blockAlign);
  const truncated =
    dataOffset < 0 ||
    riffSize === 0 ||
    dataSize > available ||
    dataSize % fmt.blockAlign !== 0 ||
    (dataSize === 0 && available > 0) ||
    (factFrames !== null && factFrames !== frames);
  if (truncated) {
    return { ...header, frames: 0, truncated: true, ch: Array.from({ length: fmt.channels }, () => new Float32Array(0)) };
  }

  const ch = Array.from({ length: fmt.channels }, () => new Float32Array(frames));
  for (let i = 0; i < frames; ++i) {
    const base = dataOffset + i * fmt.blockAlign;
    for (let c = 0; c < fmt.channels; ++c) ch[c][i] = buf.readFloatLE(base + c * 4);
  }
  return { ...header, frames, truncated: false, ch };
}

/**
 * Test fixtures: writes the chunk layout of the spike's WavWriter (`fmt ` tag 3, `fact`, `data`), sizes patched.
 * @param {ArrayLike<number>[]} chs one array per channel, all of the same length
 * @param {number} sr sample rate in Hz
 * @param {{fact?: boolean}} [opts] `fact: false` omits the fact chunk
 * @returns {Buffer}
 */
export function writeWavFloat(chs, sr, { fact = true } = {}) {
  const channels = chs.length;
  if (channels < 1) throw new Error('wav: at least one channel');
  const frames = chs[0].length;
  if (chs.some((c) => c.length !== frames)) throw new Error('wav: channels differ in length');

  const blockAlign = channels * 4;
  const fmtSize = 18; // WAVEFORMATEX with cbSize 0, the non-PCM form
  const factChunk = fact ? 12 : 0;
  const dataSize = frames * blockAlign;
  const total = 12 + (8 + fmtSize) + factChunk + 8 + dataSize;
  const buf = Buffer.alloc(total);

  let off = 0;
  buf.write('RIFF', off, 'latin1');
  buf.writeUInt32LE(total - 8, off + 4);
  buf.write('WAVE', off + 8, 'latin1');
  off += 12;

  buf.write('fmt ', off, 'latin1');
  buf.writeUInt32LE(fmtSize, off + 4);
  buf.writeUInt16LE(WAVE_FORMAT_IEEE_FLOAT, off + 8);
  buf.writeUInt16LE(channels, off + 10);
  buf.writeUInt32LE(sr, off + 12);
  buf.writeUInt32LE(sr * blockAlign, off + 16);
  buf.writeUInt16LE(blockAlign, off + 20);
  buf.writeUInt16LE(32, off + 22);
  buf.writeUInt16LE(0, off + 24);
  off += 8 + fmtSize;

  if (fact) {
    buf.write('fact', off, 'latin1');
    buf.writeUInt32LE(4, off + 4);
    buf.writeUInt32LE(frames, off + 8);
    off += 12;
  }

  buf.write('data', off, 'latin1');
  buf.writeUInt32LE(dataSize, off + 4);
  off += 8;
  for (let i = 0; i < frames; ++i) {
    for (let c = 0; c < channels; ++c) {
      buf.writeFloatLE(chs[c][i], off);
      off += 4;
    }
  }
  return buf;
}
