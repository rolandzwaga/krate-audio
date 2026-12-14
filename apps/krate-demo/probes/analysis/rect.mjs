// Control rect in client-area pixels (specs/krate-demo-phase1, T022, plan §3.7, FR-034).
// Probe evidence only: the rect is read by the analysis that judges a capture, never sent to the spike or a plugin.
//
// clientRect({ chain, size, zoom, scale }) -> { x, y, w, h, arithmetic }
//   chain: the origins in design pixels from the outermost container down to the control itself,
//          each { name, x, y, source? } (source, e.g. "editor.uidesc:166", is cited in the arithmetic);
//   size:  the control's { w, h } in design pixels;
//   zoom:  the editor's zoom factor (1 = zoom step 0, 100 %);
//   scale: the content scale factor in effect at the capture.
// x and y are the sum of the chain origins, times zoom, times scale; w and h are the size times both factors.
// Math.round is applied only to the final values.

export function clientRect({ chain, size, zoom, scale }) {
  if (!Array.isArray(chain) || chain.length === 0) throw new Error('clientRect: chain must list at least one origin');
  if (!(zoom > 0)) throw new Error(`clientRect: zoom must be positive, got ${zoom}`);
  if (!(scale > 0)) throw new Error(`clientRect: scale must be positive, got ${scale}`);

  let sumX = 0;
  let sumY = 0;
  for (const o of chain) {
    sumX += o.x;
    sumY += o.y;
  }
  const factor = zoom * scale;
  const x = Math.round(sumX * factor);
  const y = Math.round(sumY * factor);
  const w = Math.round(size.w * factor);
  const h = Math.round(size.h * factor);

  const terms = chain
    .map((o) => `${o.name} (${o.x},${o.y})${o.source ? ` [${o.source}]` : ''}`)
    .join(' + ');
  const arithmetic =
    `origin = ${terms} = (${sumX},${sumY}); ` +
    `size (${size.w},${size.h}); ` +
    `x = ${sumX} x zoom ${zoom} x scale ${scale} = ${x}; ` +
    `y = ${sumY} x zoom ${zoom} x scale ${scale} = ${y}; ` +
    `w = ${size.w} x zoom ${zoom} x scale ${scale} = ${w}; ` +
    `h = ${size.h} x zoom ${zoom} x scale ${scale} = ${h}`;

  return { x, y, w, h, arithmetic };
}
