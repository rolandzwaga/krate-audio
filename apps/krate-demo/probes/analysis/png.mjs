// PNG encoder for the small record crops (specs/krate-demo-phase1 plan §3.7, PD6, DS4, task T019).
// 8-bit RGBA (colour type 6), no interlace, every row filter 0, one IDAT. zlib.crc32 needs Node v22.2.0+
// (https://nodejs.org/docs/latest-v24.x/api/zlib.html). Node built-ins only.
import zlib from 'node:zlib';

const SIGNATURE = Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]);

function chunk(type, data) {
  const typeAndData = Buffer.concat([Buffer.from(type, 'latin1'), data]);
  const out = Buffer.alloc(12 + data.length);
  out.writeUInt32BE(data.length, 0);
  typeAndData.copy(out, 4);
  out.writeUInt32BE(zlib.crc32(typeAndData), 8 + data.length);
  return out;
}

export function encodePng(rgba, w, h) {
  if (rgba.length !== w * h * 4) throw new Error(`encodePng: length ${rgba.length}, expected ${w * h * 4}`);
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(w, 0);
  ihdr.writeUInt32BE(h, 4);
  ihdr[8] = 8; // bit depth
  ihdr[9] = 6; // colour type: RGBA
  // compression 0, filter method 0, interlace 0 (already zero)
  const stride = w * 4;
  const raw = Buffer.alloc(h * (stride + 1));
  for (let y = 0; y < h; y++) {
    raw[y * (stride + 1)] = 0; // filter type None
    raw.set(rgba.subarray(y * stride, (y + 1) * stride), y * (stride + 1) + 1);
  }
  return Buffer.concat([
    SIGNATURE,
    chunk('IHDR', ihdr),
    chunk('IDAT', zlib.deflateSync(raw)),
    chunk('IEND', Buffer.alloc(0)),
  ]);
}
