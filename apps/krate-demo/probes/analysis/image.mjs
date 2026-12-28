// BMP reader and crop for the spike's client-area captures (specs/krate-demo-phase1 plan §3.7, PD6, task T019).
// The spike writes BITMAPFILEHEADER + BITMAPINFOHEADER, 32 bpp, BI_RGB, top-down; a bottom-up file is read too.
// Images are { w, h, rgba } with rgba a Uint8Array of w * h * 4 bytes, rows top to bottom.
// Node built-ins only.

const BI_RGB = 0;

export function readBmp(buf) {
  if (buf.length < 54 || buf[0] !== 0x42 || buf[1] !== 0x4d) throw new Error('readBmp: not a BMP file');
  const off = buf.readUInt32LE(10);
  const w = buf.readInt32LE(18);
  const rawH = buf.readInt32LE(22);
  const bpp = buf.readUInt16LE(28);
  const compression = buf.readUInt32LE(30);
  if (bpp !== 32) throw new Error(`readBmp: ${bpp} bpp, only 32 bpp is read`);
  if (compression !== BI_RGB) throw new Error(`readBmp: compression ${compression}, only BI_RGB is read`);
  const topDown = rawH < 0;
  const h = Math.abs(rawH);
  if (w <= 0 || h === 0) throw new Error(`readBmp: empty image ${w} x ${h}`);
  const stride = w * 4;
  if (buf.length < off + stride * h) throw new Error('readBmp: truncated pixel data');
  const rgba = new Uint8Array(w * h * 4);
  for (let y = 0; y < h; y++) {
    const src = off + (topDown ? y : h - 1 - y) * stride;
    const dst = y * stride;
    for (let x = 0; x < stride; x += 4) {
      rgba[dst + x] = buf[src + x + 2];
      rgba[dst + x + 1] = buf[src + x + 1];
      rgba[dst + x + 2] = buf[src + x];
      rgba[dst + x + 3] = 255; // BI_RGB 32 bpp: the fourth byte is unused, so it never takes part in a comparison
    }
  }
  return { w, h, rgba };
}

export function crop(img, rect) {
  const { x, y, w, h } = rect;
  if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > img.w || y + h > img.h) {
    throw new Error(`crop: rect ${x},${y} ${w} x ${h} is outside the ${img.w} x ${img.h} image`);
  }
  const rgba = new Uint8Array(w * h * 4);
  for (let row = 0; row < h; row++) {
    const src = ((y + row) * img.w + x) * 4;
    rgba.set(img.rgba.subarray(src, src + w * 4), row * w * 4);
  }
  return { w, h, rgba };
}
