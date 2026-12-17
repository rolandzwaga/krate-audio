import { HostAdapterError } from '../host/errors.ts';
import type { HostAdapter, ZoomSeedDescriptor } from '../host/index.ts';
import { rewriteSeedKey } from '../host/session-dir.ts';
import type { EditorInfo, EditorSize } from '../host/types.ts';

/**
 * Presentation adapter: handle visual-only host / plugin presentation actions (roadmap component table,
 * `Krate-demo-roadmap.md:260`). Built in Phases 5 (host level), 11 and 12; Phase 5 defines its operations.
 */
export interface PresentationAdapter {
  readonly component: 'presentation';
  readonly rungs: { readonly 1: 'host'; readonly 2: 'not_available'; readonly 3: 'refused'; readonly 4: 'refused' };
  openEditor(title: string): Promise<EditorSize>;
  closeEditor(): Promise<void>;
  focusWindow(): Promise<{ readonly foreground: boolean }>;
  setWindowSize(width: number, height: number): Promise<{ readonly accepted: boolean } & EditorSize>;
  setContentScale(factor: number): Promise<EditorSize>;
  editorSize(): Promise<EditorInfo>;
  /** Always rejects `unsupported`. */
  setTheme(theme: string): Promise<never>;
  /** Close, rewrite the seed key to `round(steps[step] * 100)`, reopen; rejects `unsupported` without a descriptor. */
  setZoomStep(step: number): Promise<EditorInfo>;
  /** Rung 2 rejects `not_available`; rungs 3 and 4 are refused by name. */
  requestRung(rung: 2 | 3 | 4): Promise<never>;
}

/** Plan section 8 (specs/ai_vst_demo_production_system_plan.md, "Preferred order"): what each higher rung would be. */
const RUNG_NAMES = {
  2: 'a dedicated control API exposed by the plugin',
  3: 'accessibility / UI automation',
  4: 'coordinate-based GUI automation',
} as const;

/** The title a zoom step reopens the editor with when the adapter has not opened it yet. */
const DEFAULT_TITLE = 'Krate Demo';

/**
 * The host-level adapter (plan section 3.22, FR-107): every rung-1 operation delegates to `host.presentation`, which
 * reports the observed outcome. Window sizes and scales only, never a position.
 */
export function createHostPresentationAdapter(host: HostAdapter, zoomSeed?: ZoomSeedDescriptor): PresentationAdapter {
  const port = host.presentation;
  let title = DEFAULT_TITLE;

  return {
    component: 'presentation',
    rungs: { 1: 'host', 2: 'not_available', 3: 'refused', 4: 'refused' },

    openEditor(editorTitle: string): Promise<EditorSize> {
      title = editorTitle;
      return port.openEditor(editorTitle);
    },

    closeEditor(): Promise<void> {
      return port.closeEditor();
    },

    async focusWindow(): Promise<{ readonly foreground: boolean }> {
      const { foreground } = await port.focus();
      return { foreground };
    },

    async setWindowSize(width: number, height: number): Promise<{ readonly accepted: boolean } & EditorSize> {
      const sized = await port.setSize(width, height);
      // `window.setSize` replies without the content scale; the host reports the one it set through `window.info`.
      const { contentScale } = await port.info();
      return { accepted: sized.accepted, width: sized.width, height: sized.height, contentScale };
    },

    setContentScale(factor: number): Promise<EditorSize> {
      return port.setContentScale(factor);
    },

    editorSize(): Promise<EditorInfo> {
      return port.info();
    },

    setTheme(theme: string): Promise<never> {
      return port.setTheme(theme);
    },

    async setZoomStep(step: number): Promise<EditorInfo> {
      if (zoomSeed === undefined) {
        throw new HostAdapterError('unsupported', 'setZoomStep: no zoom-seed descriptor was given to this adapter');
      }
      const factor = Number.isInteger(step) ? zoomSeed.steps[step] : undefined;
      if (factor === undefined) {
        throw new HostAdapterError(
          'value_out_of_range',
          `setZoomStep: step ${String(step)} is not one of the descriptor's ${String(zoomSeed.steps.length)} steps`,
          { step, steps: zoomSeed.steps },
        );
      }
      // Close if open: the host is authoritative and answers `editor_unavailable` when no editor is open (FR-076).
      try {
        await port.closeEditor();
      } catch (error: unknown) {
        if (!(error instanceof HostAdapterError && error.name_ === 'editor_unavailable')) throw error;
      }
      rewriteSeedKey(port.sessionDir, zoomSeed, Math.round(factor * 100));
      await port.openEditor(title);
      return port.info();
    },

    requestRung(rung: 2 | 3 | 4): Promise<never> {
      const answer = rung === 2 ? 'not_available' : 'refused';
      const why = rung === 2 ? 'until Phase 12' : 'Krate Demo never injects input or uses screen coordinates';
      return Promise.reject(
        new HostAdapterError('unsupported', `rung ${String(rung)} (${RUNG_NAMES[rung]}) ${answer}: ${why}`, { rung, answer }),
      );
    },
  };
}
